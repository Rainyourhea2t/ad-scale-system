#include "storage/database.h"
#include "storage/snapshots.h"
#include "storage/recordservice.h"
#include "reports/reportservice.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUuid>
#include <stdexcept>

using namespace AdScale;
namespace {
void expect(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
template<typename T> T require(const Result<T>& result)
{
    if (!result.ok() || !result.data) throw std::runtime_error(result.message.toStdString());
    return *result.data;
}

void useDatabase(const QString& directory)
{
    if (QSqlDatabase::contains("adscale")) QSqlDatabase::database("adscale", false).close();
    qputenv("AD_SCALE_DATA_DIR", QDir::current().relativeFilePath(directory).toUtf8());
    expect(initializeDatabase(), "database initialization failed");
}

void write(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    expect(file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size(), "fixture write failed");
}
QJsonObject read(const QString& path)
{
    QFile file(path);
    expect(file.open(QIODevice::ReadOnly), "fixture read failed");
    return QJsonDocument::fromJson(file.readAll()).object();
}

QJsonObject snapshot()
{
    QJsonObject state;
    for (const auto& table : {"hospitals", "patients", "assessments"}) {
        QSqlQuery query(QSqlDatabase::database("adscale", false));
        expect(query.exec("SELECT * FROM " + QString::fromLatin1(table) + " ORDER BY 1"), "snapshot failed");
        QJsonArray rows;
        const int columns = QString::fromLatin1(table) == "hospitals" ? 2 : QString::fromLatin1(table) == "patients" ? 8 : 10;
        while (query.next()) {
            QJsonArray row;
            for (int column = 0; column < columns; ++column) row.append(QJsonValue::fromVariant(query.value(column)));
            rows.append(row);
        }
        state.insert(QString::fromLatin1(table), rows);
    }
    return state;
}

void expectFailure(RecordService& service, const QString& path, ErrorCode expected)
{
    const auto before = snapshot();
    const auto result = service.importData(path);
    if (result.code != expected) qCritical() << "Unexpected error:" << result.message << static_cast<int>(result.code);
    expect(result.code == expected && !result.data, "wrong failure result");
    expect(snapshot() == before, "failed import changed local data");
}

void setField(QJsonObject& root, const QString& arrayName, int index, const QString& field, const QJsonValue& value)
{
    auto array = root.value(arrayName).toArray();
    auto object = array[index].toObject();
    object.insert(field, value);
    array[index] = object;
    root.insert(arrayName, array);
}

QJsonObject makeSource(RecordService& service, const QString& exportPath)
{
    expect(seedDemoHospitals(), "seed hospitals failed");
    PatientInput patient;
    patient.hospitalId = "DEMO-H001";
    patient.localPatientNo = "0001";
    patient.name = QStringLiteral("虚构患者 O'测试");
    patient.sex = Sex::Unknown;
    const auto first = require(service.savePatient(patient));
    patient.hospitalId = "DEMO-H002";
    patient.name = first.name; // Same name, distinct patient; same local number across hospitals is valid.
    patient.birthDate = QDate(1960, 2, 29);
    const auto second = require(service.savePatient(patient));
    patient.localPatientNo.clear();
    patient.name = QStringLiteral("未评估虚构患者");
    require(service.savePatient(patient)); // Export is not a full database backup.

    AssessmentInput record;
    record.patientId = first.patientId;
    record.hospitalId = "DEMO-H002";
    record.scaleCode = "MOCAB";
    record.scaleVersion = "1.0";
    record.assessmentDate = QDate(2020, 1, 10);
    record.answers = {{"1", 0}, {"3-2", 0}, {"4-1", 0}, {"4-2", 0}, {"4-3", 0}, {"4-4", 0},
        {"4-5", 0}, {"4-6", 0}, {"5", 0}, {"6-1", 0}, {"6-2", 0}, {"6-3", 0},
        {"7-1", 0}, {"8-2", 0}, {"9-1", 0}, {"9-2", 0}, {"9-3", 0}, {"9-4", 0},
        {"10-1", 0}, {"10-2", 0}, {"T01", "09:00"}, {"T02", "09:20"}, {"S01", 25.0}};
    require(service.saveAssessment(record, SaveMode::Submit));
    record.patientId = second.patientId;
    record.hospitalId = "DEMO-H001";
    record.assessmentDate = QDate();
    record.answers = {{"1", 0}};
    require(service.saveAssessment(record, SaveMode::Draft));
    ReportService reports(service);
    const auto exported = require(reports.exportData({}, exportPath));
    expect(exported.hospitalCount == 2 && exported.patientCount == 2 && exported.assessmentCount == 2,
        "unexpected real export contents");
    return read(exportPath);
}

void runTests(const QTemporaryDir& directory)
{
    RecordService service;
    const auto originalPath = directory.filePath("original.json");
    const auto changedPath = directory.filePath("changed.json");
    useDatabase(directory.filePath("source"));
    const auto original = makeSource(service, originalPath);
    useDatabase(directory.filePath("target"));
    bool reviewed=false;
    auto canceled=service.reviewImport(originalPath,[&](const auto &s,const auto &issues){
        reviewed=issues.isEmpty() && s.patientCount==2 && s.assessmentCount==2;
        return false;
    });
    expect(reviewed && !canceled.ok(),"preview cancellation");
    auto counts = require(service.importData(originalPath));
    expect(counts.hospitalCount == 2 && counts.patientCount == 2 && counts.assessmentCount == 2
        && counts.skippedObjectCount == 0, "initial import counts wrong");
    ReportService reports(service);
    const auto roundtrip = directory.filePath("roundtrip.json");
    require(reports.exportData({}, roundtrip));
    expect(read(roundtrip) == original, "export/import/export changed IDs, timestamps, answers or relationships");
    const auto beforeRepeat = snapshot();
    counts = require(service.importData(originalPath));
    expect(counts.hospitalCount == 0 && counts.patientCount == 0 && counts.assessmentCount == 0
        && counts.skippedObjectCount == 6 && snapshot() == beforeRepeat, "reimport was not idempotent");

    const auto tryInvalid = [&](const QJsonObject& object, ErrorCode error = ErrorCode::ValidationError) {
        write(changedPath, QJsonDocument(object).toJson());
        expectFailure(service, changedPath, error);
    };
    auto changed = original;
    changed.insert("schemaVersion", 2);
    tryInvalid(changed, ErrorCode::UnsupportedVersion);
    changed.insert("schemaVersion", "1");
    tryInvalid(changed);
    changed = original;
    changed.remove("patients");
    tryInvalid(changed);
    changed = original;
    changed.insert("hospitals", QJsonObject{});
    tryInvalid(changed);
    changed = original;
    changed.insert("unexpected", true);
    tryInvalid(changed);
    for (const auto& key : {"patientId", "hospitalId", "localPatientNo", "name", "sex", "birthDate", "createdAt", "updatedAt"}) {
        changed = original;
        auto patients = changed.value("patients").toArray();
        auto object = patients[0].toObject();
        object.remove(key);
        patients[0] = object;
        changed.insert("patients", patients);
        tryInvalid(changed);
    }
    for (const auto& value : {QJsonValue(1), QJsonValue(""), QJsonValue("not-a-uuid")}) {
        changed = original;
        setField(changed, "patients", 0, "patientId", value);
        tryInvalid(changed);
    }
    for (const auto& value : {QJsonValue(""), QJsonValue(" "), QJsonValue(7)}) {
        changed = original;
        setField(changed, "hospitals", 0, "name", value);
        tryInvalid(changed);
    }
    changed = original;
    setField(changed, "patients", 0, "sex", "Other");
    tryInvalid(changed);
    for (const auto& value : {"2020-02-30", "2020-1-1", "2999-01-01", ""}) {
        changed = original;
        setField(changed, "patients", 0, "birthDate", value);
        tryInvalid(changed);
    }
    changed = original;
    setField(changed, "patients", 0, "updatedAt", "2000-01-01T00:00:00.000Z");
    tryInvalid(changed);
    changed = original;
    setField(changed, "patients", 0, "createdAt", "2020-01-01T00:00:00.000+08:00");
    tryInvalid(changed);
    // Export ordering places the submitted dated record before the undated draft.
    changed = original;
    setField(changed, "assessments", 0, "status", "Invalid");
    tryInvalid(changed);
    changed = original;
    setField(changed, "assessments", 0, "assessmentDate", QJsonValue());
    tryInvalid(changed);
    changed = original;
    setField(changed, "assessments", 0, "scaleCode", "OTHER");
    tryInvalid(changed, ErrorCode::UnsupportedVersion);
    changed = original;
    setField(changed, "assessments", 0, "scaleVersion", "2.0");
    tryInvalid(changed, ErrorCode::UnsupportedVersion);
    for (const auto& value : {QJsonValue(QJsonArray{}), QJsonValue("text"), QJsonValue()}) {
        changed = original;
        setField(changed, "assessments", 0, "answers", value);
        tryInvalid(changed);
    }
    for (const auto& value : {QJsonValue(99), QJsonValue("0"), QJsonValue(true), QJsonValue()}) {
        changed = original;
        auto answers = original.value("assessments").toArray()[0].toObject().value("answers").toObject();
        answers.insert("1", value);
        setField(changed, "assessments", 0, "answers", answers);
        tryInvalid(changed);
    }
    changed = original;
    auto draftAnswers = original.value("assessments").toArray()[1].toObject().value("answers").toObject();
    draftAnswers.remove("S01");
    setField(changed, "assessments", 1, "answers", draftAnswers);
    tryInvalid(changed); // No silent completion of incomplete exchange packages.
    changed = original;
    changed.insert("hospitals", QJsonArray{});
    tryInvalid(changed); // Local references are not a substitute for a complete package.
    changed = original;
    changed.insert("patients", QJsonArray{});
    tryInvalid(changed);
    changed = original;
    setField(changed, "assessments", 0, "hospitalId", "MISSING");
    tryInvalid(changed);

    // Conflicts include their object IDs and do not partially add a new hospital.
    changed = original;
    auto hospitals = original.value("hospitals").toArray();
    hospitals.append(QJsonObject{{"hospitalId", "NEW-HOSPITAL"}, {"name", QStringLiteral("新虚构医院")}});
    changed.insert("hospitals", hospitals);
    setField(changed, "hospitals", 0, "name", QStringLiteral("已更名医院"));
    setField(changed, "patients", 0, "name", QStringLiteral("另一个姓名"));
    auto validAnswers = original.value("assessments").toArray()[0].toObject().value("answers").toObject();
    validAnswers.insert("1", 1);
    setField(changed, "assessments", 0, "answers", validAnswers);
    tryInvalid(changed, ErrorCode::Conflict);
    bool blocked=false;
    const auto conflict = service.reviewImport(changedPath,[&](const auto &,const auto &issues){
        blocked=!issues.isEmpty();return true;
    });
    expect(blocked,"conflict preview");
    expect(conflict.fieldErrors.size() == 3 && conflict.message.contains("整包未写入"), "conflicts were not listed");

    changed = original;
    auto patients = original.value("patients").toArray();
    auto duplicatePatient = patients[0].toObject();
    duplicatePatient.insert("patientId", QUuid::createUuid().toString(QUuid::WithoutBraces));
    patients.append(duplicatePatient);
    changed.insert("patients", patients);
    tryInvalid(changed, ErrorCode::Conflict); // In-package local number conflict.
    changed = original;
    auto duplicateHospitals = original.value("hospitals").toArray();
    auto duplicateHospital = duplicateHospitals[0].toObject();
    duplicateHospital.insert("name", QStringLiteral("包内不同名称"));
    duplicateHospitals.append(duplicateHospital);
    changed.insert("hospitals", duplicateHospitals);
    tryInvalid(changed, ErrorCode::Conflict);
    duplicateHospitals = original.value("hospitals").toArray();
    duplicateHospitals.append(duplicateHospitals[0]);
    changed.insert("hospitals", duplicateHospitals);
    write(changedPath, QJsonDocument(changed).toJson());
    counts = require(service.importData(changedPath));
    expect(counts.skippedObjectCount == 7 && snapshot() == beforeRepeat, "identical duplicate handling wrong");
    useDatabase(directory.filePath("duplicate-target"));
    counts = require(service.importData(changedPath));
    expect(counts.hospitalCount == 2 && counts.patientCount == 2 && counts.assessmentCount == 2
        && counts.skippedObjectCount == 1, "new package duplicate counts wrong");

    useDatabase(directory.filePath("mixed-target"));
    expect(seedDemoHospitals(), "mixed target setup failed");
    counts = require(service.importData(originalPath));
    expect(counts.hospitalCount == 0 && counts.patientCount == 2 && counts.assessmentCount == 2
        && counts.skippedObjectCount == 2, "mixed existing/new object counts wrong");

    expectFailure(service, directory.filePath("missing.json"), ErrorCode::FileError);
    for (const auto& bytes : {QByteArray(), QByteArray("{"), QByteArray("[]"), QByteArray("not json")}) {
        write(changedPath, bytes);
        expectFailure(service, changedPath, ErrorCode::FileError);
    }
    auto invalidUtf8 = QJsonDocument(original).toJson();
    invalidUtf8.replace("DEMO-H001", QByteArray("BAD-") + char(0xff));
    write(changedPath, invalidUtf8);
    expectFailure(service, changedPath, ErrorCode::FileError);
    {
        QFile large(changedPath);
        expect(large.open(QIODevice::WriteOnly) && large.resize(50LL * 1024 * 1024 + 1), "large file fixture failed");
    }
    expectFailure(service, changedPath, ErrorCode::FileError);
    write(changedPath, QJsonDocument(QJsonObject{{"schemaVersion", 1}, {"hospitals", QJsonArray{}},
        {"patients", QJsonArray{}}, {"assessments", QJsonArray{}}}).toJson());
    counts = require(service.importData(changedPath));
    expect(counts.hospitalCount == 0 && counts.patientCount == 0 && counts.assessmentCount == 0
        && counts.skippedObjectCount == 0, "empty package should be a no-op");

    useDatabase(directory.filePath("local-conflict"));
    expect(seedDemoHospitals(), "seed failed");
    const auto importedPatient = original.value("patients").toArray()[0].toObject();
    PatientInput local;
    local.hospitalId = importedPatient.value("hospitalId").toString();
    local.localPatientNo = importedPatient.value("localPatientNo").toString();
    local.name = QStringLiteral("本地不同患者");
    require(service.savePatient(local));
    expectFailure(service, originalPath, ErrorCode::Conflict);

    useDatabase(directory.filePath("rollback"));
    {
        QSqlQuery trigger(QSqlDatabase::database("adscale", false));
        expect(trigger.exec("CREATE TEMP TRIGGER reject_import BEFORE INSERT ON assessments "
            "BEGIN SELECT RAISE(ABORT, 'simulated write error'); END"), "trigger setup failed");
    }
    expectFailure(service, originalPath, ErrorCode::StorageError); // Hospitals/patients must roll back too.
    {
        QSqlQuery query(QSqlDatabase::database("adscale", false));
        expect(query.exec("DROP TRIGGER reject_import"), "trigger cleanup failed");
    }
    counts = require(service.importData(originalPath));
    expect(counts.hospitalCount == 2 && counts.patientCount == 2 && counts.assessmentCount == 2,
        "failed import left a broken transaction");
    QSqlDatabase::database("adscale", false).close();
    const auto closed = service.importData(originalPath);
    expect(closed.code == ErrorCode::StorageError && !closed.data, "closed database error missing");
    QProcess restarted;
    restarted.start(QCoreApplication::applicationFilePath(), {"--verify-restart", originalPath});
    expect(restarted.waitForStarted(10000) && restarted.waitForFinished(30000), "restart failed");
    qInfo().noquote() << QString::fromUtf8(restarted.readAllStandardError());
    expect(restarted.exitStatus() == QProcess::NormalExit && restarted.exitCode() == 0, "restart verification failed");
}
QJsonObject indexedPackage(QJsonObject root)
{
    for (const auto& entry : {qMakePair("hospitals", "hospitalId"),
                              qMakePair("patients", "patientId"),
                              qMakePair("assessments", "assessmentId")}) {
        QJsonObject objects;
        for (const auto& value : root.value(entry.first).toArray()) {
            const auto object = value.toObject();
            objects.insert(object.value(entry.second).toString(), object);
        }
        root.insert(entry.first, objects);
    }
    return root;
}

void verifySimulationData(const QString& sourceDirectory, const QTemporaryDir& temporary)
{
    useDatabase(temporary.filePath("simulation"));
    RecordService service;
    const QDir files(sourceDirectory);
    const auto path = files.filePath("mocab-demo-v1.json");
    const auto counts = require(service.importData(path));
    expect(counts.hospitalCount == 2 && counts.patientCount == 10 && counts.assessmentCount == 20
        && counts.skippedObjectCount == 0, "simulation initial counts wrong");
    const auto patients = require(service.findPatients({}));
    const auto records = require(service.findAssessments({}));
    expect(patients.size() == 10 && records.size() == 20, "simulation records missing");
    int drafts = 0, submitted = 0, crossHospital = 0, unknownBirth = 0;
    QMap<QString, int> visits;
    for (const auto& patient : patients) {
        if (!patient.birthDate.isValid()) ++unknownBirth;
        expect(patient.localPatientNo.startsWith("000"), "leading zeros lost");
    }
    for (const auto& record : records) {
        ++visits[record.patientId];
        const auto patient = require(service.getPatient(record.patientId));
        if (patient.hospitalId != record.hospitalId) ++crossHospital;
        expect(record.answers.size() == 23 && record.answers.value("S01").isNull(), "answer fields changed");
        if (record.status == AssessmentStatus::Draft) {
            ++drafts;
            expect(!record.assessmentDate.isValid() && record.answers.value("1").isDouble()
                && record.answers.value("1").toInt(-1) == 0 && record.answers.value("3-2").isNull(),
                "draft zero/null/date changed");
        } else ++submitted;
    }
    expect(drafts == 5 && submitted == 15 && crossHospital == 10 && unknownBirth == 1,
        "simulation coverage counts wrong");
    for (int count : visits) expect(count == 2, "expected two visits per patient");
    const auto before = snapshot();
    const auto duplicate = require(service.importData(path));
    expect(duplicate.hospitalCount == 0 && duplicate.patientCount == 0 && duplicate.assessmentCount == 0
        && duplicate.skippedObjectCount == 32 && snapshot() == before, "simulation duplicate changed data");
    expectFailure(service, files.filePath("negative-cases/conflicting-patient.json"), ErrorCode::Conflict);
    expectFailure(service, files.filePath("negative-cases/invalid-score.json"), ErrorCode::ValidationError);
    ReportService reports(service);
    const auto exported = temporary.filePath("simulation-export.json");
    require(reports.exportData({}, exported));
    expect(indexedPackage(read(exported)) == indexedPackage(read(path)), "simulation export changed content");
    QSqlDatabase::database("adscale", false).close();
    expect(initializeDatabase() && snapshot() == before, "simulation did not persist after reopen");
    expect(require(service.importData(path)).skippedObjectCount == 32, "reopened database lost IDs");
    QSqlDatabase::database("adscale", false).close();
    qInfo() << "PASS: simulation package, 2/10/20 counts, duplicate=32, conflicts, invalid scores, roundtrip and reopen";
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QCoreApplication app(argc, argv);
    try {
        if(app.arguments().size()==3 && app.arguments()[1]=="--p1"){
            QTemporaryDir temp;
            expect(temp.isValid(),"P1 test directory");
            expect(initializeDatabase(temp.path()),"P1 database");
            RecordService service;
            const auto source=app.arguments()[2];
            const auto first=source+"/01-import.json";
            const auto backup=Snapshots::save();
            expect(require(service.importData(first)).hospitalCount==2,"sample import");
            expect(require(service.importData(first)).skippedObjectCount==2,"repeat");
            bool preview=false;
            auto result=service.reviewImport(source+"/02-conflict.json",[&](const auto &s,const auto &issues){
                preview=issues.size()==1 && s.hospitalCount==1;
                return false;
            });
            expect(preview && !result.ok() && !Access::run("SELECT 1 FROM hospitals WHERE hospitalId='P1-TEST-103'").next(),"conflict");
            const auto automatic=Snapshots::restore(backup);
            auto exists=[](){return Access::run("SELECT 1 FROM hospitals WHERE hospitalId='P1-TEST-101'").next();};
            expect(!exists(),"manual restore");
            Snapshots::restore(automatic);
            expect(exists(),"undo");
            QSqlDatabase::database("adscale").close();
            return 0;
        }
        if (app.arguments().size() == 3 && app.arguments()[1] == "--simulation-data") {
            QTemporaryDir directory(QDir::current().filePath("simulation-data-test-XXXXXX"));
            expect(directory.isValid(), "simulation temporary directory failed");
            verifySimulationData(app.arguments()[2], directory);
            return 0;
        }
        if (app.arguments().size() == 3 && app.arguments()[1] == "--verify-restart") {
            expect(initializeDatabase(), "reopen database failed");
            RecordService service;
            const auto counts = require(service.importData(app.arguments()[2]));
            expect(counts.skippedObjectCount == 6 && counts.assessmentCount == 0, "restart lost imported records");
            ReportService reports(service);
            QTemporaryDir temp(QDir::current().filePath("import-restart-XXXXXX"));
            expect(temp.isValid(), "restart directory failed");
            const auto path = temp.filePath("again.json");
            require(reports.exportData({}, path));
            expect(read(path) == read(app.arguments()[2]), "restart changed exported contents");
            QSqlDatabase::database("adscale", false).close();
            qInfo() << "PASS: imported records survive restart unchanged";
            return 0;
        }
        QTemporaryDir directory(QDir::current().filePath("data-import-test-XXXXXX"));
        expect(directory.isValid(), "test directory failed");
        runTests(directory);
        useDatabase(directory.filePath("maintenance"));
        auto backup=Snapshots::save();
        Access::run("INSERT INTO hospitals VALUES('test-recovery','测试医院')");
        auto rollback=Snapshots::restore(backup);
        expect(!Access::run("SELECT 1 FROM hospitals WHERE hospitalId='test-recovery'").next(),"restore failed");
        Snapshots::restore(rollback);
        expect(Access::run("SELECT 1 FROM hospitals WHERE hospitalId='test-recovery'").next(),"undo failed");
        write(Snapshots::directory()+"/"+backup,"bad");
        bool rejected=false;
        try{Snapshots::restore(backup);}catch(const QString &){rejected=true;}
        expect(rejected && Access::run("SELECT 1 FROM hospitals WHERE hospitalId='test-recovery'").next(),"damaged backup accepted");
        QSqlDatabase::database("adscale").close();
        qInfo() << "PASS: real export/import, duplicates, conflicts, validation, atomic rollback and restart";
        return 0;
    } catch(const QString &e){qCritical()<<e;return 1;}
    catch (const std::exception& error) {
        if (QSqlDatabase::contains("adscale")) QSqlDatabase::database("adscale", false).close();
        qCritical() << "FAIL:" << error.what();
        return 1;
    }
}
