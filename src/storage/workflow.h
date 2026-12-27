#include "access.h"
#pragma once
#include "assessmentvalidation.h"
#include <QtSql>
#include <QDir>
#include <QJsonDocument>
#include <QFile>
#include <QUuid>

namespace AdScale {
struct ScaleCatalog {
    static QJsonObject resolve(QString code,QString version="1.0") {
        QFile f(":/storage/scales/"+code.toLower()+"-"+version+".json");
        if(!f.open(QIODevice::ReadOnly)) return {};
        auto d=QJsonDocument::fromJson(f.readAll()).object();
        if(d["scaleCode"]!=code || d["scaleVersion"]!=version) return {};
        return d;
    }
    static QStringList codes() {
        QStringList out;
        for(auto file:QDir(":/storage/scales").entryList({"*-1.0.json"},QDir::Files)){
            auto code=file.section('-',0,0).toUpper();
            if(!resolve(code).isEmpty()) out<<code;
        }
        return out;
    }
};
// Source: https://epworthsleepinessscale.com/about-the-ess/
// Auxiliary only. Never substitute the computed value for the paper score.
struct ScoreEngine {
    static std::optional<int> evaluate(QString code,QString version,const QJsonObject &answers){
        if(code!="ESS" || version!="1.0")return {};
        int total=0;
        for(int i=1;i<=8;++i){
            auto value=answers.value(QString::number(i));
            if(!value.isDouble() || value.toInt(-1)<0 || value.toInt()>3)return {};
            total+=value.toInt();
        }
        return total;
    }
};
struct TaskItem {
    AssessmentInput input;
    int rev=0, scroll=0;
    bool complete=false;
};
struct Task {
    QString id,patient,site,kind,state,name,number;
    QDate day;
    QList<TaskItem> items;
    QString phase,focus,comment,condition;
    int seq=0;
    bool editable(QString code) const {return state=="open" && (focus.isEmpty() || focus==code);}
    int done() const {int n=0; for(auto &i:items) n+=i.complete; return n;}
};
struct Session { QString actor,site; bool writable=false; bool reviewer=false; };
struct Followup { QString id,source,patient,name,due,owner,note,outcome,visit; };
struct History {
    QString id,task,code,version,date,condition,review,author,notes,person,site,number,sex,birth;
    int edition=0;
    QJsonObject answers;
};
class Workflow {
    Session session;
    QSqlDatabase db=QSqlDatabase::database("adscale",false);
    QSqlQuery sql(QString statement,QVariantList args={}) const {
        if(Access::enforced){
            Access::check(session.actor==Access::login && Access::clinical() && Access::allowed(session.site));
            if(session.reviewer)Access::check(Access::role()=="审核医生");
        }
        QSqlQuery q(db);
        if(!q.prepare(statement)) throw q.lastError().text();
        for(auto &a:args) q.addBindValue(a);
        if(!q.exec()) throw q.lastError().text();
        return q;
    }
    void change(const std::function<void()> &body){
        if(Access::enforced && !session.reviewer)Access::check(Access::edit());
        if(!session.writable || session.actor.isEmpty() || session.site.isEmpty()) throw QString("当前会话没有写入权限");
        if(!db.transaction()) throw db.lastError().text();
        try {body(); if(!db.commit()) throw db.lastError().text();}
        catch(...){db.rollback(); throw;}
    }
    void publishTask(const Task &t);
    void event(const Task &t,QString action,QString note,QString scale={},QString condition={});
    void audit(QString id,QString action,QString before={},QString after={},QString reason={}){
        sql("INSERT INTO audit_events(actor,at,target,action,beforeValue,afterValue,reason) VALUES(?,?,?,?,?,?,?)",
            {session.actor,QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),id,action,before,after,reason});
    }
public:
    explicit Workflow(Session s):session(s){}
    void decide(const Task &,QString action,QString note,QString code={});
    QStringList trail(QString task) const;
    QStringList activity() const;
    QList<History> history(QString patient={},bool previous=false) const;
    QList<Followup> plans(QString patient={}) const;
    QString plan(QString source,QDate due,QString owner,QString note);
    QString arrive(QString planId);
    void revisePlan(QString id,QDate due,QString reason,bool cancel);
    QMap<QString,QStringList> templates() const {
        QMap<QString,QStringList> out;
        auto q=sql("SELECT name,codes FROM task_templates WHERE site=?",{session.site});
        while(q.next()) out[q.value(0).toString()]=q.value(1).toString().split(',');
        return out;
    }
    QString create(QString patient,QString kind,QDate day,QStringList codes,QString saveAs={},QString followup={}){
        QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        change([&]{
            if(session.reviewer)throw QString("请切换评估员身份");
            if(codes.isEmpty() || codes.removeDuplicates() || !day.isValid() || day>QDate::currentDate()
                || !QStringList{"首次评估","定期随访","自定义评估"}.contains(kind)) throw QString("请检查评估类型、日期与量表组合");
            if(!sql("SELECT 1 FROM patients WHERE patientId=? AND hospitalId=?",{patient,session.site}).next())
                throw QString("患者不在当前机构范围内");
            sql("INSERT INTO visits VALUES(?,?,?,?)",{id,patient,session.site,day.toString(Qt::ISODate)});
            sql("INSERT INTO tasks VALUES(?,?,?,'open',?)",{id,id,kind,QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)});
            int pos=0;
            for(auto code:codes){
                if(!Access::active(code,"1.0") || ScaleCatalog::resolve(code).isEmpty()) throw QString("缺少量表定义 ")+code;
                sql("INSERT INTO task_items(task,scale,version,position,day) VALUES(?,?,'1.0',?,?)",{id,code,pos++,day.toString(Qt::ISODate)});
            }
            if(!saveAs.trimmed().isEmpty())
                sql("INSERT INTO task_templates VALUES(?,?,?)",{session.site,saveAs.trimmed(),codes.join(',')});
            if(!followup.isEmpty()){
                auto check=sql("UPDATE followups SET outcome='到诊',visit=? WHERE id=? AND outcome IS NULL AND source IN (SELECT t.id FROM tasks t JOIN visits v ON t.visit=v.id WHERE v.site=? AND v.patient=?)",{id,followup,session.site,patient});
                if(check.numRowsAffected()!=1)throw QString("随访已处理或不属于该患者");
                audit(followup,"arrive",{},id);
            }
            audit(id,"create_task",{},codes.join(','));
        });
        return id;
    }
    QList<Task> list(QString patient={},QString id={}) const {
        if(session.actor.isEmpty()) throw QString("未登录");
        QString query="SELECT t.id,v.patient,t.kind,t.state,v.day,p.name,p.localPatientNo,i.scale,i.version,i.answers,i.day,i.rev,i.complete,i.scroll,"
            "e.seq,e.event,e.scale,e.note,e.conditionLabel,i.assessment "
            "FROM tasks t JOIN visits v ON t.visit=v.id JOIN patients p ON v.patient=p.patientId JOIN task_items i ON t.id=i.task "
            "LEFT JOIN review_events e ON e.seq=(SELECT max(seq) FROM review_events WHERE task=t.id) "
            "WHERE v.site=? AND t.state!='legacy'";
        QVariantList args{session.site};
        if(!patient.isEmpty()){query+=" AND v.patient=?";args<<patient;}
        if(!id.isEmpty()){query+=" AND t.id=?";args<<id;}
        auto q=sql(query+" ORDER BY t.created DESC,t.id,i.position",args);
        QList<Task> out;
        while(q.next()){
            auto str=[&](int i){return q.value(i).toString();};
            if(out.isEmpty() || out.last().id!=str(0))
                out.append(Task{str(0),str(1),session.site,str(2),str(3),str(5),str(6),QDate::fromString(str(4),Qt::ISODate),{},{},{},{},{},0});
            auto &t=out.last();
            t.seq=q.value(14).toInt();t.phase=str(15);t.focus=str(16);t.comment=str(17);t.condition=str(18);
            if(t.phase=="approved" || t.phase=="archived")t.state=t.phase;
            TaskItem item;
            item.input={str(19),str(1),session.site,str(7),str(8),QDate::fromString(str(10),Qt::ISODate),QJsonDocument::fromJson(q.value(9).toByteArray()).object()};
            item.rev=q.value(11).toInt(); item.complete=q.value(12).toBool(); item.scroll=q.value(13).toInt();
            out.last().items<<item;
        }
        return out;
    }
    struct Reuse {
        QJsonObject patch;
        QStringList lines;
    };
    static Reuse preview(const AssessmentInput &from,const AssessmentInput &to){
        Reuse out;
        if(from.patientId!=to.patientId || from.hospitalId!=to.hospitalId ||
           from.assessmentDate!=to.assessmentDate || from.scaleVersion!="1.0" || to.scaleVersion!="1.0")return out;
        auto code=from.scaleCode=="SCD"?to.scaleCode:to.scaleCode=="SCD"?from.scaleCode:QString();
        if(code!="SCDQ9" && code!="HAMD17")return out;
        auto fields=ScaleCatalog::resolve(code)["fields"].toArray();
        auto baseline=ScaleCatalog::resolve("SCD")["fields"].toArray();
        for(const auto &v:fields){
            auto f=v.toObject();
            auto key=f["id"].toString();
            if(!baseline.contains(v) || key.endsWith("_SCORE"))continue;
            auto a=from.answers.value(key),b=to.answers.value(key);
            if(code=="SCDQ9"){
                if(!key.startsWith("D0") || !a.isString() || !f["options"].toArray().contains(a))continue;
            }else if(!key.startsWith("F9.") || !a.isDouble() || a.toInt(-1)<0 || a.toInt()>f["maximum"].toInt())continue;
            bool empty=b.isNull() || b.isUndefined();
            if(empty)out.patch.insert(key,a);
            out.lines<<key+" "+f["label"].toString()+"  "+a.toVariant().toString()+
                (empty?" → 填入空项":a==b?" · 已相同":" · 冲突，保留原答");
        }
        return out;
    }
    void reuse(QString id,TaskItem &target,QString source,int revision,QJsonObject expected){
        auto &in=target.input;
        QJsonObject updated;
        change([&]{
            auto tasks=list({},id);
            if(tasks.isEmpty() || session.reviewer || !tasks.first().editable(in.scaleCode))
                throw QString("任务不可编辑");
            const auto &items=tasks.first().items;
            auto find=[&](QString code)->TaskItem{
                for(const auto &item:items)if(item.input.scaleCode==code)return item;
                throw QString("量表不属于本任务");
            };
            auto src=find(source),dst=find(in.scaleCode);
            if(src.rev!=revision || dst.rev!=target.rev || dst.input.patientId!=in.patientId ||
               dst.input.hospitalId!=in.hospitalId || expected.isEmpty() ||
               preview(src.input,dst.input).patch!=expected)throw QString("没有可复用项或记录已变化，请重新打开核对");
            updated=dst.input.answers;
            for(auto key:expected.keys())updated.insert(key,expected.value(key));
            auto json=QString::fromUtf8(QJsonDocument(updated).toJson(QJsonDocument::Compact));
            auto q=sql("UPDATE task_items SET answers=?,rev=rev+1,complete=0 WHERE task=? AND scale=? AND rev=?",
                       {json,id,in.scaleCode,target.rev});
            if(q.numRowsAffected()!=1)throw QString("记录已变化");
            audit(id+"/"+in.scaleCode,"reuse",QString::fromUtf8(QJsonDocument(dst.input.answers).toJson(QJsonDocument::Compact)),
                  json,source+" rev "+QString::number(revision)+" "+expected.keys().join(","));
        });
        in.answers=updated;
        ++target.rev;
        target.complete=false;
    }
    void save(QString id,TaskItem &item,bool finish){
        auto &in=item.input;
        change([&]{
            auto rows=list({},id);
            if(rows.isEmpty() || session.reviewer || !rows.first().editable(in.scaleCode) || rows.first().patient!=in.patientId || in.hospitalId!=session.site)
                throw QString("任务已锁定或无权修改");
            if(!in.assessmentDate.isValid() || in.assessmentDate>QDate::currentDate()) throw QString("评估日期无效");
            if(finish){
                auto checked=validateAssessmentAnswers(in.scaleCode,in.scaleVersion,in.answers,SaveMode::Submit);
                if(!checked.ok()) throw checked.fieldErrors.isEmpty()?checked.message:checked.fieldErrors.first().message;
                in.answers=*checked.data;
            }
            QString json=QString::fromUtf8(QJsonDocument(in.answers).toJson(QJsonDocument::Compact));
            auto old=sql("SELECT answers FROM task_items WHERE task=? AND scale=?",{id,in.scaleCode});
            if(!old.next()) throw QString("任务中没有这份量表");
            QString before=old.value(0).toString();old.finish();
            auto q=sql("UPDATE task_items SET answers=?,day=?,rev=rev+1,complete=?,scroll=? WHERE task=? AND scale=? AND version=? AND rev=?",
                {json,in.assessmentDate.toString(Qt::ISODate),int(finish),item.scroll,id,in.scaleCode,in.scaleVersion,item.rev});
            if(q.numRowsAffected()!=1) throw QString("已有更新，请重新打开任务，当前输入尚未保存");
            audit(id+"/"+in.scaleCode,finish?"complete":"draft",before,json);
        });
        ++item.rev;item.complete=finish;
    }
    void submit(const Task &snapshot,QString notes={},QString condition="常规",QString reason={}){
        change([&]{
            auto rows=list({},snapshot.id);
            if(rows.isEmpty() || rows.first().state!="open" || rows.first().items.size()!=snapshot.items.size()) throw QString("任务不存在或已送审");
            const auto &task=rows.first();
            if(session.reviewer || snapshot.seq!=task.seq)throw QString("身份或任务版本不符");
            if(!task.focus.isEmpty() && reason.trimmed().isEmpty())throw QString("请说明修改原因");
            if(condition.trimmed().isEmpty())throw QString("请记录评分条件");
            int n=0;
            for(auto &item:rows.first().items){
                auto &in=item.input;
                if(!item.complete || item.rev!=snapshot.items.at(n++).rev ||
                    !validateAssessmentAnswers(in.scaleCode,in.scaleVersion,in.answers,SaveMode::Submit).ok())
                    throw QString("请检查未完成或已变更的量表 ")+in.scaleCode;
            }
            if(sql("UPDATE tasks SET state='pending' WHERE id=? AND state='open'",{snapshot.id}).numRowsAffected()!=1)
                throw QString("提交冲突");
            if(!reason.trimmed().isEmpty())notes+="\n修改原因 · "+reason.trimmed();
            event(task,"pending",notes.trimmed(),{},condition.trimmed());
            audit(snapshot.id,"submit","open","pending",reason);
        });
    }
};
}
