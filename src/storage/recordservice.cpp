#include "access.h"
#include "unified/writer.h"
#include "recordservice.h"
#include "assessmentvalidation.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QUuid>
#include <QVariant>

namespace AdScale {

namespace {

// 单条读取和列表查询使用相同的字段顺序及转换规则。
Result<Patient> readPatientRow(const QSqlQuery& query)
{
    Result<Patient> result;
    Patient patient;
    patient.patientId = query.value(0).toString();
    patient.hospitalId = query.value(1).toString();
    patient.localPatientNo = query.value(2).toString();
    patient.name = query.value(3).toString();
    const QString sex = query.value(4).toString();
    if (sex == QStringLiteral("Male")) {
        patient.sex = Sex::Male;
    } else if (sex == QStringLiteral("Female")) {
        patient.sex = Sex::Female;
    } else if (sex != QStringLiteral("Unknown")) {
        result.message = QStringLiteral("数据库中的患者性别值无效");
        return result;
    }
    patient.birthDate = QDate::fromString(query.value(5).toString(), Qt::ISODate);
    patient.createdAt = QDateTime::fromString(query.value(6).toString(), Qt::ISODateWithMs).toUTC();
    patient.updatedAt = QDateTime::fromString(query.value(7).toString(), Qt::ISODateWithMs).toUTC();
    if ((!query.value(5).isNull() && !patient.birthDate.isValid())
        || !patient.createdAt.isValid() || !patient.updatedAt.isValid()) {
        result.message = QStringLiteral("数据库中的患者日期或时间格式无效");
        return result;
    }
    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("读取患者成功");
    result.data = patient;
    return result;
}

Result<Assessment> readAssessmentRow(const QSqlQuery& query)
{
    Result<Assessment> result;
    Assessment assessment;
    assessment.assessmentId = query.value(0).toString();
    assessment.patientId = query.value(1).toString();
    assessment.hospitalId = query.value(2).toString();
    assessment.scaleCode = query.value(3).toString();
    assessment.scaleVersion = query.value(4).toString();
    if (assessment.assessmentId.isEmpty() || assessment.patientId.isEmpty()
        || assessment.hospitalId.isEmpty() || assessment.scaleCode.isEmpty()
        || assessment.scaleVersion.isEmpty()) {
        result.message = QStringLiteral("数据库中的量表记录缺少编号或版本信息");
        return result;
    }
    const QString status = query.value(6).toString();
    if (status == QStringLiteral("Draft")) {
        assessment.status = AssessmentStatus::Draft;
    } else if (status == QStringLiteral("Submitted")) {
        assessment.status = AssessmentStatus::Submitted;
    } else {
        result.message = QStringLiteral("数据库中的量表记录状态无效");
        return result;
    }

    const QString date = query.value(5).toString();
    assessment.assessmentDate = QDate::fromString(date, Qt::ISODate);
    if ((!query.value(5).isNull() && (!assessment.assessmentDate.isValid()
         || assessment.assessmentDate.toString(Qt::ISODate) != date))
        || (assessment.status == AssessmentStatus::Submitted && query.value(5).isNull())) {
        result.message = QStringLiteral("数据库中的评估日期无效，正式记录必须有评估日期");
        return result;
    }
    assessment.createdAt = QDateTime::fromString(query.value(8).toString(), Qt::ISODateWithMs).toUTC();
    assessment.updatedAt = QDateTime::fromString(query.value(9).toString(), Qt::ISODateWithMs).toUTC();
    if (!assessment.createdAt.isValid() || !assessment.updatedAt.isValid()) {
        result.message = QStringLiteral("数据库中的量表创建或修改时间无效");
        return result;
    }

    // 只还原已存的答案，不计算分数、不把 null 或其他状态转换成 0。
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(query.value(7).toString().toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        result.message = QStringLiteral("数据库中的量表答案不是有效的 JSON 对象");
        return result;
    }
    assessment.answers = document.object();
    if (assessment.scaleCode=="SCD") assessment.answers=normalizeResidents(assessment.answers);
    QSqlQuery revision(QSqlDatabase::database("adscale",false));
    revision.prepare("SELECT revision FROM unified_history WHERE assessment=?");
    revision.addBindValue(assessment.assessmentId);
    if (revision.exec() && revision.next()) assessment.revision=revision.value(0).toInt();
    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("读取量表记录成功");
    result.data = assessment;
    return result;
}

} // namespace

Result<QList<Hospital>> RecordService::listHospitals()
{
    Result<QList<Hospital>> result;

    // 使用初始化时打开的数据库连接。
    QSqlDatabase db = QSqlDatabase::database("adscale", false);

    if (!db.isOpen()) {
        result.code = ErrorCode::StorageError;
        result.message = QStringLiteral("数据库未打开");
        return result;
    }

    // 查询医院编号和名称。
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(
            "SELECT hospitalId, name FROM hospitals ORDER BY hospitalId"))) {
        result.code = ErrorCode::StorageError;
        result.message = QStringLiteral("读取医院名单失败：")
                         + query.lastError().text();
        return result;
    }

    // 把数据库中的每一行转换成 Hospital 对象。
    QList<Hospital> hospitals;

    while (query.next()) {
        Hospital hospital;
        hospital.hospitalId = query.value(0).toString();
        hospital.name = query.value(1).toString();
        if(Access::allowed(hospital.hospitalId))hospitals.append(hospital);
    }

    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("读取医院名单成功");
    result.data = hospitals;
    return result;
}

