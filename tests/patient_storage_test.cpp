#include "storage/database.h"
#include "storage/recordservice.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUuid>
#include <QVariant>
#include <stdexcept>

using namespace AdScale;

static void expect(bool condition, const char* message)
{
    if (!condition) {
        throw std::runtime_error(message);
    }
}

static void expectFailure(const Result<Patient>& result, ErrorCode code)
{
    expect(result.code == code && !result.data.has_value(), "unexpected failure result");
}

static void testPatientFilters(RecordService& service)
{
    const auto find = [&](const PatientFilter& filter, qsizetype count) {
        const auto result = service.findPatients(filter);
        expect(result.ok() && result.data.has_value(), "patient search failed");
        expect(result.data->size() == count, "unexpected patient search count");
        return *result.data;
    };
    find({}, 4);
    PatientFilter filter;
    filter.hospitalId = QStringLiteral("DEMO-H001");
    find(filter, 3);
    filter.localPatientNo = QStringLiteral("P001");
    filter.nameKeyword = QStringLiteral("  已修改  ");
    const auto matched = find(filter, 1);
    const auto single = service.getPatient(matched.first().patientId);
    expect(single.ok() && single.data->name == matched.first().name
           && single.data->hospitalId == matched.first().hospitalId
           && single.data->localPatientNo == matched.first().localPatientNo
           && single.data->sex == matched.first().sex
           && single.data->birthDate == matched.first().birthDate
           && single.data->createdAt == matched.first().createdAt
           && single.data->updatedAt == matched.first().updatedAt, "list and detail disagree");
    filter.hospitalId = QStringLiteral("DEMO-H002");
    find(filter, 0); // Each condition can match something, but their intersection is empty.
    filter = {};
    filter.localPatientNo = QStringLiteral("P001");
    find(filter, 2);
    filter.localPatientNo = QStringLiteral("P00");
    find(filter, 0); // Identifiers are exact, not prefix matches.
    filter = {};
    filter.hospitalId = QStringLiteral("DEMO-H00");
    find(filter, 0);
    filter = {};
    filter.nameKeyword = QStringLiteral(" \t ");
    find(filter, 4);
    filter.nameKeyword = QStringLiteral("未填可选项");
    const auto optional = find(filter, 2);
    expect(!optional.first().birthDate.isValid() && optional.first().sex == Sex::Unknown
           && optional.first().localPatientNo.isEmpty(), "optional fields changed during search");

    // Controlled timestamps exercise both descending order and the ID tie-breaker.
    // Roll back these extra fixtures so restart checks still see the original four patients.
    QSqlDatabase db = QSqlDatabase::database("adscale", false);
    expect(db.transaction(), "cannot start query test transaction");
    {
        QSqlQuery query(db);
        const auto fixture = [&](const QString& id, const QString& name, const QString& time) {
            expect(query.prepare(QStringLiteral(
                "INSERT INTO patients (patientId, hospitalId, name, createdAt, updatedAt) "
                "VALUES (:id, 'DEMO-H001', :name, :time, :time)")), "fixture prepare failed");
            query.bindValue(QStringLiteral(":id"), id);
            query.bindValue(QStringLiteral(":name"), name);
            query.bindValue(QStringLiteral(":time"), time);
            expect(query.exec(), "fixture insert failed");
            query.finish();
        };
        const QString older = QStringLiteral("2010-01-01T00:00:00.000Z");
        const QString newer = QStringLiteral("2011-01-01T00:00:00.000Z");
        const QString id1 = QStringLiteral("00000000-0000-4000-8000-000000000001");
        const QString id2 = QStringLiteral("00000000-0000-4000-8000-000000000002");
        const QString id3 = QStringLiteral("00000000-0000-4000-8000-000000000003");
        fixture(id2, QStringLiteral("筛选普通甲"), older);
        fixture(id3, QStringLiteral("筛选普通乙"), newer);
        fixture(id1, QStringLiteral("筛选%_\\O'Neil"), older);
        filter = {};
        filter.nameKeyword = QStringLiteral("筛选");
        const auto ordered = find(filter, 3);
        expect(ordered.at(0).patientId == id3 && ordered.at(1).patientId == id1
               && ordered.at(2).patientId == id2, "incorrect patient search ordering");
        for (const QString& keyword : {QStringLiteral("%"), QStringLiteral("_"),
                                       QStringLiteral("\\"), QStringLiteral("%_\\O'Neil")}) {
            filter.nameKeyword = keyword;
            expect(find(filter, 1).first().patientId == id1, "literal keyword treated as wildcard");
        }
        filter.nameKeyword = QStringLiteral("' OR 1=1 --");
        find(filter, 0);
        filter = {};
        filter.localPatientNo = QStringLiteral("' OR 1=1 --");
        find(filter, 0);

        // Bad stored dates must return an error without a partial success list.
        expect(query.exec(QStringLiteral(
            "UPDATE patients SET birthDate = 'not-a-date' "
            "WHERE patientId = '00000000-0000-4000-8000-000000000001'")), "corruption fixture failed");
        query.finish();
        const auto invalid = service.findPatients({});
        expect(invalid.code == ErrorCode::StorageError && !invalid.data.has_value(),
               "corrupt data returned partial or successful results");
    }
    expect(db.rollback(), "query test rollback failed");
    find({}, 4);
    qInfo() << "PASS: patient filters, literal matching, ordering, empty results and decoding";
}

