#include "access.h"
#include "unified/writer.h"
#include "recordservice.h"
#include "assessmentvalidation.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringDecoder>
#include <QUuid>

namespace AdScale {
namespace {
struct ImportFailure {
    ErrorCode code;
    QString message;
    QList<FieldError> fields;
};

[[noreturn]] void fail(ErrorCode code, const QString& path, const QString& message)
{
    ImportFailure error;
    error.code = code;
    error.message = path.isEmpty() ? message : path + QStringLiteral("：") + message;
    if (!path.isEmpty()) error.fields.append({path, message});
    throw error;
}

void check(bool valid, const QString& path, const QString& message)
{
    if (!valid) fail(ErrorCode::ValidationError, path, message);
}

void exactFields(const QJsonObject& object, const QStringList& keys, const QString& path)
{
    for (const auto& key : keys)
        check(object.contains(key), path + "." + key, QStringLiteral("缺少字段"));
    for (auto it = object.begin(); it != object.end(); ++it)
        check(keys.contains(it.key()), path + "." + it.key(), QStringLiteral("不支持的字段，请勿省略或丢弃原始数据"));
}

QString text(const QJsonObject& object, const QString& key, const QString& path, bool allowEmpty = false)
{
    const auto value = object.value(key);
    check(value.isString() && (allowEmpty || !value.toString().trimmed().isEmpty()),
        path + "." + key, allowEmpty ? QStringLiteral("必须是字符串") : QStringLiteral("必须是非空字符串"));
    return value.toString();
}

QString identifier(const QJsonObject& object, const QString& key, const QString& path, bool uuid)
{
    const auto value = text(object, key, path);
    check(value == value.trimmed(), path + "." + key, QStringLiteral("编号首尾不能有空格"));
    if (uuid) {
        const QUuid parsed(value);
        check(!parsed.isNull() && parsed.toString(QUuid::WithoutBraces).compare(value, Qt::CaseInsensitive) == 0,
            path + "." + key, QStringLiteral("必须是无大括号的 UUID"));
    }
    return value;
}

void date(const QJsonObject& object, const QString& key, const QString& path, bool required = false)
{
    const auto value = object.value(key);
    if (value.isNull() && !required) return;
    const auto parsed = QDate::fromString(value.toString(), Qt::ISODate);
    check(value.isString() && parsed.isValid() && parsed.toString(Qt::ISODate) == value.toString()
        && parsed <= QDate::currentDate(), path + "." + key,
        QStringLiteral("须为不晚于今天的 YYYY-MM-DD 日期；未知日期使用 null"));
}

void timestamps(const QJsonObject& object, const QString& path)
{
    QDateTime times[2];
    const QStringList keys{QStringLiteral("createdAt"), QStringLiteral("updatedAt")};
    for (int i = 0; i < 2; ++i) {
        const auto value = text(object, keys[i], path);
        times[i] = QDateTime::fromString(value, Qt::ISODateWithMs).toUTC();
        check(times[i].isValid() && times[i].toString(Qt::ISODateWithMs) == value,
            path + "." + keys[i], QStringLiteral("须为含毫秒的 UTC 时间，例如 2026-01-01T00:00:00.000Z"));
    }
    check(times[1] >= times[0], path + ".updatedAt", QStringLiteral("修改时间不能早于创建时间"));
}

using Objects = QMap<QString, QJsonObject>;
struct Package {
    Objects hospitals, patients, assessments;
    int duplicates = 0;
};

template<typename Validate>
Objects objects(const QJsonArray& array, const QString& name, const QString& idKey,
    Validate validate, int& duplicates)
{
    Objects result;
    for (qsizetype index = 0; index < array.size(); ++index) {
        const auto path = name + QStringLiteral("[%1]").arg(index);
        check(array[index].isObject(), path, QStringLiteral("必须是对象"));
        const auto object = array[index].toObject();
        validate(object, path);
        const auto id = object.value(idKey).toString();
        if (result.contains(id)) {
            if (result.value(id) != object)
                fail(ErrorCode::Conflict, path + "." + idKey, QStringLiteral("包内同编号内容不同：") + id);
            ++duplicates;
        } else {
            result.insert(id, object);
        }
    }
    return result;
}

Package readPackage(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        fail(ErrorCode::FileError, {}, QStringLiteral("无法读取导入文件：") + file.errorString());
    constexpr qint64 maxBytes = 50 * 1024 * 1024;
    if (file.size() > maxBytes) fail(ErrorCode::FileError, {}, QStringLiteral("导入文件不能超过 50 MiB"));
    const auto bytes = file.read(maxBytes + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > maxBytes)
        fail(ErrorCode::FileError, {}, QStringLiteral("读取文件失败或文件超过 50 MiB"));
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString decoded = decoder(bytes);
    Q_UNUSED(decoded);
    if (decoder.hasError()) fail(ErrorCode::FileError, {}, QStringLiteral("导入文件必须采用有效的 UTF-8 编码"));
    QJsonParseError parse;
    const auto document = QJsonDocument::fromJson(bytes, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject())
        fail(ErrorCode::FileError, {}, QStringLiteral("导入文件不是有效的 JSON 对象：") + parse.errorString());
    const auto root = document.object();
    check(root.value("schemaVersion").isDouble(), QStringLiteral("schemaVersion"), QStringLiteral("必须是数字版本"));
    if (root.value("schemaVersion").toDouble() != 1)
        fail(ErrorCode::UnsupportedVersion, QStringLiteral("schemaVersion"), QStringLiteral("仅支持数据包版本 1"));
    exactFields(root, {"schemaVersion", "hospitals", "patients", "assessments"}, QStringLiteral("数据包"));
    for (const auto& key : {"hospitals", "patients", "assessments"})
        check(root.value(key).isArray(), QString::fromLatin1(key), QStringLiteral("必须是数组"));

    Package package;
    package.hospitals = objects(root.value("hospitals").toArray(), "hospitals", "hospitalId",
        [](const QJsonObject& hospital, const QString& path) {
            exactFields(hospital, {"hospitalId", "name"}, path);
            identifier(hospital, "hospitalId", path, false);
            text(hospital, "name", path);
        }, package.duplicates);
    package.patients = objects(root.value("patients").toArray(), "patients", "patientId",
        [](const QJsonObject& patient, const QString& path) {
            exactFields(patient, {"patientId", "hospitalId", "localPatientNo", "name", "sex", "birthDate", "createdAt", "updatedAt"}, path);
            identifier(patient, "patientId", path, true);
            identifier(patient, "hospitalId", path, false);
            const auto name = text(patient, "name", path);
            const auto number = text(patient, "localPatientNo", path, true);
            check(name == name.trimmed(), path + ".name", QStringLiteral("姓名首尾不能有空格"));
            check(number == number.trimmed(), path + ".localPatientNo", QStringLiteral("院内患者编号首尾不能有空格"));
            const auto sex = text(patient, "sex", path);
            check(sex == "Unknown" || sex == "Male" || sex == "Female", path + ".sex", QStringLiteral("性别枚举无效"));
            date(patient, "birthDate", path);
            timestamps(patient, path);
        }, package.duplicates);
    package.assessments = objects(root.value("assessments").toArray(), "assessments", "assessmentId",
        [](const QJsonObject& assessment, const QString& path) {
            exactFields(assessment, {"assessmentId", "patientId", "hospitalId", "scaleCode", "scaleVersion",
                "assessmentDate", "status", "answers", "createdAt", "updatedAt"}, path);
            identifier(assessment, "assessmentId", path, true);
            identifier(assessment, "patientId", path, true);
            identifier(assessment, "hospitalId", path, false);
            const auto code = text(assessment, "scaleCode", path);
            const auto version = text(assessment, "scaleVersion", path);
            const auto status = text(assessment, "status", path);
            check(status == "Draft" || status == "Submitted", path + ".status", QStringLiteral("记录状态无效"));
            date(assessment, "assessmentDate", path, status == "Submitted");
            timestamps(assessment, path);
            check(assessment.value("answers").isObject(), path + ".answers", QStringLiteral("答案必须是对象"));
            const auto answers = assessment.value("answers").toObject();
            const auto checked = validateAssessmentAnswers(code, version, answers,
                status == "Draft" ? SaveMode::Draft : SaveMode::Submit);
            if (!checked.ok()) {
                auto fields = checked.fieldErrors;
                for (auto& field : fields) field.field = path + "." + field.field;
                throw ImportFailure{checked.code, path + QStringLiteral("：") + checked.message, fields};
            }
            check(checked.data && *checked.data == (code=="SCD" ? normalizeResidents(answers) : answers), path + ".answers",
                QStringLiteral("完整数据包须保留全部题号，未答题使用 null"));
        }, package.duplicates);

    for (auto it=package.assessments.begin();it!=package.assessments.end();++it) {
        if (it->value("scaleCode")=="SCD")
            it.value()["answers"]=normalizeResidents(it->value("answers").toObject());
    }
    QMap<QPair<QString, QString>, QString> localNumbers;
    for (auto it = package.patients.cbegin(); it != package.patients.cend(); ++it) {
        const auto hospital = it->value("hospitalId").toString();
        check(package.hospitals.contains(hospital), "patients." + it.key() + ".hospitalId",
            QStringLiteral("完整数据包缺少引用的医院：") + hospital);
        const auto number = it->value("localPatientNo").toString();
        if (number.isEmpty()) continue;
        const auto key = qMakePair(hospital, number);
        if (localNumbers.contains(key))
            fail(ErrorCode::Conflict, "patients." + it.key() + ".localPatientNo",
                QStringLiteral("同医院院内编号重复，涉及患者：") + localNumbers.value(key) + ", " + it.key());
        localNumbers.insert(key, it.key());
    }
    for (auto it = package.assessments.cbegin(); it != package.assessments.cend(); ++it) {
        check(package.patients.contains(it->value("patientId").toString()), "assessments." + it.key() + ".patientId",
            QStringLiteral("完整数据包缺少引用的患者"));
        check(package.hospitals.contains(it->value("hospitalId").toString()), "assessments." + it.key() + ".hospitalId",
            QStringLiteral("完整数据包缺少评估医院"));
    }
    return package;
}

QJsonValue dateValue(const QDate& value)
{
    return value.isValid() ? QJsonValue(value.toString(Qt::ISODate)) : QJsonValue();
}

QJsonObject storedPatient(const Patient& patient)
{
    const auto sex = patient.sex == Sex::Male ? "Male" : patient.sex == Sex::Female ? "Female" : "Unknown";
    return {{"patientId", patient.patientId}, {"hospitalId", patient.hospitalId},
        {"localPatientNo", patient.localPatientNo}, {"name", patient.name}, {"sex", QString::fromLatin1(sex)},
        {"birthDate", dateValue(patient.birthDate)}, {"createdAt", patient.createdAt.toString(Qt::ISODateWithMs)},
        {"updatedAt", patient.updatedAt.toString(Qt::ISODateWithMs)}};
}

QJsonObject storedAssessment(const Assessment& record)
{
    return {{"assessmentId", record.assessmentId}, {"patientId", record.patientId}, {"hospitalId", record.hospitalId},
        {"scaleCode", record.scaleCode}, {"scaleVersion", record.scaleVersion}, {"assessmentDate", dateValue(record.assessmentDate)},
        {"status", record.status == AssessmentStatus::Draft ? QStringLiteral("Draft") : QStringLiteral("Submitted")},
        {"answers", record.answers}, {"createdAt", record.createdAt.toString(Qt::ISODateWithMs)},
        {"updatedAt", record.updatedAt.toString(Qt::ISODateWithMs)}};
}

// Read checks and writes share one SQLite transaction. No update/replace of existing data.
struct Transaction {
    QSqlDatabase db;
    bool active = true;
    ~Transaction() { if (active) db.rollback(); }
};

void insertObjects(QSqlDatabase& db, const QString& table, const QStringList& fields, const Objects& objects)
{
    if (objects.isEmpty()) return;
    QStringList placeholders;
    for (const auto& field : fields) placeholders.append(":" + field);
    QSqlQuery query(db);
    if (!query.prepare("INSERT INTO " + table + " (" + fields.join(',') + ") VALUES (" + placeholders.join(',') + ")"))
        fail(ErrorCode::StorageError, table, query.lastError().text());
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        for (const auto& field : fields) {
            const auto value = it->value(field);
            QVariant binding;
            if (field == "answers") binding = QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
            else if (!value.isNull() && !(field == "localPatientNo" && value.toString().isEmpty())) binding = value.toString();
            query.bindValue(":" + field, binding);
        }
        if (!query.exec()) fail(ErrorCode::StorageError, table + "." + it.key(), query.lastError().text());
        query.finish();
    }
}
} // namespace

