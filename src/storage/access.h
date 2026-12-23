#pragma once
#include <QtSql>
#include "shared/service_contract.h"

namespace Access {
inline QString login;
inline bool enforced=false;
inline QSqlQuery run(QString sql,QVariantList args={},QSqlDatabase db=QSqlDatabase::database("adscale",false)){
    QSqlQuery q(db);
    if(!q.prepare(sql))throw q.lastError().text();
    for(auto &v:args)q.addBindValue(v);
    if(!q.exec())throw q.lastError().text();
    return q;
}
inline QString role(){
    if(!enforced)return "管理员";
    try{
        auto q=run("SELECT role FROM accounts WHERE login=? AND enabled=1",{login});
        if(q.next())return q.value(0).toString();
    }catch(const QString &){}
    return {};
}
inline bool admin(){return role()=="管理员";}
inline bool clinical(){auto r=role();return r=="管理员" || r=="评估员" || r=="审核医生";}
inline bool edit(){return !enforced || role()=="评估员" || admin();}
inline QStringList sites(){
    QStringList result;
    if(!enforced)return result;
    try{
        auto q=run("SELECT h.hospitalId FROM hospitals h JOIN accounts a ON a.login=? AND a.enabled=1 LEFT JOIN site_grants g ON g.login=a.login AND g.site=h.hospitalId WHERE a.role='管理员' OR a.site=h.hospitalId OR g.untilDay>=?",{login,QDate::currentDate().toString(Qt::ISODate)});
        while(q.next())result<<q.value(0).toString();
    }catch(const QString &){}
    return result;
}
inline bool allowed(QString site){return !enforced || sites().contains(site);}
inline void check(bool ok){if(!ok)throw QString("当前账号没有该操作或机构权限");}
inline void actor(){
    if(enforced)run("UPDATE current_actor SET actor=? WHERE id=1",{login});
}
inline void audit(QString target,QString action,QString before={},QString after={},QString reason={}){
    if(!enforced)return;
    run("INSERT INTO audit_events(actor,at,target,action,beforeValue,afterValue,reason) VALUES(?,?,?,?,?,?,?)",
        {login.isEmpty()?QStringLiteral("anonymous"):login,QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),target,action,before,after,reason});
}
inline void mutate(const std::function<void()> &fn){
    auto db=QSqlDatabase::database("adscale");
    if(!db.transaction())throw db.lastError().text();
    try{actor();fn();if(!db.commit())throw db.lastError().text();}
    catch(...){db.rollback();throw;}
}
inline bool active(QString code,QString version){
    if(!enforced)return true;
    auto q=run("SELECT enabled FROM catalog_versions WHERE code=? AND version=?",{code,version});
    return q.next() && q.value(0).toBool();
}
inline bool logFile(QString path,QString operation){
    try{audit(QFileInfo(path).fileName(),operation);return true;}catch(const QString &){return false;}
}
}