Result<Patient> RecordService::savePatient(const PatientInput& input)
{
    if(!Access::edit() || !Access::allowed(input.hospitalId))return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    Result<Patient> result;
    // 先检查页面传来的资料，不合格时不写入数据库。
    const QString name = input.name.trimmed();
    const QString hospitalId = input.hospitalId.trimmed();
    const QString localPatientNo = input.localPatientNo.trimmed();
    if (name.isEmpty()) {
        result.fieldErrors.append({QStringLiteral("name"), QStringLiteral("请填写患者姓名")});
    }
    if (hospitalId.isEmpty()) {
        result.fieldErrors.append({QStringLiteral("hospitalId"), QStringLiteral("请选择登记医院")});
    }
    if (input.birthDate.isValid() && input.birthDate > QDate::currentDate()) {
        result.fieldErrors.append({QStringLiteral("birthDate"), QStringLiteral("出生日期不能晚于今天")});
    }

    QString sex;
    switch (input.sex) {
    case Sex::Unknown: sex = QStringLiteral("Unknown"); break;
    case Sex::Male: sex = QStringLiteral("Male"); break;
    case Sex::Female: sex = QStringLiteral("Female"); break;
    default:
        result.fieldErrors.append({QStringLiteral("sex"), QStringLiteral("性别选项无效")});
    }
    if (!result.fieldErrors.isEmpty()) {
        result.code = ErrorCode::ValidationError;
        result.message = QStringLiteral("患者资料不符合要求");
        return result;
    }

    QSqlDatabase db = QSqlDatabase::database("adscale", false);
    if (!db.isOpen()) {
        result.message = QStringLiteral("数据库未打开");
        return result;
    }
    if (!db.transaction()) {
        result.message = QStringLiteral("开始患者保存事务失败：") + db.lastError().text();
        return result;
    }

    // 检查与写入在同一个事务中完成，任何失败都撤销本次修改。
    const auto fail = [&](ErrorCode code, const QString& message,
                          const QString& field = QString()) {
        db.rollback();
        Result<Patient> failure;
        failure.code = code;
        failure.message = message;
        if (!field.isEmpty()) {
            failure.fieldErrors.append({field, message});
        }
        return failure;
    };

    Patient patient;
    const bool isNew = input.patientId.isEmpty();
    if (!isNew) {
        const auto existing = getPatient(input.patientId);
        if (!existing.ok()) {
            db.rollback();
            return existing;
        }
        patient = *existing.data;
        if (patient.hospitalId != hospitalId) {
            return fail(ErrorCode::ValidationError,
                        QStringLiteral("患者首次登记医院不能修改"), QStringLiteral("hospitalId"));
        }
    } else {
        patient.patientId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        patient.createdAt = QDateTime::currentDateTimeUtc();
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral("SELECT 1 FROM hospitals WHERE hospitalId = :hospitalId"));
    query.bindValue(QStringLiteral(":hospitalId"), hospitalId);
    if (!query.exec()) {
        return fail(ErrorCode::StorageError, QStringLiteral("检查登记医院失败：") + query.lastError().text());
    }
    const bool hospitalExists = query.next();
    query.finish();
    if (!hospitalExists) {
        return fail(ErrorCode::NotFound, QStringLiteral("登记医院不存在"), QStringLiteral("hospitalId"));
    }

    if (!localPatientNo.isEmpty()) {
        query.prepare(QStringLiteral(
            "SELECT 1 FROM patients WHERE hospitalId = :hospitalId "
            "AND localPatientNo = :localPatientNo AND patientId <> :patientId"));
        query.bindValue(QStringLiteral(":hospitalId"), hospitalId);
        query.bindValue(QStringLiteral(":localPatientNo"), localPatientNo);
        query.bindValue(QStringLiteral(":patientId"), patient.patientId);
        if (!query.exec()) {
            return fail(ErrorCode::StorageError, QStringLiteral("检查医院患者编号失败：") + query.lastError().text());
        }
        const bool duplicate = query.next();
        query.finish();
        if (duplicate) {
            return fail(ErrorCode::Conflict, QStringLiteral("该医院的患者编号已被使用"),
                        QStringLiteral("localPatientNo"));
        }
    }

    patient.hospitalId = hospitalId;
    patient.localPatientNo = localPatientNo;
    patient.name = name;
    patient.sex = input.sex;
    patient.birthDate = input.birthDate;
    patient.updatedAt = isNew ? patient.createdAt : QDateTime::currentDateTimeUtc();

    // 参数绑定可安全保存姓名中的引号等字符，不拼接用户输入。
    if (isNew) {
        query.prepare(QStringLiteral(
            "INSERT INTO patients (patientId, hospitalId, localPatientNo, name, sex, "
            "birthDate, createdAt, updatedAt) VALUES (:patientId, :hospitalId, "
            ":localPatientNo, :name, :sex, :birthDate, :createdAt, :updatedAt)"));
        query.bindValue(QStringLiteral(":hospitalId"), patient.hospitalId);
        query.bindValue(QStringLiteral(":createdAt"), patient.createdAt.toString(Qt::ISODateWithMs));
    } else {
        query.prepare(QStringLiteral(
            "UPDATE patients SET localPatientNo = :localPatientNo, name = :name, "
            "sex = :sex, birthDate = :birthDate, updatedAt = :updatedAt "
            "WHERE patientId = :patientId"));
    }
    query.bindValue(QStringLiteral(":patientId"), patient.patientId);
    query.bindValue(QStringLiteral(":localPatientNo"),
                    localPatientNo.isEmpty() ? QVariant() : QVariant(localPatientNo));
    query.bindValue(QStringLiteral(":name"), patient.name);
    query.bindValue(QStringLiteral(":sex"), sex);
    query.bindValue(QStringLiteral(":birthDate"), patient.birthDate.isValid()
                    ? QVariant(patient.birthDate.toString(Qt::ISODate)) : QVariant());
    query.bindValue(QStringLiteral(":updatedAt"), patient.updatedAt.toString(Qt::ISODateWithMs));
    try {Access::actor();} catch(const QString &err){return fail(ErrorCode::StorageError,err);}
    if (!query.exec()) {
        return fail(ErrorCode::StorageError, QStringLiteral("保存患者失败：") + query.lastError().text());
    }
    query.finish();
    if (!db.commit()) {
        return fail(ErrorCode::StorageError, QStringLiteral("提交患者保存失败：") + db.lastError().text());
    }
    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("保存患者成功");
    result.data = patient;
    return result;
}

