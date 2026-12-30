#pragma once

#include "shared/service_contract.h"
#include <functional>

namespace AdScale {

class RecordService : public IRecordService
{
public:
    // 获取医院名单。
    Result<QList<Hospital>> listHospitals() override;

    // 新增或修改患者。
    Result<Patient> savePatient(const PatientInput& input) override;

    // 按编号读取一位患者。
    Result<Patient> getPatient(const QString& patientId) override;

    // 按条件查询患者。
    Result<QList<Patient>> findPatients(
        const PatientFilter& filter) override;

    // 保存量表草稿或正式提交。
    Result<Assessment> saveAssessment(
        const AssessmentInput& input,
        SaveMode mode) override;

    // 按编号读取一份量表记录。
    Result<Assessment> getAssessment(
        const QString& assessmentId) override;

    // 按条件查询量表记录。
    Result<QList<Assessment>> findAssessments(
        const AssessmentFilter& filter) override;

    // 导入并合并数据。
    Result<TransferSummary> importData(
        const QString& filePath) override;
    using ConfirmImport=std::function<bool(const TransferSummary&,const QList<FieldError>&)>;
    Result<TransferSummary> reviewImport(const QString& filePath,ConfirmImport confirm);
};

} // namespace AdScale
