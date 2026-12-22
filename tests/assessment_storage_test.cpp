#include "storage/database.h"
#include "storage/recordservice.h"
#include "storage/assessmentvalidation.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QJsonArray>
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
    if (!condition) throw std::runtime_error(message);
}

template<typename T>
static void expectError(const Result<T>& result, ErrorCode code, const QString& field = {})
{
    expect(result.code == code && !result.data.has_value(), "unexpected failure result");
    if (!field.isEmpty()) {
        bool found = false;
        for (const auto& error : result.fieldErrors) if (error.field == field) found = true;
        expect(found, "expected field error was not returned");
    }
}

static QJsonObject completeAnswers()
{
    // Synthetic values. Total is deliberately different from item sum: no automatic scoring.
    return {{"1", 0}, {"3-2", 0}, {"4-1", 0}, {"4-2", 0}, {"4-3", 0}, {"4-4", 0},
            {"4-5", 0}, {"4-6", 0}, {"5", 0}, {"6-1", 0}, {"6-2", 0}, {"6-3", 0},
            {"7-1", 0}, {"8-2", 0}, {"9-1", 0}, {"9-2", 0}, {"9-3", 0}, {"9-4", 0},
            {"10-1", 0}, {"10-2", 0}, {"T01", "09:00"}, {"T02", "09:20"}, {"S01", 25.0}};
}

static void testAnswerRules()
{
    const auto validate = [](const QJsonObject& answers, SaveMode mode = SaveMode::Draft) {
        return validateAssessmentAnswers(QStringLiteral("MOCAB"), QStringLiteral("1.0"), answers, mode);
    };
    const auto empty = validate({});
    expect(empty.ok() && empty.data->size() == 23, "empty draft should contain 23 null fields");
    for (const auto& value : *empty.data) expect(value.isNull(), "empty draft invented answers");
    const auto required = validate({}, SaveMode::Submit);
    expectError(required, ErrorCode::ValidationError);
    expect(required.fieldErrors.size() == 22, "wrong number of required fields");
    expect(validate(completeAnswers(), SaveMode::Submit).ok(), "complete answers should pass");
    auto answers = completeAnswers();
    answers.remove(QStringLiteral("S01"));
    const auto noTotal = validate(answers, SaveMode::Submit);
    expect(noTotal.ok() && noTotal.data->value(QStringLiteral("S01")).isNull(), "total should be optional and not calculated");

    const QMap<QString, int> maxima{{"1", 1}, {"3-2", 2}, {"4-1", 1}, {"4-2", 1}, {"4-3", 1},
        {"4-4", 1}, {"4-5", 1}, {"4-6", 1}, {"5", 3}, {"6-1", 1}, {"6-2", 1}, {"6-3", 1},
        {"7-1", 5}, {"8-2", 3}, {"9-1", 1}, {"9-2", 1}, {"9-3", 1}, {"9-4", 1}, {"10-1", 1}, {"10-2", 2}};
    for (auto it = maxima.cbegin(); it != maxima.cend(); ++it) {
        for (int score = 0; score <= it.value(); ++score) {
            expect(validate(QJsonObject{{it.key(), score}}).ok(), "valid item score rejected");
        }
        for (const QJsonValue& bad : {QJsonValue(-1), QJsonValue(it.value() + 1), QJsonValue(0.5),
                                     QJsonValue(true), QJsonValue(QStringLiteral("0")),
                                     QJsonValue(QStringLiteral("NA")), QJsonValue(QJsonArray{})}) {
            expectError(validate(QJsonObject{{it.key(), bad}}), ErrorCode::ValidationError,
                        QStringLiteral("answers.") + it.key());
        }
    }
    for (double score : {0.0, 25.0, 30.0}) expect(validate({{"S01", score}}).ok(), "valid manual total rejected");
    for (const QJsonValue& bad : {QJsonValue(-0.1), QJsonValue(30.1), QJsonValue(25.5), QJsonValue("30"), QJsonValue(false)}) {
        expectError(validate({{"S01", bad}}), ErrorCode::ValidationError, QStringLiteral("answers.S01"));
    }
    for (const QString& text : {QStringLiteral("24:00"), QStringLiteral("09:60"), QStringLiteral("9:00"),
                                QStringLiteral("09:00:00"), QStringLiteral(""), QStringLiteral(" 09:00")}) {
        expectError(validate({{"T01", text}}), ErrorCode::ValidationError, QStringLiteral("answers.T01"));
    }
    expect(validate({{"T01", "00:00"}, {"T02", "23:59"}}).ok(), "valid times rejected");
    expect(validate({{"T01", "09:00"}, {"T02", "09:00"}}).ok(), "equal times rejected");
    expectError(validate({{"T01", "10:00"}, {"T02", "09:59"}}), ErrorCode::ValidationError, QStringLiteral("answers.T02"));
    expectError(validate({{"unknown", 0}}), ErrorCode::ValidationError, QStringLiteral("answers.unknown"));
    expectError(validate({{QStringLiteral("3\u20112"), 0}}), ErrorCode::ValidationError);
}

