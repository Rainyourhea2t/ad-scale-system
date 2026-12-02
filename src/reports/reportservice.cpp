#include "reportservice.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

namespace AdScale {
namespace {

QJsonValue dateValue(const QDate& date)
{
    return date.isValid() ? QJsonValue(date.toString(Qt::ISODate)) : QJsonValue();
}

QString sexName(Sex sex)
{
    switch (sex) {
    case Sex::Male: return QStringLiteral("Male");
    case Sex::Female: return QStringLiteral("Female");
    case Sex::Unknown: return QStringLiteral("Unknown");
    }
    return QStringLiteral("Unknown");
}

QJsonObject patientJson(const Patient& patient)
{
    return {
        {QStringLiteral("patientId"), patient.patientId},
        {QStringLiteral("hospitalId"), patient.hospitalId},
        {QStringLiteral("localPatientNo"), patient.localPatientNo},
        {QStringLiteral("name"), patient.name},
        {QStringLiteral("sex"), sexName(patient.sex)},
        {QStringLiteral("birthDate"), dateValue(patient.birthDate)},
        {QStringLiteral("createdAt"), patient.createdAt.toUTC().toString(Qt::ISODateWithMs)},
        {QStringLiteral("updatedAt"), patient.updatedAt.toUTC().toString(Qt::ISODateWithMs)}
    };
}

QJsonObject assessmentJson(const Assessment& assessment)
{
    return {
        {QStringLiteral("assessmentId"), assessment.assessmentId},
        {QStringLiteral("patientId"), assessment.patientId},
        {QStringLiteral("hospitalId"), assessment.hospitalId},
        {QStringLiteral("scaleCode"), assessment.scaleCode},
        {QStringLiteral("scaleVersion"), assessment.scaleVersion},
        {QStringLiteral("assessmentDate"), dateValue(assessment.assessmentDate)},
        {QStringLiteral("status"), assessment.status == AssessmentStatus::Draft
            ? QStringLiteral("Draft") : QStringLiteral("Submitted")},
        {QStringLiteral("answers"), assessment.answers},
        {QStringLiteral("createdAt"), assessment.createdAt.toUTC().toString(Qt::ISODateWithMs)},
        {QStringLiteral("updatedAt"), assessment.updatedAt.toUTC().toString(Qt::ISODateWithMs)}
    };
}

} // namespace

ReportService::ReportService(IRecordService& records) : records_(records)
{
}

Result<Statistics> ReportService::summarize(const AssessmentFilter& filter)
{
    const auto records = records_.findAssessments(filter);
    if (!records.ok()) {
        return {records.code, records.message, records.fieldErrors, {}};
    }

    Statistics statistics;
    QSet<QString> patientIds;
    for (const auto& record : *records.data) {
        patientIds.insert(record.patientId);
        ++statistics.countByScale[record.scaleCode];
        if (record.status == AssessmentStatus::Draft) {
            ++statistics.draftCount;
        } else {
            ++statistics.submittedCount;
        }
    }
    statistics.patientCount = patientIds.size();
    statistics.assessmentCount = records.data->size();
    return {ErrorCode::Ok, {}, {}, statistics};
}

Result<TransferSummary> ReportService::exportData(
    const AssessmentFilter& filter, const QString& filePath)
{
    const auto records = records_.findAssessments(filter);
    if (!records.ok()) {
        return {records.code, records.message, records.fieldErrors, {}};
    }

    QSet<QString> hospitalIds;
    QSet<QString> patientIds;
    QJsonArray assessments;
    QJsonArray patients;
    for (const auto& record : *records.data) {
        assessments.append(assessmentJson(record));
        hospitalIds.insert(record.hospitalId);
        if (patientIds.contains(record.patientId)) {
            continue;
        }
        const auto patient = records_.getPatient(record.patientId);
        if (!patient.ok()) {
            return {patient.code, patient.message, patient.fieldErrors, {}};
        }
        patients.append(patientJson(*patient.data));
        patientIds.insert(record.patientId);
        hospitalIds.insert(patient.data->hospitalId);
    }

    QJsonArray hospitals;
    if (!hospitalIds.isEmpty()) {
        const auto hospitalList = records_.listHospitals();
        if (!hospitalList.ok()) {
            return {hospitalList.code, hospitalList.message, hospitalList.fieldErrors, {}};
        }
        for (const auto& hospital : *hospitalList.data) {
            if (hospitalIds.remove(hospital.hospitalId)) {
                hospitals.append(QJsonObject{
                    {QStringLiteral("hospitalId"), hospital.hospitalId},
                    {QStringLiteral("name"), hospital.name}
                });
            }
        }
        if (!hospitalIds.isEmpty()) {
            return {ErrorCode::NotFound,
                QStringLiteral("找不到评估记录或患者引用的医院。"), {}, {}};
        }
    }

    const QJsonDocument document(QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("hospitals"), hospitals},
        {QStringLiteral("patients"), patients},
        {QStringLiteral("assessments"), assessments}
    });
    const QByteArray contents = document.toJson();
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()
        || !file.commit()) {
        return {ErrorCode::FileError,
            QStringLiteral("无法保存导出文件（%1）。").arg(file.errorString()), {}, {}};
    }

    TransferSummary summary;
    summary.hospitalCount = hospitals.size();
    summary.patientCount = patients.size();
    summary.assessmentCount = assessments.size();
    return {ErrorCode::Ok, {}, {}, summary};
}

} // namespace AdScale
