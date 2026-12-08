#include "assessmentvalidation.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QTime>
#include <cmath>

namespace AdScale {

Result<QJsonObject> validateAssessmentAnswers(
    const QString& scaleCode, const QString& scaleVersion,
    const QJsonObject& answers, SaveMode mode)
{
    Result<QJsonObject> result;
    if (mode != SaveMode::Draft && mode != SaveMode::Submit) {
        result.code = ErrorCode::ValidationError;
        result.message = QStringLiteral("保存方式无效");
        result.fieldErrors.append({QStringLiteral("mode"), result.message});
        return result;
    }
    if (scaleCode != QStringLiteral("MOCAB") || scaleVersion != QStringLiteral("1.0")) {
        result.code = ErrorCode::UnsupportedVersion;
        result.message = QStringLiteral("当前仅支持 MOCAB 量表的 1.0 字段版本");
        result.fieldErrors.append({scaleCode != QStringLiteral("MOCAB")
                                  ? QStringLiteral("scaleCode") : QStringLiteral("scaleVersion"), result.message});
        return result;
    }

    QFile file(QStringLiteral(":/storage/scales/mocab-1.0.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        result.message = QStringLiteral("无法读取量表字段定义：") + file.errorString();
        return result;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    const QJsonObject definition = document.object();
    const QJsonArray fields = definition.value(QStringLiteral("fields")).toArray();
    if (parseError.error != QJsonParseError::NoError || !document.isObject() || fields.isEmpty()
        || definition.value(QStringLiteral("scaleCode")).toString() != scaleCode
        || definition.value(QStringLiteral("scaleVersion")).toString() != scaleVersion) {
        result.message = QStringLiteral("量表字段定义格式无效");
        return result;
    }

    QJsonObject normalized;
    QSet<QString> knownIds;
    for (const QJsonValue& entry : fields) {
        const QJsonObject field = entry.toObject();
        const QString id = field.value(QStringLiteral("id")).toString();
        const QString type = field.value(QStringLiteral("type")).toString();
        if (id.isEmpty() || knownIds.contains(id)
            || (type != QStringLiteral("number") && type != QStringLiteral("time"))) {
            result.message = QStringLiteral("量表字段定义包含重复题号或未知类型");
            return result;
        }
        knownIds.insert(id);
        const QString label = field.value(QStringLiteral("label")).toString();
        const QString errorField = QStringLiteral("answers.") + id;
        const QJsonValue value = answers.value(id);
        // 缺少键和显式 null 都表示未答，0 是正常答案。
        if (value.isUndefined() || value.isNull()) {
            normalized.insert(id, QJsonValue(QJsonValue::Null));
            if (mode == SaveMode::Submit && field.value(QStringLiteral("required")).toBool()) {
                result.fieldErrors.append({errorField, QStringLiteral("请填写：") + label});
            }
            continue;
        }
        normalized.insert(id, value);
        if (type == QStringLiteral("number")) {
            const double minimum = field.value(QStringLiteral("minimum")).toDouble();
            const double maximum = field.value(QStringLiteral("maximum")).toDouble();
            const bool integer = field.value(QStringLiteral("integer")).toBool();
            const double number = value.toDouble();
            if (!value.isDouble() || !std::isfinite(number) || number < minimum || number > maximum
                || (integer && std::trunc(number) != number)) {
                result.fieldErrors.append({errorField,
                    QStringLiteral("%1须填写 %2 至 %3 的%4")
                        .arg(label).arg(minimum).arg(maximum)
                        .arg(integer ? QStringLiteral("整数") : QStringLiteral("数字"))});
            }
        } else {
            const QString text = value.toString();
            const QTime time = QTime::fromString(text, QStringLiteral("HH:mm"));
            if (!value.isString() || !time.isValid() || time.toString(QStringLiteral("HH:mm")) != text) {
                result.fieldErrors.append({errorField, label + QStringLiteral("须填写合法的 HH:mm 时间，例如 09:05")});
            }
        }
    }
    for (auto it = answers.constBegin(); it != answers.constEnd(); ++it) {
        if (!knownIds.contains(it.key())) {
            result.fieldErrors.append({QStringLiteral("answers.") + it.key(), QStringLiteral("该题号不属于当前量表版本")});
        }
    }
    const QJsonObject order = definition.value(QStringLiteral("timeOrder")).toObject();
    const QString startId = order.value(QStringLiteral("start")).toString();
    const QString endId = order.value(QStringLiteral("end")).toString();
    const QTime start = QTime::fromString(normalized.value(startId).toString(), QStringLiteral("HH:mm"));
    const QTime end = QTime::fromString(normalized.value(endId).toString(), QStringLiteral("HH:mm"));
    if (start.isValid() && end.isValid() && end < start) {
        result.fieldErrors.append({QStringLiteral("answers.") + endId, QStringLiteral("测试结束时间不能早于开始时间")});
    }
    if (!result.fieldErrors.isEmpty()) {
        result.code = ErrorCode::ValidationError;
        result.message = QStringLiteral("量表答案不符合要求");
        return result;
    }
    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("量表答案校验通过");
    result.data = normalized;
    return result;
}

} // namespace AdScale