int main(int argc, char* argv[])
{
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QCoreApplication app(argc, argv);
    try {
        if (app.arguments().value(1) == QStringLiteral("--verify-restart")) {
            expect(initializeDatabase(), "restart initialization failed");
            RecordService service;
            const auto record = service.getAssessment(app.arguments().value(2));
            expect(record.ok() && record.data->answers == completeAnswers()
                   && record.data->status == AssessmentStatus::Submitted
                   && record.data->hospitalId == QStringLiteral("DEMO-H002"), "restart lost submitted record");
            expect(record.data->createdAt.toString(Qt::ISODateWithMs) == app.arguments().value(3), "restart changed creation time");
            const auto draft = service.getAssessment(app.arguments().value(4));
            expect(draft.ok() && draft.data->status == AssessmentStatus::Draft
                   && !draft.data->assessmentDate.isValid()
                   && draft.data->answers.value(QStringLiteral("1")).toDouble(-1) == 0
                   && draft.data->answers.value(QStringLiteral("3-2")).isNull(), "restart lost incomplete draft");
            const auto all = service.findAssessments({});
            expect(all.ok() && all.data->size() == 2, "restart has duplicate or missing records");
            return 0;
        }

        testAnswerRules();
        QTemporaryDir temporary(QStringLiteral("./assessment-storage-test-XXXXXX"));
        expect(temporary.isValid(), "cannot create temporary database directory");
        qputenv("AD_SCALE_DATA_DIR", QDir::current().relativeFilePath(temporary.path()).toUtf8());
        expect(initializeDatabase() && seedDemoHospitals(), "database initialization failed");
        RecordService service;
        PatientInput patient;
        patient.name = QStringLiteral("量表保存测试患者");
        patient.hospitalId = QStringLiteral("DEMO-H001");
        const auto patient1 = service.savePatient(patient);
        const auto patient2 = service.savePatient(patient);
        expect(patient1.ok() && patient2.ok(), "cannot create test patients");

        AssessmentInput input;
        input.patientId = patient1.data->patientId;
        input.hospitalId = patient.hospitalId;
        input.scaleCode = QStringLiteral("MOCAB");
        input.scaleVersion = QStringLiteral("1.0");
        input.answers.insert(QStringLiteral("1"), 0);
        const auto first = service.saveAssessment(input, SaveMode::Draft);
        expect(first.ok() && first.data.has_value(), "cannot save initial draft");
        const Assessment original = *first.data;
        expect(!QUuid(original.assessmentId).isNull() && !original.assessmentId.contains('{'), "invalid assessment UUID");
        expect(original.status == AssessmentStatus::Draft && !original.assessmentDate.isValid()
               && original.createdAt == original.updatedAt && original.createdAt.offsetFromUtc() == 0, "invalid initial metadata");
        expect(original.answers.size() == 23 && original.answers.value(QStringLiteral("1")).toDouble(-1) == 0
               && original.answers.value(QStringLiteral("3-2")).isNull(), "draft did not preserve zero and missing values");
        input.assessmentId = original.assessmentId;
        input.answers = original.answers;
        input.answers.insert(QStringLiteral("3-2"), 2);
        const auto updated = service.saveAssessment(input, SaveMode::Draft);
        expect(updated.ok() && updated.data->assessmentId == original.assessmentId
               && updated.data->createdAt == original.createdAt, "draft update changed identity");
        auto all = service.findAssessments({});
        expect(all.ok() && all.data->size() == 1, "repeated save inserted duplicate");
        const auto unchanged = [&]() {
            const auto read = service.getAssessment(original.assessmentId);
            expect(read.ok() && read.data->answers == updated.data->answers
                   && read.data->updatedAt == updated.data->updatedAt && read.data->status == AssessmentStatus::Draft,
                   "failed save changed the draft");
        };
        auto bad = input;
        bad.answers.insert(QStringLiteral("3-2"), 3);
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::ValidationError, QStringLiteral("answers.3-2"));
        unchanged();
        expectError(service.saveAssessment(input, SaveMode::Submit), ErrorCode::ValidationError, QStringLiteral("assessmentDate"));
        unchanged();
        bad = input;
        bad.assessmentDate = QDate::currentDate();
        expectError(service.saveAssessment(bad, SaveMode::Submit), ErrorCode::ValidationError, QStringLiteral("answers.T01"));
        unchanged();
        bad = input;
        bad.assessmentDate = QDate::currentDate().addDays(1);
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::ValidationError, QStringLiteral("assessmentDate"));
        bad = input;
        bad.patientId = patient2.data->patientId;
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::ValidationError, QStringLiteral("patientId"));
        bad = input;
        bad.assessmentId.clear();
        bad.patientId = QStringLiteral("missing-patient");
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::NotFound, QStringLiteral("patientId"));
        bad = input;
        bad.hospitalId = QStringLiteral("missing-hospital");
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::NotFound, QStringLiteral("hospitalId"));
        bad = input;
        bad.assessmentId = QStringLiteral("missing-record");
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::NotFound);
        bad = input;
        bad.scaleCode = QStringLiteral("UNKNOWN");
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::UnsupportedVersion);
        bad = input;
        bad.scaleVersion = QStringLiteral("2.0");
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::UnsupportedVersion);
        bad.scaleVersion.clear();
        expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::ValidationError, QStringLiteral("scaleVersion"));
        expectError(service.saveAssessment(input, static_cast<SaveMode>(99)), ErrorCode::ValidationError, QStringLiteral("mode"));
        unchanged();

        // Force a write failure after validation and confirm transaction rollback.
        QSqlDatabase db = QSqlDatabase::database("adscale", false);
        {
            QSqlQuery query(db);
            expect(query.exec(QStringLiteral("CREATE TEMP TRIGGER reject_assessment_update BEFORE UPDATE ON assessments "
                                             "BEGIN SELECT RAISE(ABORT, 'test failure'); END")), "cannot create test trigger");
            bad = input;
            bad.answers.insert(QStringLiteral("1"), 1);
            expectError(service.saveAssessment(bad, SaveMode::Draft), ErrorCode::StorageError);
            unchanged();
            expect(query.exec(QStringLiteral("DROP TRIGGER reject_assessment_update")), "cannot drop test trigger");
        }
        input.answers = completeAnswers();
        input.assessmentDate = QDate(2020, 1, 10);
        input.hospitalId = QStringLiteral("DEMO-H002");
        const auto submitted = service.saveAssessment(input, SaveMode::Submit);
        expect(submitted.ok() && submitted.data->status == AssessmentStatus::Submitted
               && submitted.data->answers == completeAnswers()
               && submitted.data->createdAt == original.createdAt, "submission failed or modified manual scores");
        // Existing interface permits a submitted record to be saved as draft again.
        const auto draftAgain = service.saveAssessment(input, SaveMode::Draft);
        expect(draftAgain.ok() && draftAgain.data->status == AssessmentStatus::Draft, "cannot return to draft");
        expect(service.saveAssessment(input, SaveMode::Submit).ok(), "cannot resubmit same record");
        AssessmentInput another = input;
        another.assessmentId.clear();
        another.assessmentDate = QDate();
        another.answers = {{QStringLiteral("1"), 0}};
        const auto secondDraft = service.saveAssessment(another, SaveMode::Draft);
        expect(secondDraft.ok() && secondDraft.data->assessmentId != original.assessmentId, "new assessment reused old ID");
        all = service.findAssessments({});
        expect(all.ok() && all.data->size() == 2, "failed writes or repeated saves changed record count");

        db.close();
        expectError(service.saveAssessment(input, SaveMode::Submit), ErrorCode::StorageError);
        QProcess restarted;
        restarted.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--verify-restart"), original.assessmentId,
                        original.createdAt.toString(Qt::ISODateWithMs), secondDraft.data->assessmentId});
        expect(restarted.waitForStarted(10000) && restarted.waitForFinished(30000), "restart failed");
        qInfo().noquote() << QString::fromUtf8(restarted.readAllStandardError());
        expect(restarted.exitStatus() == QProcess::NormalExit && restarted.exitCode() == 0, "restart lost assessment data");
        qInfo() << "PASS: MOCAB rules, draft updates, submit, rollback, identity and restart persistence";
        return 0;
    } catch (const std::exception& error) {
        qCritical() << "FAIL:" << error.what();
        return 1;
    }
}
