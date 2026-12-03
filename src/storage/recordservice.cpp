#include "recordservice.h"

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
        hospitals.append(hospital);
    }

    result.code = ErrorCode::Ok;
    result.message = QStringLiteral("读取医院名单成功");
    result.data = hospitals;
    return result;
}

Result<Patient> RecordService::savePatient(const PatientInput& input)
{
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
    return readPatientRow(query);
}

Result<QList<Patient>> RecordService::findPatients(const PatientFilter& filter)
{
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
        patients.append(*patient.data);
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

// 以下函数暂未实现，明确返回失败，不读写数据库。
// 后续逐个替换为正式实现，不要在原函数之外重复添加定义。
Result<Assessment> RecordService::saveAssessment(const AssessmentInput&, SaveMode)
{
    Result<Assessment> result;
    result.code = ErrorCode::StorageError;
    result.message = QStringLiteral("量表保存功能尚未实现");
    return result;
}

Result<Assessment> RecordService::getAssessment(const QString&)
{
    Result<Assessment> result;
    result.code = ErrorCode::StorageError;
    result.message = QStringLiteral("量表读取功能尚未实现");
    return result;
}

Result<QList<Assessment>> RecordService::findAssessments(const AssessmentFilter&)
{
    Result<QList<Assessment>> result;
    result.code = ErrorCode::StorageError;
    result.message = QStringLiteral("量表查询功能尚未实现");
    return result;
}

Result<TransferSummary> RecordService::importData(const QString&)
{
    Result<TransferSummary> result;
    result.code = ErrorCode::StorageError;
    result.message = QStringLiteral("数据导入功能尚未实现");
    return result;
}

} // namespace AdScale