int main(int argc, char* argv[])
{
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QCoreApplication app(argc, argv);
    try {
        // Only the child uses the temporary database path inherited from its parent.
        if (app.arguments().value(1) == QStringLiteral("--verify-restart")) {
            expect(initializeDatabase(), "restart: initialization failed");
            RecordService service;
            const auto saved = service.getPatient(app.arguments().value(2));
            expect(saved.ok(), "restart: patient missing");
            expect(saved.data->name == QStringLiteral("测试患者已修改"), "restart: wrong name");
            expect(saved.data->birthDate == QDate(1958, 6, 12), "restart: wrong birth date");
            expect(saved.data->sex == Sex::Female, "restart: wrong sex");
            expect(saved.data->createdAt.toString(Qt::ISODateWithMs) == app.arguments().value(3),
                   "restart: creation time changed");
            QSqlQuery count(QSqlDatabase::database("adscale", false));
            expect(count.exec(QStringLiteral("SELECT COUNT(*) FROM patients")) && count.next(),
                   "restart: count query failed");
            expect(count.value(0).toInt() == 4, "restart: unexpected patient count");
            PatientFilter filter;
            filter.hospitalId = QStringLiteral("DEMO-H001");
            filter.localPatientNo = QStringLiteral("P001");
            const auto found = service.findPatients(filter);
            expect(found.ok() && found.data->size() == 1
                   && found.data->first().patientId == saved.data->patientId, "restart: filtered query mismatch");
            qInfo() << "PASS: restart persistence";
            return 0;
        }

        // Override the process environment before initialization: never use the user's database.
        // Use an ASCII relative path to avoid Windows environment encoding issues.
        // CTest runs this inside the build directory; the child inherits that directory.
        QTemporaryDir temporary(QStringLiteral("./patient-test-XXXXXX"));
        expect(temporary.isValid(), "cannot create temporary directory");
        qputenv("AD_SCALE_DATA_DIR", QDir::current().relativeFilePath(temporary.path()).toUtf8());
        expect(initializeDatabase(), "initialization failed");
        RecordService service;
        const auto initiallyEmpty = service.findPatients({});
        expect(initiallyEmpty.ok() && initiallyEmpty.data->isEmpty(), "empty patient table should be successful");
        auto hospitals = service.listHospitals();
        expect(hospitals.ok() && hospitals.data->isEmpty(), "new database should have no hospitals");
        expect(seedDemoHospitals() && seedDemoHospitals(), "hospital initialization failed");
        hospitals = service.listHospitals();
        expect(hospitals.ok() && hospitals.data->size() == 2, "hospital seeding is not idempotent");

        PatientInput input;
        input.hospitalId = QStringLiteral(" DEMO-H001 ");
        input.localPatientNo = QStringLiteral(" P001 ");
        input.name = QStringLiteral(" 测试患者 O'Neil ");
        input.sex = Sex::Female;
        input.birthDate = QDate(1958, 6, 12);
        const auto first = service.savePatient(input);
        expect(first.ok() && first.data.has_value(), "patient insert failed");
        const Patient patient = *first.data;
        expect(!QUuid(patient.patientId).isNull() && !patient.patientId.contains('{'), "invalid UUID");
        expect(patient.name == QStringLiteral("测试患者 O'Neil"), "name was not trimmed");
        expect(patient.hospitalId == QStringLiteral("DEMO-H001")
               && patient.localPatientNo == QStringLiteral("P001"), "identifiers not trimmed");
        expect(patient.createdAt.isValid() && patient.createdAt.offsetFromUtc() == 0
               && patient.updatedAt == patient.createdAt, "invalid creation timestamps");
        const auto loaded = service.getPatient(patient.patientId);
        expect(loaded.ok() && loaded.data->name == patient.name
               && loaded.data->birthDate == patient.birthDate
               && loaded.data->createdAt == patient.createdAt, "readback mismatch");

        expectFailure(service.savePatient(input), ErrorCode::Conflict);
        PatientInput otherHospital = input;
        otherHospital.hospitalId = QStringLiteral("DEMO-H002");
        expect(service.savePatient(otherHospital).ok(), "same local number across hospitals should work");

        PatientInput optional;
        optional.hospitalId = QStringLiteral("DEMO-H001");
        optional.name = QStringLiteral("测试患者未填可选项");
        const auto empty1 = service.savePatient(optional);
        const auto empty2 = service.savePatient(optional);
        expect(empty1.ok() && empty2.ok() && empty1.data->patientId != empty2.data->patientId,
               "empty local number should allow multiple patients");
        const auto unknown = service.getPatient(empty1.data->patientId);
        expect(unknown.ok() && !unknown.data->birthDate.isValid()
               && unknown.data->sex == Sex::Unknown && unknown.data->localPatientNo.isEmpty(),
               "unknown optional values were not preserved");

        PatientInput bad = input;
        bad.name = QStringLiteral("  \t ");
        const auto invalidName = service.savePatient(bad);
        expectFailure(invalidName, ErrorCode::ValidationError);
        expect(!invalidName.fieldErrors.isEmpty()
               && invalidName.fieldErrors.first().field == QStringLiteral("name"), "missing field error");
        bad = input;
        bad.birthDate = QDate::currentDate().addDays(1);
        expectFailure(service.savePatient(bad), ErrorCode::ValidationError);
        bad = input;
        bad.sex = static_cast<Sex>(99);
        expectFailure(service.savePatient(bad), ErrorCode::ValidationError);
        bad = input;
        bad.hospitalId.clear();
        expectFailure(service.savePatient(bad), ErrorCode::ValidationError);
        bad.hospitalId = QStringLiteral("NONEXISTENT-HOSPITAL");
        expectFailure(service.savePatient(bad), ErrorCode::NotFound);
        expectFailure(service.getPatient(QString()), ErrorCode::ValidationError);
        expectFailure(service.getPatient(QStringLiteral("missing-patient")), ErrorCode::NotFound);

        PatientInput update = input;
        update.patientId = patient.patientId;
        update.name = QStringLiteral("测试患者已修改");
        const auto changed = service.savePatient(update);
        expect(changed.ok() && changed.data->patientId == patient.patientId
               && changed.data->createdAt == patient.createdAt
               && changed.data->updatedAt >= patient.updatedAt, "update changed patient identity");
        bad = update;
        bad.hospitalId = QStringLiteral("DEMO-H002");
        expectFailure(service.savePatient(bad), ErrorCode::ValidationError);
        bad = update;
        bad.patientId = QStringLiteral("missing-patient");
        expectFailure(service.savePatient(bad), ErrorCode::NotFound);
        bad = optional;
        bad.patientId = empty1.data->patientId;
        bad.localPatientNo = QStringLiteral("P001");
        expectFailure(service.savePatient(bad), ErrorCode::Conflict);
        expect(service.getPatient(empty1.data->patientId).data->localPatientNo.isEmpty(),
               "conflicting update changed data");

        // Force a database write error after validation and check rollback and recovery.
        {
            QSqlQuery query(QSqlDatabase::database("adscale", false));
            expect(query.exec(QStringLiteral(
                "CREATE TEMP TRIGGER reject_patient_update BEFORE UPDATE ON patients "
                "BEGIN SELECT RAISE(ABORT, 'test write failure'); END")), "cannot create failure trigger");
            bad = update;
            bad.name = QStringLiteral("此修改不应保存");
            expectFailure(service.savePatient(bad), ErrorCode::StorageError);
            expect(service.getPatient(patient.patientId).data->name == update.name, "failed write changed data");
            expect(query.exec(QStringLiteral("DROP TRIGGER reject_patient_update")), "cannot drop test trigger");
        }
        expect(service.savePatient(update).ok(), "transaction did not recover after write failure");
        testPatientFilters(service);
        QSqlDatabase::database("adscale", false).close();
        expectFailure(service.getPatient(patient.patientId), ErrorCode::StorageError);
        expectFailure(service.savePatient(input), ErrorCode::StorageError);
        const auto closedQuery = service.findPatients({});
        expect(closedQuery.code == ErrorCode::StorageError && !closedQuery.data.has_value(),
               "closed database returned query success");

        QProcess restarted;
        restarted.setProgram(QCoreApplication::applicationFilePath());
        restarted.setArguments({QStringLiteral("--verify-restart"), patient.patientId,
                                patient.createdAt.toString(Qt::ISODateWithMs)});
        restarted.start();
        expect(restarted.waitForStarted(10000), "restart could not start");
        expect(restarted.waitForFinished(30000), "restart timed out");
        qInfo().noquote() << QString::fromUtf8(restarted.readAllStandardError());
        expect(restarted.exitStatus() == QProcess::NormalExit && restarted.exitCode() == 0,
               "restart persistence check failed");
        qInfo() << "PASS: patient create/read/update, validation, conflicts, rollback and persistence";
        return 0;
    } catch (const std::exception& error) {
        qCritical() << "FAIL:" << error.what();
        return 1;
    }
}