Result<Patient> RecordService::getPatient(const QString& patientId)
{
    if(!Access::clinical())return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    Result<Patient> result;
    if (patientId.trimmed().isEmpty()) {
        result.code = ErrorCode::ValidationError;
        result.message = QStringLiteral("请提供患者编号");
        result.fieldErrors.append({QStringLiteral("patientId"), result.message});
        return result;
    }
    QSqlDatabase db = QSqlDatabase::database("adscale", false);
    if (!db.isOpen()) {
        result.message = QStringLiteral("数据库未打开");
        return result;
    }
    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "SELECT patientId, hospitalId, localPatientNo, name, sex, birthDate, "
        "createdAt, updatedAt FROM patients WHERE patientId = :patientId"));
    query.bindValue(QStringLiteral(":patientId"), patientId);
    if (!query.exec()) {
        result.message = QStringLiteral("读取患者失败：") + query.lastError().text();
        return result;
    }
    if (!query.next()) {
        if (query.lastError().isValid()) {
            result.message = QStringLiteral("读取患者失败：") + query.lastError().text();
            return result;
        }
        result.code = ErrorCode::NotFound;
        result.message = QStringLiteral("患者不存在");
        return result;
    }
    auto found=readPatientRow(query);
    if(found.ok() && !Access::allowed(found.data->hospitalId))return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    return found;
}

