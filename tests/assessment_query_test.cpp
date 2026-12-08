#include "storage/database.h"
#include "storage/recordservice.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QVariant>
#include <stdexcept>

using namespace AdScale;

static void expect(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

static QString recordId(int number)
{
    return QStringLiteral("00000000-0000-4000-8000-%1").arg(number, 12, 10, QChar('0'));
}

static QJsonObject sampleAnswers()
{
    // Synthetic storage values, not a real scale dictionary or clinical assessment.
    return {{QStringLiteral("zero"), 0}, {QStringLiteral("decimal"), 0.5},
            {QStringLiteral("missing"), QJsonValue(QJsonValue::Null)},
            {QStringLiteral("text"), QStringLiteral("虚构答案 O'Neil")},
            {QStringLiteral("choices"), QJsonArray{QStringLiteral("1"), QStringLiteral("3")}},
            {QStringLiteral("extra"), QJsonObject{{QStringLiteral("tag"), QStringLiteral("test")}}}};
}

template<typename T>
static void expectError(const Result<T>& result, ErrorCode code)
{
    expect(result.code == code && !result.data.has_value(), "unexpected error result");
}

int main(int argc, char* argv[])
{
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QCoreApplication app(argc, argv);
    try {
        if (app.arguments().value(1) == QStringLiteral("--verify-restart")) {
            expect(initializeDatabase(), "restart initialization failed");
            RecordService service;
            const auto loaded = service.getAssessment(recordId(1));
            expect(loaded.ok() && loaded.data->answers == sampleAnswers(), "restart answers changed");
            const auto all = service.findAssessments({});
            expect(all.ok() && all.data->size() == 7, "restart query lost records");
            return 0;
        }

        QTemporaryDir temporary(QStringLiteral("./assessment-query-test-XXXXXX"));
        expect(temporary.isValid(), "cannot create temporary directory");
        qputenv("AD_SCALE_DATA_DIR", QDir::current().relativeFilePath(temporary.path()).toUtf8());
        expect(initializeDatabase() && seedDemoHospitals(), "database initialization failed");
        RecordService service;
        const auto empty = service.findAssessments({});
        expect(empty.ok() && empty.data->isEmpty(), "empty table should return successful empty list");
        PatientInput patient;
        patient.hospitalId = QStringLiteral("DEMO-H001");
        patient.name = QStringLiteral("量表测试患者甲");
        const auto first = service.savePatient(patient);
        patient.name = QStringLiteral("量表测试患者乙");
        const auto second = service.savePatient(patient);
        expect(first.ok() && second.ok(), "cannot create fixture patients");
        const QString patientA = first.data->patientId;
        const QString patientB = second.data->patientId;

        QSqlDatabase db = QSqlDatabase::database("adscale", false);
        const auto insert = [&](int number, const QString& patientId, const QString& hospital,
                                const QString& scale, const QVariant& date, const QString& status, int hour) {
            QSqlQuery query(db);
            expect(query.prepare(QStringLiteral(
                "INSERT INTO assessments (assessmentId, patientId, hospitalId, scaleCode, scaleVersion, "
                "assessmentDate, status, answers, createdAt, updatedAt) VALUES "
                "(:id, :patient, :hospital, :scale, 'test-1', :date, :status, :answers, :time, :time)")),
                "fixture prepare failed");
            query.bindValue(QStringLiteral(":id"), recordId(number));
            query.bindValue(QStringLiteral(":patient"), patientId);
            query.bindValue(QStringLiteral(":hospital"), hospital);
            query.bindValue(QStringLiteral(":scale"), scale);
            query.bindValue(QStringLiteral(":date"), date);
            query.bindValue(QStringLiteral(":status"), status);
            query.bindValue(QStringLiteral(":answers"), QString::fromUtf8(QJsonDocument(sampleAnswers()).toJson(QJsonDocument::Compact)));
            query.bindValue(QStringLiteral(":time"), QStringLiteral("2020-01-01T%1:00:00.000Z").arg(hour, 2, 10, QChar('0')));
            expect(query.exec(), "fixture insert failed");
        };
        const QString hospital1 = QStringLiteral("DEMO-H001");
        const QString hospital2 = QStringLiteral("DEMO-H002");
        const QString scaleA = QStringLiteral("TEST-A");
        const QString scaleB = QStringLiteral("TEST-B");
        const QString draft = QStringLiteral("Draft");
        const QString submitted = QStringLiteral("Submitted");
        insert(1, patientA, hospital1, scaleA, QStringLiteral("2020-01-10"), draft, 0);
        insert(2, patientA, hospital2, scaleA, QStringLiteral("2020-01-20"), submitted, 1);
        insert(3, patientB, hospital1, scaleB, QStringLiteral("2020-01-20"), submitted, 2);
        insert(4, patientA, hospital1, scaleA, QVariant(), draft, 3);
        insert(5, patientA, hospital1, scaleA, QStringLiteral("2020-01-20"), draft, 2);
        insert(6, patientA, hospital1, scaleA, QStringLiteral("2020-01-20"), draft, 2);
        insert(7, patientB, hospital2, scaleB, QVariant(), draft, 4);

        const auto loaded = service.getAssessment(recordId(1));
        expect(loaded.ok() && loaded.data->assessmentId == recordId(1)
               && loaded.data->patientId == patientA && loaded.data->hospitalId == hospital1
               && loaded.data->scaleCode == scaleA && loaded.data->scaleVersion == QStringLiteral("test-1")
               && loaded.data->assessmentDate == QDate(2020, 1, 10)
               && loaded.data->status == AssessmentStatus::Draft
               && loaded.data->answers == sampleAnswers(), "single record readback mismatch");
        expect(loaded.data->createdAt.offsetFromUtc() == 0
               && loaded.data->updatedAt == loaded.data->createdAt, "record timestamps changed");
        const auto undated = service.getAssessment(recordId(4));
        expect(undated.ok() && !undated.data->assessmentDate.isValid(), "draft date should be missing");
        expectError(service.getAssessment(QStringLiteral(" \t ")), ErrorCode::ValidationError);
        expectError(service.getAssessment(QStringLiteral("missing")), ErrorCode::NotFound);
        expectError(service.getAssessment(QStringLiteral("' OR 1=1 --")), ErrorCode::NotFound);

        const auto find = [&](const AssessmentFilter& filter, qsizetype count) {
            const auto result = service.findAssessments(filter);
            expect(result.ok() && result.data.has_value(), "assessment query failed");
            expect(result.data->size() == count, "unexpected assessment count");
            return *result.data;
        };
        const auto ordered = find({}, 7);
        const QList<int> expectedOrder{3, 5, 6, 2, 1, 7, 4};
        for (qsizetype i = 0; i < expectedOrder.size(); ++i) {
            expect(ordered.at(i).assessmentId == recordId(expectedOrder.at(i)), "wrong assessment order");
            expect(ordered.at(i).answers == sampleAnswers(), "list query changed JSON values");
        }
        AssessmentFilter filter;
        filter.patientId = patientA;
        find(filter, 5);
        filter = {};
        filter.hospitalId = hospital2;
        find(filter, 2); // The evaluation hospital, not the patient's registration hospital.
        filter = {};
        filter.scaleCode = scaleB;
        find(filter, 2);
        filter.scaleCode = QStringLiteral("TEST");
        find(filter, 0);
        filter.scaleCode = QStringLiteral("' OR 1=1 --");
        find(filter, 0);
        filter = {};
        filter.patientId = QStringLiteral("missing");
        find(filter, 0);
        filter = {};
        filter.status = AssessmentStatus::Draft;
        find(filter, 5);
        filter.status = AssessmentStatus::Submitted;
        find(filter, 2);
        filter = {};
        filter.dateFrom = QDate(2020, 1, 10);
        filter.dateTo = QDate(2020, 1, 20);
        find(filter, 5);
        filter.dateFrom = QDate(2020, 1, 20);
        find(filter, 4); // Both date endpoints are inclusive.
        filter.dateTo = QDate(2020, 1, 10);
        const auto reversed = service.findAssessments(filter);
        expectError(reversed, ErrorCode::ValidationError);
        expect(!reversed.fieldErrors.isEmpty(), "reversed dates need field error");
        filter = {};
        filter.dateTo = QDate(2020, 1, 10);
        find(filter, 1);
        filter = {};
        filter.dateFrom = QDate(2020, 1, 15);
        find(filter, 4);
        filter.patientId = patientA;
        filter.hospitalId = hospital2;
        filter.scaleCode = scaleA;
        filter.dateTo = QDate(2020, 1, 20);
        filter.status = AssessmentStatus::Submitted;
        expect(find(filter, 1).first().assessmentId == recordId(2), "combined filters mismatch");
        filter.status = AssessmentStatus::Draft;
        find(filter, 0);
        filter = {};
        filter.status = static_cast<AssessmentStatus>(99);
        expectError(service.findAssessments(filter), ErrorCode::ValidationError);

        // Corruption must return a storage error, never a fabricated or partial record.
        const auto corrupt = [&](const QString& column, const QVariant& value, int number = 1) {
            expect(db.transaction(), "cannot begin corruption test");
            {
                QSqlQuery query(db);
                expect(query.prepare(QStringLiteral("UPDATE assessments SET ") + column
                       + QStringLiteral(" = :value WHERE assessmentId = :id")), "corruption prepare failed");
                query.bindValue(QStringLiteral(":value"), value);
                query.bindValue(QStringLiteral(":id"), recordId(number));
                expect(query.exec(), "corruption fixture failed");
            }
            expectError(service.getAssessment(recordId(number)), ErrorCode::StorageError);
            expectError(service.findAssessments({}), ErrorCode::StorageError);
            expect(db.rollback(), "cannot roll back corruption fixture");
        };
        corrupt(QStringLiteral("answers"), QStringLiteral("{broken"));
        corrupt(QStringLiteral("answers"), QStringLiteral("[]"));
        corrupt(QStringLiteral("answers"), QStringLiteral("null"));
        corrupt(QStringLiteral("assessmentDate"), QStringLiteral("2020-02-30"));
        corrupt(QStringLiteral("assessmentDate"), QVariant(), 2);
        corrupt(QStringLiteral("createdAt"), QStringLiteral("bad-time"));
        corrupt(QStringLiteral("updatedAt"), QStringLiteral("bad-time"));
        corrupt(QStringLiteral("scaleVersion"), QStringLiteral(""));
        find({}, 7);
        db.close();
        expectError(service.getAssessment(recordId(1)), ErrorCode::StorageError);
        expectError(service.findAssessments({}), ErrorCode::StorageError);

        QProcess restarted;
        restarted.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--verify-restart")});
        expect(restarted.waitForStarted(10000) && restarted.waitForFinished(30000), "restart failed");
        qInfo().noquote() << QString::fromUtf8(restarted.readAllStandardError());
        expect(restarted.exitStatus() == QProcess::NormalExit && restarted.exitCode() == 0, "restart verification failed");
        qInfo() << "PASS: assessment reads, filters, date boundaries, ordering, JSON and restart persistence";
        return 0;
    } catch (const std::exception& error) {
        qCritical() << "FAIL:" << error.what();
        return 1;
    }
}
