#pragma once
#include "shared/service_contract.h"

namespace AdScale {

class ReportService final : public IReportService {
public:
    explicit ReportService(IRecordService& records);

    Result<Statistics> summarize(const AssessmentFilter& filter) override;
    Result<TransferSummary> exportData(
        const AssessmentFilter& filter, const QString& filePath) override;
    Result<TransferSummary> exportExcel(
        const AssessmentFilter& filter, const QString& filePath) override;

private:
    IRecordService& records_;
};

} // namespace AdScale