Result<QList<Patient>> RecordService::findPatients(const PatientFilter& filter)
{
    if(!Access::clinical())return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    auto scope=Access::sites();
    Result<QList<Patient>> result;
    QSqlDatabase db = QSqlDatabase::database("adscale", false);
    if (!db.isOpen()) {
        result.message = QStringLiteral("数据库未打开");
        return result;
    }

    // 空条件不参与筛选，多个条件通过 AND 同时生效。
    const QString keyword = filter.nameKeyword.trimmed();
    QStringList conditions;
    if (!filter.hospitalId.isEmpty()) {
        conditions.append(QStringLiteral("hospitalId = :hospitalId"));
    }
    if (!keyword.isEmpty()) {
        // 按文字包含匹配，百分号和下划线也当普通字符处理。
        conditions.append(QStringLiteral("instr(name, :keyword) > 0"));
    }
    if (!filter.localPatientNo.isEmpty()) {
        conditions.append(QStringLiteral("localPatientNo = :localPatientNo"));
    }
    QString sql = QStringLiteral(
        "SELECT patientId, hospitalId, localPatientNo, name, sex, birthDate, "
        "createdAt, updatedAt FROM patients");
    if (!conditions.isEmpty()) {
        sql += QStringLiteral(" WHERE ") + conditions.join(QStringLiteral(" AND "));
    }
    sql += QStringLiteral(" ORDER BY createdAt DESC, patientId ASC");

    QSqlQuery query(db);
    if (!query.prepare(sql)) {
        result.message = QStringLiteral("准备患者查询失败：") + query.lastError().text();
        return result;
    }
    if (!filter.hospitalId.isEmpty()) {
        query.bindValue(QStringLiteral(":hospitalId"), filter.hospitalId);
    }
    if (!keyword.isEmpty()) {
        query.bindValue(QStringLiteral(":keyword"), keyword);
    }
    if (!filter.localPatientNo.isEmpty()) {
        query.bindValue(QStringLiteral(":localPatientNo"), filter.localPatientNo);
    }
    if (!query.exec()) {
        result.message = QStringLiteral("查询患者失败：") + query.lastError().text();
        return result;
    }

    QList<Patient> patients;
    while (query.next()) {
        const auto patient = readPatientRow(query);
        if (!patient.ok()) {
            result.code = patient.code;
            result.message = patient.message;
            return result;
        }
        if(!Access::enforced || scope.contains(patient.data->hospitalId))patients.append(*patient.data);
    }
    if (query.lastError().isValid()) {
        result.message = QStringLiteral("读取患者查询结果失败：") + query.lastError().text();
        return result;
    }
    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("查询患者成功");
    result.data = patients; // 无匹配时返回成功和空列表。
    return result;
}