Result<TransferSummary> RecordService::importData(const QString& filePath)
{
    return reviewImport(filePath,{});
}
Result<TransferSummary> RecordService::reviewImport(const QString& filePath,ConfirmImport confirm)
{
    if(!Access::admin())return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    try {
        auto package = readPackage(filePath); // Whole-file validation before touching local data.
        auto db = QSqlDatabase::database(QStringLiteral("adscale"), false);
        if (!db.isOpen()) fail(ErrorCode::StorageError, {}, QStringLiteral("数据库未打开"));
        if (!db.transaction()) fail(ErrorCode::StorageError, {}, QStringLiteral("无法开始导入事务：") + db.lastError().text());
        Transaction transaction{db};
        Objects newHospitals, newPatients, newAssessments;
        TransferSummary summary;
        summary.skippedObjectCount = package.duplicates;
        QList<FieldError> conflicts;
        const auto compare = [&](const QString& path, const QJsonObject& incoming, const QJsonObject& local) {
            if (incoming == local) ++summary.skippedObjectCount;
            else if(path.startsWith("hospitals.")){
                auto clean=[](QString s){return s.simplified();};
                conflicts.append({path,"医院编号相同，名称不同\n本地名称　"+clean(local["name"].toString())+
                    "\n导入名称　"+clean(incoming["name"].toString())});
            }
            else conflicts.append({path, QStringLiteral("同编号内容不同，需人工确认；本次不覆盖")});
        };
        for (auto it = package.hospitals.cbegin(); it != package.hospitals.cend(); ++it) {
            QSqlQuery query(db);
            if (!query.prepare("SELECT name FROM hospitals WHERE hospitalId = :id"))
                fail(ErrorCode::StorageError, {}, query.lastError().text());
            query.bindValue(":id", it.key());
            if (!query.exec()) fail(ErrorCode::StorageError, {}, query.lastError().text());
            if (query.next()) compare("hospitals." + it.key(), it.value(), {{"hospitalId", it.key()}, {"name", query.value(0).toString()}});
            else {
                if (query.lastError().isValid()) fail(ErrorCode::StorageError, {}, query.lastError().text());
                newHospitals.insert(it.key(), it.value());
            }
        }
        for (auto it = package.patients.cbegin(); it != package.patients.cend(); ++it) {
            const auto existing = getPatient(it.key());
            if (existing.ok()) compare("patients." + it.key(), it.value(), storedPatient(*existing.data));
            else if (existing.code == ErrorCode::NotFound) newPatients.insert(it.key(), it.value());
            else throw ImportFailure{existing.code, existing.message, existing.fieldErrors};
            const auto number = it->value("localPatientNo").toString();
            if (number.isEmpty()) continue;
            QSqlQuery query(db);
            if (!query.prepare("SELECT patientId FROM patients WHERE hospitalId = :hospital AND localPatientNo = :number AND patientId <> :id"))
                fail(ErrorCode::StorageError, {}, query.lastError().text());
            query.bindValue(":hospital", it->value("hospitalId").toString());
            query.bindValue(":number", number);
            query.bindValue(":id", it.key());
            if (!query.exec()) fail(ErrorCode::StorageError, {}, query.lastError().text());
            if (query.next()) conflicts.append({"patients." + it.key() + ".localPatientNo",
                QStringLiteral("院内编号已由另一患者使用：") + query.value(0).toString()});
            else if (query.lastError().isValid()) fail(ErrorCode::StorageError, {}, query.lastError().text());
        }
        for (auto it = package.assessments.cbegin(); it != package.assessments.cend(); ++it) {
            const auto existing = getAssessment(it.key());
            if (existing.ok()) compare("assessments." + it.key(), it.value(), storedAssessment(*existing.data));
            else if (existing.code == ErrorCode::NotFound) newAssessments.insert(it.key(), it.value());
            else throw ImportFailure{existing.code, existing.message, existing.fieldErrors};
        }
        summary.hospitalCount = newHospitals.size();
        summary.patientCount = newPatients.size();
        summary.assessmentCount = newAssessments.size();
        // Review exactly the validated in-memory package, before any write or audit.
        if(confirm && !confirm(summary,conflicts) && conflicts.isEmpty())
            return {ErrorCode::Conflict,"已取消导入，未写入数据。",{},{}};
        if (!conflicts.isEmpty()) {
            QStringList ids;
            for (const auto& conflict : conflicts) ids.append(conflict.field + QStringLiteral("：") + conflict.message);
            throw ImportFailure{ErrorCode::Conflict, QStringLiteral("导入存在冲突，整包未写入：\n") + ids.join('\n'), conflicts};
        }
        try{Access::actor();Access::audit(QFileInfo(filePath).fileName(),"导入",{},QString::number(newAssessments.size()));}
        catch(const QString &err){fail(ErrorCode::StorageError,{},err);}
        insertObjects(db, "hospitals", {"hospitalId", "name"}, newHospitals);
        insertObjects(db, "patients", {"patientId", "hospitalId", "localPatientNo", "name", "sex", "birthDate", "createdAt", "updatedAt"}, newPatients);
        insertObjects(db, "assessments", {"assessmentId", "patientId", "hospitalId", "scaleCode", "scaleVersion", "assessmentDate", "status", "answers", "createdAt", "updatedAt"}, newAssessments);
        for (auto it = newAssessments.cbegin(); it != newAssessments.cend(); ++it) {
            if (it->value("status") != "Submitted") continue;
            const auto error = Unified::sync(db, it.key());
            if (!error.isEmpty()) fail(ErrorCode::StorageError, {}, error);
        }
        if (!db.commit()) fail(ErrorCode::StorageError, {}, QStringLiteral("导入事务提交失败：") + db.lastError().text());
        transaction.active = false;
        return {ErrorCode::Ok, QStringLiteral("导入完成"), {}, summary};
    } catch (const ImportFailure& error) {
        return {error.code, error.message, error.fields, {}};
    }
}
} // namespace AdScale
