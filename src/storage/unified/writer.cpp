#include "storage/access.h"
#include "writer.h"
#include <QFile>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSqlQuery>
#include <QSqlError>
#include <QUuid>
#include <cmath>
#include <QRegularExpression>

namespace Unified {
namespace {
QSqlQuery run(QSqlDatabase db, const QString &sql, const QVariantList &args = {})
{
    QSqlQuery query(db);
    if (!query.prepare(sql)) throw query.lastError().text();
    for (const auto &arg : args) query.addBindValue(arg);
    if (!query.exec()) throw query.lastError().text();
    return query;
}

QByteArray resource(const QString &name)
{
    QFile file(":/storage/unified/" + name);
    if (!file.open(QIODevice::ReadOnly)) throw file.errorString();
    return file.readAll();
}

QString uuid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString encode(const QJsonValue &value)
{
    const auto json = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size()-2));
}

struct Form {
    bool core = false;
    QJsonObject rows;
};

QMap<QString,Form> convert(const QString &code, const QJsonObject &answers)
{
    static const auto rules = QJsonDocument::fromJson(resource("rules.json")).object();
    if (!rules.contains(code)) throw QStringLiteral("缺少量表映射 ") + code;
    QMap<QString,Form> forms;
    QSet<QString> grouped;
    for (const auto &entry : rules[code].toArray()) {
        const auto r = entry.toObject();
        const auto key = r["key"].toString();
        const auto field = r["field_code"].toString();
        const auto type = r["value_type"].toString();
        const auto scale = r["scale"].toString();
        auto value = answers.value(key);
        if (value.isUndefined() || value.isNull()) continue;
        if (code=="EHI" && key.endsWith(".L")) {
            auto right=answers.value(key.chopped(1)+"R");
            if (!value.isDouble() || !right.isDouble() || value.toDouble()+right.toDouble()!=2)
                continue; // Historical incomplete pairs have no equivalent public choice.
            value=QString::number(value.toInt())+"/"+QString::number(right.toInt());
        }
        const auto part = r["part"].toString();
        if (!part.isEmpty()) {
            if (value.isObject()) value=value.toObject().value(part);
            else if (key!="C2.1") {
                static const QRegularExpression bp(R"(^ *([0-9]{1,3}) */ *([0-9]{1,3}) *$)");
                auto match=bp.match(value.toString());
                if (!match.hasMatch()) continue;
                value=match.captured(part=="systolic"?1:2).toInt();
            } else continue;
            if (!value.isDouble()) continue;
        }
        auto options = r["options"].toArray();
        QString state = "answered", missing;
        if (value.isObject() && value.toObject().contains("answer_state")) {
            state=value.toObject().value("answer_state").toString();
        } else if (type=="text" || type=="texts") {
            if (!value.toObject().value("reviewed").toBool()) continue;
            value=value.toObject().value("raw");
        } else if (!r["member"].toString().isEmpty()) {
            if (grouped.contains(field)) continue;
            grouped.insert(field);
            QSet<QString> correct;
            int count = 0;
            for (const auto &item : rules[code].toArray()) {
                const auto child = item.toObject();
                if (child["field_code"] != field) continue;
                const auto score = answers.value(child["key"].toString());
                if (score != 0 && score != 1) continue;
                count++;
                if (score == 1) correct.insert(child["member"].toString());
            }
            if (count != options.size()) continue;
            QJsonArray selected;
            for (const auto &o : options)
                if (correct.contains(o.toArray().at(0).toString())) selected.append(o.toArray().at(0));
            value = selected;
        } else if (type=="choice" || type=="choices") {
            auto selected = type=="choice" ? QJsonArray{value} : value.toArray();
            if (selected.isEmpty() && !r["extra"].toObject()["allowEmpty"].toBool()) throw key + " empty";
            QJsonArray ordered;
            for (const auto &o : options) {
                auto opt = o.toArray();
                auto token = opt.at(0).toString();
                bool found = selected.contains(token);
                if (code=="SCD" && key.startsWith("A9.") && token.toInt()>0)
                    found |= selected.contains(QString(QChar(0x245f+token.toInt())));
                if (type=="choice" && value.isDouble()) found |= encode(value)==token;
                if (!found) continue;
                ordered.append(token);
                if (opt.at(2).isString()) {
                    state = opt.at(2).toString();
                    missing = token;
                }
            }
            if (ordered.size()!=selected.size() || (field=="a9_2" && ordered.contains("6") && ordered.size()>1))
                throw key + " invalid option";
            value = type=="choice" ? ordered.at(0) : QJsonValue(ordered);
        } else if (type=="time") {
            value = value.toString()+":00";
        } else if (type=="number" || type=="duration") {
            if (!value.isDouble()) throw key + " invalid number";
            if (scale=="psqi" && field=="q4") {
                const auto seconds=value.toDouble()*3600;
                if (std::abs(seconds-std::round(seconds))>=1e-7) continue;
                value=std::round(seconds);
            }
            const double n = value.toDouble();
            if ((r["minimum"]!="" && n<r["minimum"].toString().toDouble()) ||
                (r["maximum"]!="" && n>r["maximum"].toString().toDouble()))
                continue; // Never coerce a local score to a different public range.
            if (type=="duration" && std::trunc(n)!=n) continue; // Keep fractional seconds locally.
            if (r["decimals"]!="") {
                const double scaled = n*std::pow(10.,r["decimals"].toString().toInt());
                if (std::abs(scaled-std::round(scaled))>1e-7) continue; // Preserve higher precision only in the business record.
            }
        } else if (type!="date") throw key+" unsupported";
        auto &form = forms[scale];
        form.core |= r["core"]=="1";
        form.rows[field] = QJsonArray{r["purpose"],type,state=="answered"?encode(value):QString(),state,missing};
    }
    return forms;
}

