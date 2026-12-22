#include "assessmentvalidation.h"

#include <QDate>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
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
    // Codes are case-sensitive. Only bundled definitions can be opened.
    static const QRegularExpression codePattern(QStringLiteral("^[A-Z][A-Z0-9]*$"));
    const QString path = QStringLiteral(":/storage/scales/%1-1.0.json").arg(scaleCode.toLower());
    if (!codePattern.match(scaleCode).hasMatch() || scaleVersion != QStringLiteral("1.0") || !QFile::exists(path)) {
        result.code = ErrorCode::UnsupportedVersion;
        result.message = QStringLiteral("不支持该量表或字段版本：%1 / %2").arg(scaleCode, scaleVersion);
        result.fieldErrors.append({scaleVersion != QStringLiteral("1.0")
                                  ? QStringLiteral("scaleVersion") : QStringLiteral("scaleCode"), result.message});
        return result;
    }
    QFile file(path);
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
    const QSet<QString> types = {"number", "time", "date", "text", "choice", "multiChoice"};
    // Dependencies must precede children, so clearing a parent also clears grandchildren.
    for (const auto& entry : fields) {
        const auto field = entry.toObject();
        const auto id = field.value("id").toString();
        const auto type = field.value("type").toString();
        if (id.isEmpty() || knownIds.contains(id) || !types.contains(type)) {
            result.message = QStringLiteral("量表字段定义包含重复题号或未知类型");
            return result;
        }
        for (const auto& item : field.value("applicableWhen").toArray()) {
            const auto condition = item.toObject();
            if (!knownIds.contains(condition.value("field").toString()) || condition.value("values").toArray().isEmpty()) {
                result.message = QStringLiteral("量表字段条件须引用已定义的父题");
                return result;
            }
        }
        knownIds.insert(id);
    }
    for (const auto& entry : fields) {
        const auto field = entry.toObject();
        const auto id = field.value("id").toString();
        const auto type = field.value("type").toString();
        const auto label = field.value("label").toString();
        const auto errorField = QStringLiteral("answers.") + id;
        auto error = [&](const QString& message) { result.fieldErrors.append({errorField, label + message}); };
        bool applicable = true;
        for (const auto& item : field.value("applicableWhen").toArray()) {
            const auto condition = item.toObject();
            if (!condition.value("values").toArray().contains(normalized.value(condition.value("field").toString()))) {
                applicable = false;
                break;
            }
        }
        const auto value = answers.value(id);
        if (!applicable || value.isUndefined() || value.isNull()) {
            normalized.insert(id, QJsonValue::Null);
            if (applicable && mode == SaveMode::Submit && field.value("required").toBool())
                error(QStringLiteral("未填写"));
            continue;
        }
        normalized.insert(id, value);
        // A typed NA marker is distinct from the numeric zero and JSON null.
        if (field.value("allowNA").toBool() && value.isString() && value.toString() == QStringLiteral("NA"))
            continue;
        if (type == "number") {
            const double number = value.toDouble();
            bool valid = value.isDouble() && std::isfinite(number);
            if (field.contains("minimum")) valid = valid && number >= field.value("minimum").toDouble();
            if (field.contains("maximum")) valid = valid && number <= field.value("maximum").toDouble();
            if (field.value("integer").toBool()) valid = valid && std::trunc(number) == number;
            if (field.contains("allowedValues")) valid = valid && field.value("allowedValues").toArray().contains(value);
            if (field.contains("decimals")) {
                const double scaled = number * std::pow(10.0, field.value("decimals").toInt());
                valid = valid && std::isfinite(scaled) && std::abs(scaled - std::round(scaled)) < 1e-7;
            }
            if (!valid) error(QStringLiteral("的数值类型、范围或精度不符合字段规则"));
        } else if (type == "time") {
            const auto text = value.toString();
            const auto time = QTime::fromString(text, QStringLiteral("HH:mm"));
            if (!value.isString() || !time.isValid() || time.toString(QStringLiteral("HH:mm")) != text)
                error(QStringLiteral("须填写合法的 HH:mm 时间，例如 09:05"));
        } else if (type == "date") {
            const auto text = value.toString();
            const auto date = QDate::fromString(text, QStringLiteral("yyyy-MM-dd"));
            if (!value.isString() || !date.isValid() || date.toString(QStringLiteral("yyyy-MM-dd")) != text)
                error(QStringLiteral("须填写合法的 YYYY-MM-DD 日期"));
        } else if (type == "text") {
            const auto text = value.toString();
            bool valid = value.isString() && !text.trimmed().isEmpty();
            if (field.contains("minLength")) valid = valid && text.size() >= field.value("minLength").toInt();
            if (field.contains("maxLength")) valid = valid && text.size() <= field.value("maxLength").toInt();
            if (field.contains("pattern")) {
                const QRegularExpression pattern(field.value("pattern").toString());
                valid = valid && pattern.isValid() && pattern.match(text).hasMatch();
            }
            if (!valid) error(QStringLiteral("的文字长度或格式不符合字段规则；未答请传 null"));
        } else if (type == "choice") {
            if (!value.isString() || !field.value("options").toArray().contains(value))
                error(QStringLiteral("须填写字段字典中的单选编码字符串"));
        } else if (type == "multiChoice") {
            const auto choices = value.toArray();
            QSet<QString> selected;
            bool valid = value.isArray() && !choices.isEmpty();
            for (const auto& choice : choices) {
                valid = valid && choice.isString() && field.value("options").toArray().contains(choice)
                    && !selected.contains(choice.toString());
                selected.insert(choice.toString());
            }
            if (!valid) error(QStringLiteral("须填写不重复的选项编码数组；未答请传 null"));
        }
    }
    for (auto it = answers.constBegin(); it != answers.constEnd(); ++it) {
        if (!knownIds.contains(it.key()))
            result.fieldErrors.append({QStringLiteral("answers.") + it.key(), QStringLiteral("该题号不属于当前量表版本")});
    }
    const auto order = definition.value("timeOrder").toObject();
    const auto startId = order.value("start").toString();
    const auto endId = order.value("end").toString();
    const auto start = QTime::fromString(normalized.value(startId).toString(), QStringLiteral("HH:mm"));
    const auto end = QTime::fromString(normalized.value(endId).toString(), QStringLiteral("HH:mm"));
    if (start.isValid() && end.isValid() && end < start)
        result.fieldErrors.append({QStringLiteral("answers.") + endId, QStringLiteral("测试结束时间不能早于开始时间")});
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