Result<Assessment> RecordService::saveAssessment(const AssessmentInput& input, SaveMode mode)
{
    if(!Access::edit() || !Access::allowed(input.hospitalId))return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    if(Access::enforced && !getPatient(input.patientId).ok())return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    Result<Assessment> result;
    const QString patientId = input.patientId.trimmed();
    const QString hospitalId = input.hospitalId.trimmed();
    const QString scaleCode = input.scaleCode.trimmed();
    const QString scaleVersion = input.scaleVersion.trimmed();
    if (patientId.isEmpty()) {
        result.fieldErrors.append({QStringLiteral("patientId"), QStringLiteral("请选择患者")});
    }
    if (hospitalId.isEmpty()) {
        result.fieldErrors.append({QStringLiteral("hospitalId"), QStringLiteral("请选择评估医院")});
    }
    if (scaleCode.isEmpty()) {
        result.fieldErrors.append({QStringLiteral("scaleCode"), QStringLiteral("请选择量表")});
    }
    if (scaleVersion.isEmpty()) {
        result.fieldErrors.append({QStringLiteral("scaleVersion"), QStringLiteral("请提供量表字段版本")});
    }
    if (!input.assessmentId.isEmpty() && input.assessmentId.trimmed().isEmpty()) {
        result.fieldErrors.append({QStringLiteral("assessmentId"), QStringLiteral("量表记录编号不能仅包含空格")});
    }
    if (mode != SaveMode::Draft && mode != SaveMode::Submit) {
        result.fieldErrors.append({QStringLiteral("mode"), QStringLiteral("保存方式无效")});
    }
    if (input.assessmentDate.isValid() && input.assessmentDate > QDate::currentDate()) {
        result.fieldErrors.append({QStringLiteral("assessmentDate"), QStringLiteral("评估日期不能晚于今天")});
    } else if (mode == SaveMode::Submit && !input.assessmentDate.isValid()) {
        result.fieldErrors.append({QStringLiteral("assessmentDate"), QStringLiteral("正式提交必须填写评估日期")});
    }

    // 校验失败时返回具体题号，并一次报告可发现的所有字段错误。
    Result<QJsonObject> answers;
    if (!scaleCode.isEmpty() && !scaleVersion.isEmpty()
        && (mode == SaveMode::Draft || mode == SaveMode::Submit)) {
        answers = validateAssessmentAnswers(scaleCode, scaleVersion, input.answers, mode);
        if (!answers.ok()) result.fieldErrors.append(answers.fieldErrors);
    }
    if (!result.fieldErrors.isEmpty()) {
        result.code = (!answers.ok() && answers.code == ErrorCode::UnsupportedVersion)
            ? ErrorCode::UnsupportedVersion : ErrorCode::ValidationError;
        result.message = !answers.ok() && answers.code == ErrorCode::UnsupportedVersion
            ? answers.message : QStringLiteral("量表资料不符合要求");
        return result;
    }
    if (!answers.ok()) {
        result.code = answers.code;
        result.message = answers.message;
        return result;
    }

    QSqlDatabase db = QSqlDatabase::database("adscale", false);
    if (!db.isOpen()) {
        result.message = QStringLiteral("数据库未打开");
        return result;
    }
    if (!db.transaction()) {
        result.message = QStringLiteral("开始量表保存事务失败：") + db.lastError().text();
        return result;
    }
    const auto fail = [&](ErrorCode code, const QString& message,
                          const QString& field = QString()) {
        db.rollback();
        Result<Assessment> failure;
        failure.code = code;
        failure.message = message;
        if (!field.isEmpty()) failure.fieldErrors.append({field, message});
        return failure;
    };

    const bool isNew = input.assessmentId.isEmpty();
    try{
        if(isNew && !Access::active(scaleCode,scaleVersion))return fail(ErrorCode::Conflict,"该量表版本已停用");
        if(Access::enforced && mode==SaveMode::Submit && !Access::admin())
            return fail(ErrorCode::Conflict,"请在评估任务中送审");
    }catch(const QString &err){return fail(ErrorCode::StorageError,err);}
    Assessment assessment;
    if (isNew) {
        assessment.assessmentId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        assessment.createdAt = QDateTime::currentDateTimeUtc();
    } else {
        const auto previous = getAssessment(input.assessmentId);
        if (!previous.ok()) {
            db.rollback();
            return previous;
        }
        QSqlQuery lock(db);
        lock.prepare("SELECT 1 FROM archived_forms WHERE assessment=?");
        lock.addBindValue(input.assessmentId);
        if(!lock.exec())return fail(ErrorCode::StorageError,lock.lastError().text());
        if(lock.next())return fail(ErrorCode::Conflict,"归档结果必须经授权更正","assessmentId");
        assessment = *previous.data;
        if (assessment.status==AssessmentStatus::Submitted && mode==SaveMode::Draft)
            return fail(ErrorCode::Conflict, QStringLiteral("正式记录不能退回草稿"), QStringLiteral("assessmentId"));

        if (assessment.patientId != patientId) {
            return fail(ErrorCode::ValidationError, QStringLiteral("已有量表记录不能更换患者"), QStringLiteral("patientId"));
        }
        if (assessment.scaleCode != scaleCode || assessment.scaleVersion != scaleVersion) {
            return fail(ErrorCode::ValidationError, QStringLiteral("已有量表记录不能更换量表或字段版本"),
                        assessment.scaleCode != scaleCode ? QStringLiteral("scaleCode") : QStringLiteral("scaleVersion"));
        }
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("SELECT 1 FROM patients WHERE patientId = :patientId"))) {
        return fail(ErrorCode::StorageError, QStringLiteral("准备患者检查失败：") + query.lastError().text());
    }
    query.bindValue(QStringLiteral(":patientId"), patientId);
    if (!query.exec()) {
        return fail(ErrorCode::StorageError, QStringLiteral("检查患者失败：") + query.lastError().text());
    }
    const bool patientExists = query.next();
    if (query.lastError().isValid()) {
        return fail(ErrorCode::StorageError, QStringLiteral("读取患者检查结果失败：") + query.lastError().text());
    }
    query.finish();
    if (!patientExists) return fail(ErrorCode::NotFound, QStringLiteral("患者不存在，请先建立患者档案"), QStringLiteral("patientId"));

    if (!query.prepare(QStringLiteral("SELECT 1 FROM hospitals WHERE hospitalId = :hospitalId"))) {
        return fail(ErrorCode::StorageError, QStringLiteral("准备医院检查失败：") + query.lastError().text());
    }
    query.bindValue(QStringLiteral(":hospitalId"), hospitalId);
    if (!query.exec()) {
        return fail(ErrorCode::StorageError, QStringLiteral("检查评估医院失败：") + query.lastError().text());
    }
    const bool hospitalExists = query.next();
    if (query.lastError().isValid()) {
        return fail(ErrorCode::StorageError, QStringLiteral("读取医院检查结果失败：") + query.lastError().text());
    }
    query.finish();
    if (!hospitalExists) return fail(ErrorCode::NotFound, QStringLiteral("评估医院不存在"), QStringLiteral("hospitalId"));

    assessment.patientId = patientId;
    assessment.hospitalId = hospitalId;
    assessment.scaleCode = scaleCode;
    assessment.scaleVersion = scaleVersion;
    assessment.assessmentDate = input.assessmentDate;
    assessment.status = mode == SaveMode::Draft ? AssessmentStatus::Draft : AssessmentStatus::Submitted;
    assessment.answers = *answers.data;
    assessment.updatedAt = isNew ? assessment.createdAt : QDateTime::currentDateTimeUtc();

    const QString sql = isNew ? QStringLiteral(
        "INSERT INTO assessments (assessmentId, patientId, hospitalId, scaleCode, scaleVersion, "
        "assessmentDate, status, answers, createdAt, updatedAt) VALUES "
        "(:assessmentId, :patientId, :hospitalId, :scaleCode, :scaleVersion, "
        ":assessmentDate, :status, :answers, :createdAt, :updatedAt)") : QStringLiteral(
        "UPDATE assessments SET hospitalId = :hospitalId, assessmentDate = :assessmentDate, "
        "status = :status, answers = :answers, updatedAt = :updatedAt WHERE assessmentId = :assessmentId");
    if (!query.prepare(sql)) {
        return fail(ErrorCode::StorageError, QStringLiteral("准备量表保存失败：") + query.lastError().text());
    }
    if (isNew) {
        query.bindValue(QStringLiteral(":patientId"), patientId);
        query.bindValue(QStringLiteral(":scaleCode"), scaleCode);
        query.bindValue(QStringLiteral(":scaleVersion"), scaleVersion);
        query.bindValue(QStringLiteral(":createdAt"), assessment.createdAt.toString(Qt::ISODateWithMs));
    }
    query.bindValue(QStringLiteral(":assessmentId"), assessment.assessmentId);
    query.bindValue(QStringLiteral(":hospitalId"), hospitalId);
    query.bindValue(QStringLiteral(":assessmentDate"), input.assessmentDate.isValid()
                    ? QVariant(input.assessmentDate.toString(Qt::ISODate)) : QVariant());
    query.bindValue(QStringLiteral(":status"), mode == SaveMode::Draft ? QStringLiteral("Draft") : QStringLiteral("Submitted"));
    query.bindValue(QStringLiteral(":answers"), QString::fromUtf8(QJsonDocument(assessment.answers).toJson(QJsonDocument::Compact)));
    query.bindValue(QStringLiteral(":updatedAt"), assessment.updatedAt.toString(Qt::ISODateWithMs));
    if (!query.exec()) {
        return fail(ErrorCode::StorageError, QStringLiteral("保存量表记录失败：") + query.lastError().text());
    }
    query.finish();
    if (mode == SaveMode::Submit) {
        const auto error = Unified::changeState(db, assessment.assessmentId, input.expectedRevision, true);
        if (!error.isEmpty()) return fail(ErrorCode::StorageError, error);
    }
    try {Access::audit(assessment.assessmentId,"历史评估保存",{},scaleCode);} catch(const QString &err){return fail(ErrorCode::StorageError,err);}
    if (!db.commit()) {
        return fail(ErrorCode::StorageError, QStringLiteral("提交量表保存事务失败：") + db.lastError().text());
    }
    result.code = ErrorCode::Ok;
    if (mode==SaveMode::Submit) {
        auto saved=getAssessment(assessment.assessmentId);
        if (saved.ok()) saved.message=QStringLiteral("量表已正式提交");
        return saved;
    }
    result.message = mode == SaveMode::Draft ? QStringLiteral("量表草稿已保存") : QStringLiteral("量表已正式提交");
    result.data = assessment;
    return result;
}

