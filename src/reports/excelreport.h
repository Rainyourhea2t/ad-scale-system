#pragma once

#include "shared/service_contract.h"

namespace AdScale {

Result<TransferSummary> writeExcelReport(const QString& filePath,
    const QList<Assessment>& assessments, const QList<Patient>& patients,
    const QList<Hospital>& hospitals, const Statistics& statistics);

} // namespace AdScale
