#pragma once
#include "access.h"
#include <QCryptographicHash>
#include <QSaveFile>
#include <QScopeGuard>

namespace Snapshots {
inline QSqlDatabase current(){
    auto db=QSqlDatabase::database("adscale",false);
    Access::check(db.isOpen() && Access::admin());
    return db;
}
inline QString directory(){
    auto dir=QFileInfo(current().databaseName()).absoluteDir().filePath("backups");
    if(QFileInfo(dir).isSymLink() || QFileInfo(dir).isJunction() || !QDir().mkpath(dir))
        throw QString("无法使用本库的备份目录");
    return dir;
}
inline QStringList names(){
    return QDir(directory()).entryList({"AD-*.sqlite"},QDir::Files|QDir::NoSymLinks,QDir::Name|QDir::Reversed);
}
inline QString schema(QSqlDatabase db){
    auto q=Access::run("SELECT type,name,sql FROM sqlite_master WHERE name NOT LIKE 'sqlite_%' ORDER BY type,name",{},db);
    QString result;
    while(q.next())result+=q.value(0).toString()+q.value(1).toString()+q.value(2).toString();
    if(result.isEmpty() || q.lastError().isValid())throw QString("无法核对库结构");
    return result;
}
inline void verify(QString path){
    auto source=current();
    auto key=QUuid::createUuid().toString();
    auto cleanup=qScopeGuard([&]{QSqlDatabase::removeDatabase(key);});
    auto db=QSqlDatabase::addDatabase("QSQLITE",key);
    db.setConnectOptions("QSQLITE_OPEN_READONLY");
    db.setDatabaseName(path);
    if(!db.open())throw QString("无法读取备份");
    auto ok=Access::run("PRAGMA integrity_check",{},db);
    auto fk=Access::run("PRAGMA foreign_key_check",{},db);
    if(!ok.next() || ok.value(0).toString()!="ok" || fk.next() || fk.lastError().isValid()
        || schema(source)!=schema(db))throw QString("数据库完整性、外键或结构检查失败");
    if(Access::enforced && !Access::run("SELECT 1 FROM accounts WHERE enabled=1 AND role='管理员'",{},db).next())
        throw QString("备份缺少可用管理员");
}
inline QByteArray digest(QString path){
    QFile f(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if(!f.open(QIODevice::ReadOnly) || !hash.addData(&f))throw QString("备份读取失败");
    return hash.result().toHex();
}
inline QString save(bool before=false){
    auto db=current();
    QTemporaryDir staging(directory()+"/stage-XXXXXX");
    if(!staging.isValid())throw QString("无法创建备份临时目录");
    auto path=staging.filePath("copy.sqlite");
    Access::run("VACUUM INTO ?",{path},db);
    verify(path);
    auto name="AD-"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz")+
        (before?"-before-":"-manual-")+digest(path)+".sqlite";
    if(!QFile::rename(path,directory()+"/"+name))throw QString("保存备份失败");
    Access::audit(name,"备份数据库");
    return name;
}
inline QString restore(QString name){
    auto db=current();
    if(!names().contains(name))throw QString("只能恢复本库的备份");
    auto path=directory()+"/"+name;
    auto expected=name.section('-',-1).chopped(7).toLatin1();
    if(expected!=digest(path))throw QString("备份校验失败，已停止恢复");
    verify(path);
    auto rollback=save(true);
    auto target=db.databaseName();
    QSaveFile replacement(target);
    replacement.setDirectWriteFallback(false);
    QFile in(path);
    if(!in.open(QIODevice::ReadOnly) || !replacement.open(QIODevice::WriteOnly))
        throw QString("无法准备恢复文件");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while(!in.atEnd()){
        auto chunk=in.read(1024*1024);
        if(chunk.isEmpty() || replacement.write(chunk)!=chunk.size())throw QString("恢复暂存失败");
        hash.addData(chunk);
    }
    if(hash.result().toHex()!=expected)throw QString("备份读取期间发生变化");
    db.close();
    auto open=[&]{
        if(!db.open())throw QString("数据库无法重开，请退出程序并检查备份目录");
        Access::run("PRAGMA foreign_keys=ON",{},db);
    };
    for(auto suffix:{"-journal","-wal","-shm"}){
        if(QFileInfo::exists(target+suffix)){
            open();
            throw QString("库有活动日志，已停止替换");
        }
    }
    if(!replacement.commit()){
        open();
        throw QString("数据库被占用或磁盘空间不足，原库保留");
    }
    try{
        open();
        Access::audit(name,"恢复数据库",{},rollback);
    }catch(const QString &error){
        QCoreApplication::exit(1);
        throw QString("已替换数据库，但重开或审计失败，程序将退出。恢复前备份为 ")+rollback+"\n"+error;
    }
    return rollback;
}
}