Result<Assessment> RecordService::getAssessment(const QString& assessmentId)
{
    if(!Access::clinical())return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    Result<Assessment> result;
    if (assessmentId.trimmed().isEmpty()) {
        result.code = ErrorCode::ValidationError;
        result.message = QStringLiteral("请提供量表记录编号");
        result.fieldErrors.append({QStringLiteral("assessmentId"), result.message});
        return result;
    }
    QSqlDatabase db = QSqlDatabase::database("adscale", false);
    if (!db.isOpen()) {
        result.message = QStringLiteral("数据库未打开");
        return result;
    }
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(
            "SELECT assessmentId, patientId, hospitalId, scaleCode, scaleVersion, "
            "assessmentDate, status, answers, createdAt, updatedAt "
            "FROM assessments WHERE assessmentId = :assessmentId"))) {
        result.message = QStringLiteral("准备量表读取失败：") + query.lastError().text();
        return result;
    }
    query.bindValue(QStringLiteral(":assessmentId"), assessmentId);
    if (!query.exec()) {
        result.message = QStringLiteral("读取量表记录失败：") + query.lastError().text();
        return result;
    }
    if (!query.next()) {
        if (query.lastError().isValid()) {
            result.message = QStringLiteral("读取量表记录失败：") + query.lastError().text();
            return result;
        }
        result.code = ErrorCode::NotFound;
        result.message = QStringLiteral("量表记录不存在");
        return result;
    }
    auto found=readAssessmentRow(query);
    if(found.ok() && !Access::allowed(found.data->hospitalId))return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    return found;
}

