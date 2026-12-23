#include "storage/access.h"
#include "reportservice.h"
#include "excelreport.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <utility>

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

Statistics summarizeRecords(const QList<Assessment>& records)
{
    Statistics statistics;
    QSet<QString> patientIds;
    for (const auto& record : records) {
        patientIds.insert(record.patientId);
        ++statistics.countByScale[record.scaleCode];
        if (record.status == AssessmentStatus::Draft) {
            ++statistics.draftCount;
        } else {
            ++statistics.submittedCount;
        }
    }
    statistics.patientCount = patientIds.size();
    statistics.assessmentCount = records.size();
    return statistics;
}

struct ExportReferences {
    QList<Patient> patients;
    QList<Hospital> hospitals;
};

Result<ExportReferences> collectReferences(
    IRecordService& service, const QList<Assessment>& records)
{
    ExportReferences references;
    QSet<QString> hospitalIds;
    QSet<QString> patientIds;
    for (const auto& record : records) {
        hospitalIds.insert(record.hospitalId);
        if (patientIds.contains(record.patientId)) {
            continue;
        }
        const auto patient = service.getPatient(record.patientId);
        if (!patient.ok()) {
            return {patient.code, patient.message, patient.fieldErrors, {}};
        }
        references.patients.append(*patient.data);
        patientIds.insert(record.patientId);
        hospitalIds.insert(patient.data->hospitalId);
    }

    if (!hospitalIds.isEmpty()) {
        const auto hospitalList = service.listHospitals();
        if (!hospitalList.ok()) {
            return {hospitalList.code, hospitalList.message, hospitalList.fieldErrors, {}};
        }
        for (const auto& hospital : *hospitalList.data) {
            if (hospitalIds.remove(hospital.hospitalId)) {
                references.hospitals.append(hospital);
            }
        }
        if (!hospitalIds.isEmpty()) {
            return {ErrorCode::NotFound,
                QStringLiteral("找不到评估记录或患者引用的医院。"), {}, {}};
        }
    }
    return {ErrorCode::Ok, {}, {}, std::move(references)};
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
    return {ErrorCode::Ok, {}, {}, summarizeRecords(*records.data)};
}

Result<TransferSummary> ReportService::exportData(
    const AssessmentFilter& filter, const QString& filePath)
{
    if(!Access::admin() || !Access::logFile(filePath,"申请导出 exportData"))return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    const auto records = records_.findAssessments(filter);
    if (!records.ok()) {
        return {records.code, records.message, records.fieldErrors, {}};
    }
    const auto references = collectReferences(records_, *records.data);
    if (!references.ok()) {
        return {references.code, references.message, references.fieldErrors, {}};
    }

    QJsonArray assessments;
    for (const auto& record : *records.data) {
        assessments.append(assessmentJson(record));
    }
    QJsonArray patients;
    for (const auto& patient : references.data->patients) {
        patients.append(patientJson(patient));
    }
    QJsonArray hospitals;
    for (const auto& hospital : references.data->hospitals) {
        hospitals.append(QJsonObject{
            {QStringLiteral("hospitalId"), hospital.hospitalId},
            {QStringLiteral("name"), hospital.name}
        });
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
    if(!Access::logFile(filePath,"完成 JSON 导出"))return {ErrorCode::StorageError,"文件已写入，审计记录失败",{}, {}};
    return {ErrorCode::Ok, {}, {}, summary};
}

Result<TransferSummary> ReportService::exportExcel(
    const AssessmentFilter& filter, const QString& filePath)
{
    if(!Access::admin() || !Access::logFile(filePath,"申请导出 exportExcel"))return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    const auto records = records_.findAssessments(filter);
    if (!records.ok()) {
        return {records.code, records.message, records.fieldErrors, {}};
    }
    const auto references = collectReferences(records_, *records.data);
    if (!references.ok()) {
        return {references.code, references.message, references.fieldErrors, {}};
    }
    auto result=writeExcelReport(filePath, *records.data, references.data->patients,
        references.data->hospitals, summarizeRecords(*records.data));
    if(result.ok() && !Access::logFile(filePath,"完成 Excel 导出"))return {ErrorCode::StorageError,"文件已写入，审计记录失败",{}, {}};
    return result;
}

} // namespace AdScale
