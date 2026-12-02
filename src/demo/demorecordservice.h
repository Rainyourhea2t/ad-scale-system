#pragma once
#include "shared/service_contract.h"

namespace AdScale {

class DemoRecordService final : public IRecordService {
public:
    DemoRecordService();

    Result<QList<Hospital>> listHospitals() override;
    Result<Patient> savePatient(const PatientInput& input) override;
    Result<Patient> getPatient(const QString& patientId) override;
    Result<QList<Patient>> findPatients(const PatientFilter& filter) override;
    Result<Assessment> saveAssessment(const AssessmentInput& input, SaveMode mode) override;
    Result<Assessment> getAssessment(const QString& assessmentId) override;
    Result<QList<Assessment>> findAssessments(const AssessmentFilter& filter) override;
    Result<TransferSummary> importData(const QString& filePath) override;

private:
    QList<Hospital> hospitals_;
    QList<Patient> patients_;
    QList<Assessment> assessments_;
};

} // namespace AdScale
