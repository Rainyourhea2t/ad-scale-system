#include "demorecordservice.h"

namespace AdScale {
namespace {

template <typename T>
Result<T> readOnly()
{
    return {ErrorCode::StorageError, QStringLiteral("演示数据仅供查询和导出。"), {}, {}};
}

} // namespace

DemoRecordService::DemoRecordService()
{
    const QString hospitalOne = QStringLiteral("H001");
    const QString hospitalTwo = QStringLiteral("H002");
    const QString patientOne = QStringLiteral("d7d2cb03-fd31-465b-a0dd-33be063e0001");
    const QString patientTwo = QStringLiteral("d7d2cb03-fd31-465b-a0dd-33be063e0002");
    const auto timestamp = QDateTime::fromString(
        QStringLiteral("2026-11-18T02:30:00.000Z"), Qt::ISODateWithMs);
    hospitals_ = {
        {hospitalOne, QStringLiteral("演示医院一")},
        {hospitalTwo, QStringLiteral("演示医院二")}
    };
    patients_ = {
        {patientOne, hospitalOne, QStringLiteral("P001"), QStringLiteral("演示患者甲"),
            Sex::Female, {}, timestamp, timestamp},
        {patientTwo, hospitalTwo, QStringLiteral("P002"), QStringLiteral("演示患者乙"),
            Sex::Unknown, {}, timestamp, timestamp}
    };

    const QString scaleOne = QStringLiteral("DEMO-01");
    const QString scaleTwo = QStringLiteral("DEMO-02");
    const QString version = QStringLiteral("1.0");
    const QString answerId = QStringLiteral("A1");
    assessments_ = {
        {QStringLiteral("dc5de557-4c31-4f6d-bda8-ee4deae20001"), patientOne, hospitalTwo,
            scaleOne, version, QDate(2026, 11, 18), AssessmentStatus::Submitted,
            {{answerId, 0}}, timestamp, timestamp},
        {QStringLiteral("dc5de557-4c31-4f6d-bda8-ee4deae20002"), patientTwo, hospitalTwo,
            scaleTwo, version, QDate(2026, 11, 17), AssessmentStatus::Submitted,
            {{answerId, 1}}, timestamp, timestamp},
        {QStringLiteral("dc5de557-4c31-4f6d-bda8-ee4deae20003"), patientOne, hospitalOne,
            scaleOne, version, {}, AssessmentStatus::Draft,
            {{answerId, QJsonValue()}}, timestamp, timestamp}
    };
}

Result<QList<Hospital>> DemoRecordService::listHospitals()
{
    return {ErrorCode::Ok, {}, {}, hospitals_};
}

Result<Patient> DemoRecordService::savePatient(const PatientInput&)
{
    return readOnly<Patient>();
}

Result<Patient> DemoRecordService::getPatient(const QString& patientId)
{
    for (const auto& patient : patients_) {
        if (patient.patientId == patientId) {
            return {ErrorCode::Ok, {}, {}, patient};
        }
    }
    return {ErrorCode::NotFound, QStringLiteral("找不到患者。"), {}, {}};
}

Result<QList<Patient>> DemoRecordService::findPatients(const PatientFilter& filter)
{
    QList<Patient> matches;
    const QString keyword = filter.nameKeyword.trimmed();
    for (const auto& patient : patients_) {
        if ((!filter.hospitalId.isEmpty() && filter.hospitalId != patient.hospitalId)
            || (!filter.localPatientNo.isEmpty() && filter.localPatientNo != patient.localPatientNo)
            || (!keyword.isEmpty() && !patient.name.contains(keyword))) {
            continue;
        }
        matches.append(patient);
    }
    return {ErrorCode::Ok, {}, {}, matches};
}

Result<Assessment> DemoRecordService::saveAssessment(const AssessmentInput&, SaveMode)
{
    return readOnly<Assessment>();
}

Result<Assessment> DemoRecordService::getAssessment(const QString& assessmentId)
{
    for (const auto& assessment : assessments_) {
        if (assessment.assessmentId == assessmentId) {
            return {ErrorCode::Ok, {}, {}, assessment};
        }
    }
    return {ErrorCode::NotFound, QStringLiteral("找不到评估记录。"), {}, {}};
}

Result<QList<Assessment>> DemoRecordService::findAssessments(const AssessmentFilter& filter)
{
    if (filter.dateFrom.isValid() && filter.dateTo.isValid() && filter.dateFrom > filter.dateTo) {
        return {ErrorCode::ValidationError,
            QStringLiteral("起始日期应早于或等于结束日期。"), {}, {}};
    }

    QList<Assessment> matches;
    for (const auto& assessment : assessments_) {
        if ((!filter.patientId.isEmpty() && filter.patientId != assessment.patientId)
            || (!filter.hospitalId.isEmpty() && filter.hospitalId != assessment.hospitalId)
            || (!filter.scaleCode.isEmpty() && filter.scaleCode != assessment.scaleCode)
            || (filter.status && *filter.status != assessment.status)
            || (filter.dateFrom.isValid() && (!assessment.assessmentDate.isValid()
                    || assessment.assessmentDate < filter.dateFrom))
            || (filter.dateTo.isValid() && (!assessment.assessmentDate.isValid()
                    || assessment.assessmentDate > filter.dateTo))) {
            continue;
        }
        matches.append(assessment);
    }
    return {ErrorCode::Ok, {}, {}, matches};
}

Result<TransferSummary> DemoRecordService::importData(const QString&)
{
    return readOnly<TransferSummary>();
}

} // namespace AdScale