void publish(QSqlDatabase db, const QString &id, bool active, int expected)
{
    auto local = run(db,"SELECT hospitalId,patientId,scaleCode,assessmentDate,answers,status FROM assessments WHERE assessmentId=?", {id});
    if (!local.next() || local.value(5)!="Submitted") throw QStringLiteral("需要已提交的记录");
    const auto hospital = local.value(0).toString();
    const auto patient = local.value(1).toString();
    auto forms = convert(local.value(2).toString(),QJsonDocument::fromJson(local.value(4).toByteArray()).object());
    auto old = run(db,"SELECT revision,active,snapshot,hospital FROM unified_history WHERE assessment=?", {id});
    const bool exists = old.next();
    const int previous = exists ? old.value(0).toInt() : 0;
    if (expected>=0 && expected!=previous) throw QStringLiteral("修订号冲突");
    if (exists && (old.value(3)!=hospital || (!old.value(1).toBool() && expected<0)))
        throw QStringLiteral("医院变更或已作废");
    const bool wasActive = exists && old.value(1).toBool();
    QJsonObject snapshot;
    for (auto it=forms.begin(); it!=forms.end(); ++it)
        if (it->core) snapshot[it.key()] = it->rows;
    const auto signature = encode(QJsonArray{local.value(3).toString(),snapshot});
    if (exists && active==wasActive && signature==old.value(2).toString()) return;
    if (exists && expected<0) throw QStringLiteral("更正需要预期修订号");
    run(db,"INSERT OR IGNORE INTO unified_patient VALUES(?,?,?)",{hospital,patient,uuid()});
    auto person = run(db,"SELECT token FROM unified_patient WHERE hospital=? AND patient=?",{hospital,patient});
    if (!person.next()) throw QStringLiteral("患者标识缺失");
    auto links = run(db,"SELECT scale,response,revision,live FROM assessment_response_map WHERE assessment=?",{id});
    QMap<QString,QVariantList> prior;
    while (links.next()) {
        auto scale = links.value(0).toString();
        prior[scale] = {links.value(1),links.value(2),links.value(3)};
        forms[scale];
    }
    for (auto it=forms.begin(); it!=forms.end(); ++it) {
        const auto link = prior.value(it.key());
        const auto response = link.isEmpty()?uuid():link[0].toString();
        const int rev = link.value(1).toInt();
        const bool live = link.value(2).toBool();
        const bool wanted = active && it->core;
        if (!wanted && !live) continue;
        if (live) {
            const auto sql = wanted ?
                "UPDATE scale_response SET revision=revision+1,assessment_date=? WHERE hospital_id=? AND response_id=? AND revision=?" :
                "DELETE FROM scale_response WHERE hospital_id=? AND response_id=? AND revision=?";
            QVariantList args{hospital,response,rev};
            if (wanted) args.prepend(local.value(3));
            if (run(db,sql,args).numRowsAffected()!=1) throw QStringLiteral("公共答卷修订冲突");
            if (wanted) run(db,"DELETE FROM scale_result WHERE hospital_id=? AND response_id=?",{hospital,response});
        } else {
            run(db,"INSERT INTO scale_response(hospital_id,response_id,patient_id,scale_code,assessment_date,revision) VALUES(?,?,?,?,?,?)",
                {hospital,response,person.value(0),it.key(),local.value(3),rev+1});
        }
        if (wanted) {
            for (auto row=it->rows.begin();row!=it->rows.end();++row) {
                auto a=row.value().toArray();
                run(db,"INSERT INTO scale_result(hospital_id,response_id,field_code,occurrence_key,purpose,value_type,value,answer_state,option_code) VALUES(?,?,?,'default',?,?,?,?,?)",
                    {hospital,response,row.key(),a[0].toString(),a[1].toString(),a[3]=="answered"?a[2].toVariant():QVariant(),
                     a[3].toString(),a[4].toString().isEmpty()?QVariant():a[4].toVariant()});
            }
        }
        run(db,"INSERT OR REPLACE INTO assessment_response_map VALUES(?,?,?,?,?)",{id,it.key(),response,rev+1,wanted});
    }
    run(db,"INSERT OR REPLACE INTO unified_history VALUES(?,?,?,?,?)",{id,hospital,previous+1,active,signature});
}
}

