#include "workflow.h"
#include "unified/writer.h"
namespace AdScale {
namespace {
QString now(){return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);}
QString uid(){return QUuid::createUuid().toString(QUuid::WithoutBraces);}
QString local(QString iso){return QDateTime::fromString(iso,Qt::ISODateWithMs).toLocalTime().toString("yyyy-MM-dd HH:mm");}
QString actorName(QString actor){
    if(actor=="reviewer")return "审核医生";
    if(actor=="local")return "评估员";
    return actor;
}
QString actionName(QString key){
    static const QMap<QString,QString> names{{"pending","提交审核"},{"submit","提交审核"},{"approved","审核通过"},
        {"returned","退回修改"},{"correction","授权更正"},{"archived","正式归档"},{"create_task","创建任务"},
        {"draft","暂存"},{"complete","完成量表"},{"plan","预约随访"},{"arrive","随访到诊"},{"cancel","取消随访"},
        {"reschedule","调整随访"},{"create_patient","建立档案"},{"update_patient","更新档案"}};
    return names.value(key,key);
}
}
void Workflow::event(const Task &t,QString action,QString note,QString scale,QString condition){
    sql("INSERT INTO review_events(task,event,actor,stamp,note,scale,conditionLabel) VALUES(?,?,?,?,?,?,?)",
        {t.id,action,session.actor,now(),note,scale,condition});
}
void Workflow::decide(const Task &snapshot,QString action,QString note,QString code){
    change([&]{
        auto rows=list({},snapshot.id);
        if(!session.reviewer || rows.isEmpty() || snapshot.seq!=rows.first().seq)throw QString("需要审核身份或任务已更新，请刷新");
        auto t=rows.first();
        note=note.trimmed();
        bool reopen=action=="returned" || action=="correction";
        if(!((t.state=="pending" && (action=="approved" || action=="returned")) ||
            (t.state=="approved" && action=="archived") || (t.state=="archived" && action=="correction")))
            throw QString("当前状态不允许此操作");
        auto author=sql("SELECT actor FROM review_events WHERE task=? AND event='pending' ORDER BY seq DESC LIMIT 1",{t.id});
        if((author.next()?author.value(0).toString():"local")==session.actor)throw QString("不可审核本人提交的任务");
        author.finish();
        if(note.isEmpty() && action!="archived")throw QString("审核意见或更正理由不能为空");
        if(reopen){
            if(sql("UPDATE task_items SET complete=0,rev=rev+1 WHERE task=? AND scale=?",{t.id,code}).numRowsAffected()!=1)
                throw QString("请选择退回或更正的量表");
            sql("UPDATE tasks SET state='open' WHERE id=?",{t.id});
        }else code.clear();
        if(action=="archived")publishTask(t);
        event(t,action,note,code,t.condition);
        audit(t.id,action,t.state,reopen?"open":action,note);
    });
}
void Workflow::publishTask(const Task &t){
    auto person=sql("SELECT p.name,p.localPatientNo,p.sex,p.birthDate,h.name FROM patients p JOIN hospitals h ON h.hospitalId=? WHERE p.patientId=?",{session.site,t.patient});
    if(!person.next())throw QString("无法读取患者");
    auto submitted=sql("SELECT actor,note,conditionLabel FROM review_events WHERE task=? AND event='pending' ORDER BY seq DESC LIMIT 1",{t.id});
    bool has= submitted.next();
    auto count=sql("SELECT coalesce(max(edition),0)+1 FROM archived_forms WHERE task=?",{t.id});
    count.next();int edition=count.value(0).toInt();
    QString stamp=now();
    auto approval=sql("SELECT actor,stamp,note FROM review_events WHERE seq=? AND event='approved'",{t.seq});
    if(!approval.next())throw QString("缺少审核通过记录");
    QString review=actorName(approval.value(0).toString())+" · "+local(approval.value(1).toString())+" · "+approval.value(2).toString()
        +" / 归档 "+actorName(session.actor)+" · "+local(stamp);
    for(const auto &part:t.items){
        auto in=part.input;
        auto valid=validateAssessmentAnswers(in.scaleCode,in.scaleVersion,in.answers,SaveMode::Submit);
        if(!part.complete || !valid.ok() || !in.assessmentDate.isValid() || in.assessmentDate>QDate::currentDate())
            throw QString("量表未通过归档校验 ")+in.scaleCode;
        auto data=QString::fromUtf8(QJsonDocument(*valid.data).toJson(QJsonDocument::Compact));
        auto day=in.assessmentDate.toString(Qt::ISODate);
        int expected=0;
        auto id=in.assessmentId;
        if(id.isEmpty()){
            id=uid();
            sql("INSERT INTO assessments(assessmentId,patientId,hospitalId,scaleCode,scaleVersion,assessmentDate,status,answers,createdAt,updatedAt) VALUES(?,?,?,?,?,?,'Submitted',?,?,?)",
                {id,t.patient,session.site,in.scaleCode,in.scaleVersion,day,data,stamp,stamp});
            sql("UPDATE task_items SET assessment=? WHERE task=? AND scale=?",{id,t.id,in.scaleCode});
        }else{
            auto prior=sql("SELECT revision FROM archived_forms WHERE task=? AND edition=? AND assessment=?",{t.id,edition-1,id});
            if(!prior.next())throw QString("旧版归档记录缺失");
            expected=prior.value(0).toInt();
            if(sql("UPDATE assessments SET assessmentDate=?,answers=?,updatedAt=? WHERE assessmentId=? AND patientId=? AND hospitalId=? AND scaleCode=? AND scaleVersion=?",
                {day,data,stamp,id,t.patient,session.site,in.scaleCode,in.scaleVersion}).numRowsAffected()!=1)throw QString("归档关联冲突");
        }
        auto error=Unified::changeState(db,id,expected,true);
        if(!error.isEmpty())throw in.scaleCode+" · "+error;
        auto rev=sql("SELECT revision FROM unified_history WHERE assessment=? AND active=1",{id});
        if(!rev.next())throw QString("未生成有效修订");
        QJsonObject snapshot{{"name",person.value(0).toString()},{"number",person.value(1).toString()},
            {"sex",person.value(2).toString()},{"birth",person.value(3).toString()},{"site",person.value(4).toString()},
            {"author",has?actorName(submitted.value(0).toString()):"评估员"},{"notes",has?submitted.value(1).toString():""},
            {"condition",has?submitted.value(2).toString():""},{"review",review},{"date",day},{"version",in.scaleVersion},{"answers",*valid.data}};
        sql("INSERT INTO archived_forms VALUES(?,?,?,?,?,?)",{t.id,edition,in.scaleCode,id,rev.value(0),QString::fromUtf8(QJsonDocument(snapshot).toJson(QJsonDocument::Compact))});
    }
}
QStringList Workflow::trail(QString task) const{
    QStringList out;
    auto q=sql("SELECT stamp,actor,event,note,scale,conditionLabel FROM review_events e JOIN tasks t ON t.id=e.task JOIN visits v ON v.id=t.visit WHERE e.task=? AND v.site=? ORDER BY seq DESC",{task,session.site});
    while(q.next())out<<local(q.value(0).toString())+"   "+actorName(q.value(1).toString())+"   "+actionName(q.value(2).toString())+
        " "+q.value(4).toString()+"  "+q.value(5).toString()+"\n"+q.value(3).toString();
    return out;
}
QStringList Workflow::activity() const{
    QStringList out;
    auto q=sql("SELECT a.at,a.action,p.name,a.actor FROM audit_events a JOIN tasks t ON t.id=substr(a.target,1,36) JOIN visits v ON v.id=t.visit JOIN patients p ON p.patientId=v.patient WHERE v.site=? "
        "UNION ALL SELECT a.at,a.action,p.name,a.actor FROM audit_events a JOIN patients p ON a.target=p.patientId WHERE p.hospitalId=? "
        "UNION ALL SELECT a.at,a.action,p.name,a.actor FROM audit_events a JOIN followups f ON a.target=f.id JOIN tasks t ON t.id=f.source JOIN visits v ON v.id=t.visit JOIN patients p ON p.patientId=v.patient WHERE v.site=? ORDER BY 1 DESC LIMIT 8",{session.site,session.site,session.site});
    while(q.next())out<<local(q.value(0).toString()).mid(5)+"   "+actionName(q.value(1).toString())+"   "+q.value(2).toString()+"  ·  "+actorName(q.value(3).toString());
    return out;
}
QList<History> Workflow::history(QString patient,bool previous) const{
    auto q=sql("SELECT a.assessmentId,a.scaleCode,a.scaleVersion,a.assessmentDate,a.answers,p.name,p.localPatientNo,p.sex,p.birthDate,h.name,f.task,f.edition,f.snapshot "
        "FROM assessments a JOIN patients p ON p.patientId=a.patientId JOIN hospitals h ON h.hospitalId=a.hospitalId "
        "LEFT JOIN archived_forms f ON f.assessment=a.assessmentId LEFT JOIN unified_history u ON u.assessment=a.assessmentId "
        "WHERE a.status='Submitted' AND a.hospitalId=? AND (?='' OR a.patientId=?) AND coalesce(u.active,1)=1 "
        "AND (? OR f.edition IS NULL OR f.edition=(SELECT max(edition) FROM archived_forms WHERE assessment=a.assessmentId)) ORDER BY a.assessmentDate DESC,a.createdAt DESC,f.edition DESC,a.scaleCode",
        {session.site,patient.isEmpty()?QStringLiteral(""):patient,patient,int(previous)});
    QList<History> result;
    while(q.next()){
        auto s=[&](int i){return q.value(i).toString();};
        History r;r.id=s(0);r.code=s(1);r.task=s(10);r.edition=q.value(11).toInt();
        if(!r.edition){
            r.version=s(2);r.date=s(3);r.answers=QJsonDocument::fromJson(q.value(4).toByteArray()).object();
            r.person=s(5);r.number=s(6);r.sex=s(7);r.birth=s(8);r.site=s(9);r.review="历史生效 · 审核信息未知";
        }else{
            auto obj=QJsonDocument::fromJson(q.value(12).toByteArray()).object();
            auto field=[&](QString key){return obj.value(key).toString();};
            r.version=field("version");r.date=field("date");r.answers=obj["answers"].toObject();
            r.person=field("name");r.number=field("number");r.sex=field("sex");r.birth=field("birth");r.site=field("site");
            r.review=field("review");r.author=field("author");r.notes=field("notes");r.condition=field("condition");
        }
        result<<r;
    }
    return result;
}
QList<Followup> Workflow::plans(QString patient) const{
    auto q=sql("SELECT f.id,f.source,v.patient,p.name,f.due,f.owner,f.note,f.outcome,f.visit FROM followups f JOIN tasks t ON t.id=f.source JOIN visits v ON v.id=t.visit JOIN patients p ON p.patientId=v.patient WHERE v.site=? AND (?='' OR v.patient=?) ORDER BY f.outcome IS NOT NULL,f.due",
        {session.site,patient.isEmpty()?QStringLiteral(""):patient,patient});
    QList<Followup> result;
    while(q.next()){
        auto s=[&](int n){return q.value(n).toString();};
        result.append({s(0),s(1),s(2),s(3),s(4),s(5),s(6),s(7),s(8)});
    }
    return result;
}
QString Workflow::plan(QString source,QDate due,QString owner,QString note){
    if(Access::enforced)Access::check(Access::edit() && !session.reviewer);
    auto id=uid();
    change([&]{
        auto rows=list({},source);
        if(rows.isEmpty() || rows.first().state!="archived" || owner.trimmed().isEmpty() || !due.isValid() || due<=rows.first().day)
            throw QString("请从已归档任务预约，填写负责人及访视之后的日期");
        sql("INSERT INTO followups(id,source,due,owner,note) VALUES(?,?,?,?,?)",{id,source,due.toString(Qt::ISODate),owner.trimmed(),note});
        audit(id,"plan",{},due.toString(Qt::ISODate));
    });
    return id;
}
void Workflow::revisePlan(QString id,QDate due,QString reason,bool cancel){
    if(Access::enforced)Access::check(Access::edit() && !session.reviewer);
    change([&]{
        for(const auto &f:plans()){
            if(f.id!=id || !f.outcome.isEmpty())continue;
            auto sources=list({},f.source);
            if(sources.isEmpty() || reason.trimmed().isEmpty() || (!cancel && (!due.isValid() || due<=sources.first().day)))throw QString("请核对日期和变更理由");
            auto day=cancel?f.due:due.toString(Qt::ISODate);
            if(sql("UPDATE followups SET outcome=?,due=?,note=? WHERE id=? AND outcome IS NULL",
                {cancel?QVariant("取消"):QVariant(),day,f.note+" · "+reason,id}).numRowsAffected()!=1)break;
            audit(id,cancel?"cancel":"reschedule",f.due,day,reason);
            return;
        }
        throw QString("随访已处理或无权访问");
    });
}
QString Workflow::arrive(QString id){
    for(const auto &f:plans()){
        if(f.id!=id || !f.outcome.isEmpty())continue;
        auto candidates=list({},f.source);
        if(candidates.isEmpty() || candidates.first().state!="archived")throw QString("来源任务未归档或正在更正，请先完成审核");
        const auto &source=candidates.first();
        QStringList codes;for(const auto &i:source.items)codes<<i.input.scaleCode;
        return create(f.patient,"定期随访",QDate::currentDate(),codes,{},id);
    }
    throw QString("随访已处理或无权访问");
}
}
