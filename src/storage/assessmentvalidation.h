#pragma once

#include "shared/service_contract.h"

#include <QJsonArray>
namespace AdScale {
QJsonArray entryFields(const QString &code, const QJsonArray &base);
QJsonObject normalizeResidents(QJsonObject answers);

// 校验答案并补齐未填写的题号为 null，不自动计算或修改分数。
Result<QJsonObject> validateAssessmentAnswers(
    const QString& scaleCode, const QString& scaleVersion,
    const QJsonObject& answers, SaveMode mode);

} // namespace AdScale