QString changeState(QSqlDatabase db,const QString &id,int expected,bool active)
{
    try {
        publish(db,id,active,expected);
        return {};
    } catch (const QString &error) { return error; }
}

QString sync(QSqlDatabase db,const QString &id)
{
    return changeState(db,id,-1,true);
}

QString exportDatabase(QSqlDatabase source, const QStringList &ids, const QString &path)
{
    if(!Access::admin())return "需要管理员交换权限";
    if (ids.isEmpty() || !source.isOpen()) return QStringLiteral("没有可导出的评估");
    if (source.databaseName()==":memory:") return QStringLiteral("请使用文件数据库");
    if (QFileInfo::exists(path)) return QStringLiteral("请使用新的文件名，避免覆盖已有数据库");
    QTemporaryDir staging(QFileInfo(path).absolutePath()+"/.scale-XXXXXX");
    if (!staging.isValid()) return QStringLiteral("无法创建临时目录");
    const auto temp=staging.filePath("public.sqlite");
    const auto connection=uuid();
    QString error;
    {
        auto db=QSqlDatabase::addDatabase("QSQLITE",connection);
        db.setDatabaseName(temp);
        try {
            if (!db.open()) throw db.lastError().text();
            for (const auto &statement:QString::fromUtf8(resource("spec/sqlite.sql")).split(';'))
                if (!statement.trimmed().isEmpty()) run(db,statement);
            auto fk=run(db,"PRAGMA foreign_keys");
            if (!fk.next() || !fk.value(0).toBool()) throw QStringLiteral("导出库外键未启用");
            fk.finish();
            run(db,"ATTACH DATABASE ? AS localdb",{QFileInfo(source.databaseName()).absoluteFilePath()});
            run(db,"BEGIN");
            run(db,"CREATE TEMP TABLE selected(id TEXT PRIMARY KEY)");
            for (const auto &id:ids) run(db,"INSERT OR IGNORE INTO selected VALUES(?)",{id});
            run(db,"INSERT INTO main.scale_response "
                "SELECT r.hospital_id,r.response_id,r.patient_id,r.scale_code,r.assessment_date,r.revision "
                "FROM selected s JOIN localdb.assessment_response_map m ON m.assessment=s.id "
                "JOIN localdb.unified_history h ON h.assessment=m.assessment "
                "JOIN localdb.scale_response r ON r.hospital_id=h.hospital AND r.response_id=m.response "
                "WHERE m.live=1 AND h.active=1");
            if (!run(db,"SELECT 1 FROM main.scale_response LIMIT 1").next())
                throw QStringLiteral("所选记录没有生效的公共答卷，请核对核心字段");
            run(db,"INSERT INTO main.scale_result "
                "SELECT d.hospital_id,d.response_id,d.field_code,d.occurrence_key,d.purpose,d.value_type,"
                "d.value,d.answer_state,d.option_code FROM localdb.scale_result d "
                "JOIN main.scale_response r USING(hospital_id,response_id)");
            run(db,"COMMIT");
        } catch (const QString &message) {
            db.rollback();
            error=message;
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(connection);
    if (error.isEmpty() && !QFile::rename(temp,path)) return QStringLiteral("保存共享数据库失败");
    return error;
}

QString install(QSqlDatabase db)
{
    try {
        auto fk=run(db,"PRAGMA foreign_keys");
        if (!fk.next() || fk.value(0).toInt()!=1) throw QStringLiteral("外键不可用");
        auto info=run(db,"SELECT sqlite_version(),json_valid('[]')");
        if (!info.next() || !info.value(1).toBool()) throw QStringLiteral("SQLite JSON 不可用");
        qInfo()<<"SQLite"<<info.value(0).toString();
        run(db,"CREATE TABLE IF NOT EXISTS unified_version(version TEXT PRIMARY KEY)");
        if (run(db,"SELECT 1 FROM unified_version WHERE version='1.0.0'").next()) {
            if (!run(db,"SELECT 1 FROM unified_version WHERE version='bindings-3'").next()) {
                auto pending=run(db,"SELECT a.assessmentId,h.revision FROM assessments a "
                    "JOIN unified_history h ON a.assessmentId=h.assessment WHERE h.active=1 "
                    "AND a.status='Submitted' AND a.scaleCode IN ('SCD','EHI','MES','RBDSQ')");
                QList<QPair<QString,int>> updates;
                while (pending.next()) updates.append({pending.value(0).toString(),pending.value(1).toInt()});
                pending.finish();
                for (const auto &update:updates) publish(db,update.first,true,update.second);
                run(db,"INSERT INTO unified_version VALUES('bindings-3')");
            }
            return {};
        }
        for (auto sql:QString::fromUtf8(resource("spec/sqlite.sql")).split(';')) {
            sql=sql.trimmed();
            if (!sql.isEmpty() && sql!="BEGIN" && sql!="COMMIT" && !sql.startsWith("PRAGMA")) run(db,sql);
        }
        run(db,"CREATE TABLE unified_patient(hospital TEXT,patient TEXT,token TEXT UNIQUE,PRIMARY KEY(hospital,patient))");
        run(db,"CREATE TABLE unified_history(assessment TEXT PRIMARY KEY,hospital TEXT,revision INTEGER,active INTEGER,snapshot TEXT)");
        run(db,"CREATE TABLE assessment_response_map(assessment TEXT,scale TEXT,response TEXT,revision INTEGER,live INTEGER,PRIMARY KEY(assessment,scale))");
        auto records=run(db,"SELECT assessmentId FROM assessments WHERE status='Submitted'");
        while (records.next()) publish(db,records.value(0).toString(),true,-1);
        run(db,"INSERT INTO unified_version VALUES('1.0.0'),('bindings-3')");
        return {};
    } catch (const QString &error) { return error; }
}
}