Result<QList<Assessment>> RecordService::findAssessments(const AssessmentFilter& filter)
{
    if(!Access::clinical())return {ErrorCode::Conflict,"账号或机构权限不足",{}, {}};
    auto scope=Access::sites();
    Result<QList<Assessment>> result;
    if (filter.dateFrom.isValid() && filter.dateTo.isValid() && filter.dateFrom > filter.dateTo) {
        result.fieldErrors.append({QStringLiteral("dateFrom"), QStringLiteral("起始日期不能晚于结束日期")});
    }
    if (filter.status.has_value() && *filter.status != AssessmentStatus::Draft
        && *filter.status != AssessmentStatus::Submitted) {
        result.fieldErrors.append({QStringLiteral("status"), QStringLiteral("量表记录状态无效")});
    }
    if (!result.fieldErrors.isEmpty()) {
        result.code = ErrorCode::ValidationError;
        result.message = QStringLiteral("量表查询条件不符合要求");
        return result;
    }
    QSqlDatabase db = QSqlDatabase::database("adscale", false);
    if (!db.isOpen()) {
        result.message = QStringLiteral("数据库未打开");
        return result;
    }

    QStringList conditions;
    if (!filter.patientId.isEmpty()) conditions.append(QStringLiteral("patientId = :patientId"));
    if (!filter.hospitalId.isEmpty()) conditions.append(QStringLiteral("hospitalId = :hospitalId"));
    if (!filter.scaleCode.isEmpty()) conditions.append(QStringLiteral("scaleCode = :scaleCode"));
    if (filter.dateFrom.isValid()) conditions.append(QStringLiteral("assessmentDate >= :dateFrom"));
    if (filter.dateTo.isValid()) conditions.append(QStringLiteral("assessmentDate <= :dateTo"));
    if (filter.status.has_value()) conditions.append(QStringLiteral("status = :status"));

    QString sql = QStringLiteral(
        "SELECT assessmentId, patientId, hospitalId, scaleCode, scaleVersion, "
        "assessmentDate, status, answers, createdAt, updatedAt FROM assessments");
    if (!conditions.isEmpty()) {
        sql += QStringLiteral(" WHERE ") + conditions.join(QStringLiteral(" AND "));
    }
    // 无日期草稿排最后，日期和创建时间相同则按唯一编号确定顺序。
    sql += QStringLiteral(" ORDER BY assessmentDate IS NULL ASC, assessmentDate DESC, "
                          "createdAt DESC, assessmentId ASC");
    QSqlQuery query(db);
    if (!query.prepare(sql)) {
        result.message = QStringLiteral("准备量表查询失败：") + query.lastError().text();
        return result;
    }
    if (!filter.patientId.isEmpty()) query.bindValue(QStringLiteral(":patientId"), filter.patientId);
    if (!filter.hospitalId.isEmpty()) query.bindValue(QStringLiteral(":hospitalId"), filter.hospitalId);
    if (!filter.scaleCode.isEmpty()) query.bindValue(QStringLiteral(":scaleCode"), filter.scaleCode);
    if (filter.dateFrom.isValid()) query.bindValue(QStringLiteral(":dateFrom"), filter.dateFrom.toString(Qt::ISODate));
    if (filter.dateTo.isValid()) query.bindValue(QStringLiteral(":dateTo"), filter.dateTo.toString(Qt::ISODate));
    if (filter.status.has_value()) {
        query.bindValue(QStringLiteral(":status"), *filter.status == AssessmentStatus::Draft
                        ? QStringLiteral("Draft") : QStringLiteral("Submitted"));
    }
    if (!query.exec()) {
        result.message = QStringLiteral("查询量表记录失败：") + query.lastError().text();
        return result;
    }

    QList<Assessment> assessments;
    while (query.next()) {
        const auto assessment = readAssessmentRow(query);
        if (!assessment.ok()) {
            result.code = assessment.code;
            result.message = assessment.message;
            return result;
        }
        if(!Access::enforced || scope.contains(assessment.data->hospitalId))assessments.append(*assessment.data);
    }
    if (query.lastError().isValid()) {
        result.message = QStringLiteral("读取量表查询结果失败：") + query.lastError().text();
        return result;
    }
    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("查询量表记录成功");
    result.data = assessments;
    return result;
}

} // namespace AdScale
