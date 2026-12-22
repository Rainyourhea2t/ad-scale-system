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
QJsonArray entryFields(const QString &code, const QJsonArray &base)
{
    static const auto dictionary=[] {
        QFile file(":/storage/unified/rules.json");
        if (!file.open(QIODevice::ReadOnly)) return QJsonObject{};
        return QJsonDocument::fromJson(file.readAll()).object();
    }();
    QMap<QString,QList<QJsonObject>> grouped;
    QMap<QString,QString> prompts;
    for (const auto &rule:dictionary.value(code).toArray()) {
        const auto binding=rule.toObject();
        const auto extra=binding.value("extra").toObject();
        if (binding.contains("prompt")) {
            const auto key=binding["key"].toString();
            prompts[key]=binding["prompt"].toString();
            if (code=="EHI" && key.endsWith(".L")) prompts[key.chopped(1)+"R"]=prompts[key];
        }
        if (!extra.isEmpty()) grouped[extra.value("after").toString()].append(extra);
    }
    QJsonArray fields;
    for (const auto &field:base) {
        auto item=field.toObject();
        auto prompt=prompts.value(item["id"].toString());
        if (!prompt.isEmpty() && prompt!=item["label"].toString())
            item["label"]=item["label"].toString()+" · "+prompt;
        fields.append(item);
        for (const auto &extra:grouped.value(field.toObject().value("id").toString())) fields.append(extra);
    }
    for (const auto &extra:grouped.value(QString())) fields.append(extra);
    return fields;
}

QJsonObject normalizeResidents(QJsonObject answers)
{
    auto numeric = [](QJsonValue value) {
        const auto text = value.toString();
        if (text.size()==1 && text[0].unicode()>=0x2460 && text[0].unicode()<=0x2465)
            return QJsonValue(QString::number(text[0].unicode()-0x245f));
        return value;
    };
    for (const auto &key : {"A9.1","A9.3","A9.4","A9.5"})
        if (answers.contains(key)) answers[key] = numeric(answers.value(key));
    if (answers.value("A9.2").isArray()) {
        QJsonArray sorted;
        for (auto value : answers.value("A9.2").toArray()) {
            auto code = numeric(value);
            int pos = 0;
            while (pos<sorted.size() && sorted.at(pos).toString()<code.toString()) ++pos;
            sorted.insert(pos,code);
        }
        answers["A9.2"] = sorted;
    }
    return answers;
}


Result<QJsonObject> validateAssessmentAnswers(
    const QString& scaleCode, const QString& scaleVersion,
    const QJsonObject& raw, SaveMode mode)
{
    const auto answers = scaleCode=="SCD" ? normalizeResidents(raw) : raw;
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
    const auto fields = entryFields(scaleCode,definition.value("fields").toArray());
    if (parseError.error != QJsonParseError::NoError || !document.isObject() || fields.isEmpty()
        || definition.value(QStringLiteral("scaleCode")).toString() != scaleCode
        || definition.value(QStringLiteral("scaleVersion")).toString() != scaleVersion) {
        result.message = QStringLiteral("量表字段定义格式无效");
        return result;
    }

    QJsonObject normalized;
    QSet<QString> knownIds;
    const QSet<QString> types = {"number", "time", "date", "text", "texts", "choice", "multiChoice"};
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
            if (!field["supplemental"].toBool() || answers.contains(id)) normalized.insert(id, QJsonValue::Null);
            if (applicable && mode == SaveMode::Submit && field.value("required").toBool())
                error(QStringLiteral("未填写"));
            continue;
        }
        normalized.insert(id, value);
        if (value.isObject() && value.toObject().contains("answer_state")) {
            static const QSet<QString> states={"blank","unknown","not_tested","not_checked","not_obtained",
                "not_applicable","na","skipped","refused","unable","no_informant","informant_refused"};
            if (value.toObject().size()!=1 || !states.contains(value.toObject().value("answer_state").toString())
                || field.contains("parts") || (type=="multiChoice" && !field["supplemental"].toBool()) || (scaleCode=="MOCAB" &&
                (id.startsWith("4-") || id.startsWith("6-") || id.startsWith("9-"))))
                error(QStringLiteral("缺失原因或字段不适用"));
            continue;
        }
        // A typed NA marker is distinct from the numeric zero and JSON null.
        if (field.value("allowNA").toBool() && value.isString() && value.toString() == QStringLiteral("NA"))
            continue;
        if (field["supplemental"].toBool() && (type=="text" || type=="texts")) {
            const auto wrapper=value.toObject();
            const auto raw=wrapper.value("raw");
            bool valid=wrapper.size()==2 && wrapper.value("reviewed").isBool();
            if (type=="text") valid &= raw.isString() && !raw.toString().trimmed().isEmpty();
            else {
                valid &= raw.isArray() && (!raw.toArray().isEmpty() || field["allowEmpty"].toBool());
                for (const auto &word:raw.toArray()) valid &= word.isString() && !word.toString().trimmed().isEmpty();
            }
            if (!valid) error("请检查原答和脱敏确认状态");
            continue;
        }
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
            if (scaleCode=="PSQI" && id=="4") {
                const double seconds=number*3600;
                valid &= std::abs(seconds-std::round(seconds))<1e-7;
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
        } else if (field.contains("parts") && value.isObject()) {
            auto parts=value.toObject();
            bool valid=!parts.isEmpty();
            for (auto it=parts.begin();it!=parts.end();++it) {
                const auto n=it.value().toDouble();
                valid &= field["parts"].toObject().contains(it.key()) && it.value().isDouble()
                    && std::isfinite(n) && n>=0 && (id=="C2.1" || std::trunc(n)==n);
            }
            if (!valid) error(QStringLiteral("请检查分项数值及单位，血压须为非负整数"));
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
            bool valid = value.isArray() && (!choices.isEmpty() || field["allowEmpty"].toBool());
            if (id=="A9.2" && choices.contains("6") && choices.size()>1) valid=false;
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
    if (scaleCode=="EHI" && mode==SaveMode::Submit) {
        for (int i=1;i<=10;++i) {
            const auto prefix=QString("F11.%1.").arg(i);
            auto left=normalized.value(prefix+"L"),right=normalized.value(prefix+"R");
            if (left.isDouble() && right.isDouble() && left.toDouble()+right.toDouble()!=2)
                result.fieldErrors.append({"answers."+prefix+"L",prefix+"左右手分数须为 2/0、1/1 或 0/2"});
        }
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
