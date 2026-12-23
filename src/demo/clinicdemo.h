#include "pages/research.h"
#pragma once
#include "storage/database.h"
#include "storage/recordservice.h"
#include "storage/workflow.h"
#include <QStandardPaths>
#include <QTemporaryDir>

// Build in a new sibling directory; a failed seed cannot replace an existing database.
inline QString clinicDemoDirectory(){
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/clinic-demo-v3";
}
inline void openClinicDemo(){
    using namespace AdScale;
    auto path=clinicDemoDirectory();

    if(!QFileInfo::exists(path)){
        QDir().mkpath(QFileInfo(path).absolutePath());
        QTemporaryDir tmp(path+"-XXXXXX");
        if(!tmp.isValid())throw QString("无法创建演示目录");
        if(!initializeDatabase(tmp.path()))throw QString("初始化失败");
        RecordService service;
        Research::seed(service);
        QSqlDatabase::database("adscale").close();
        QFile mark(tmp.filePath("fixture-v1"));
        if(!mark.open(QIODevice::WriteOnly) || mark.write("AD-course-1")!=11)throw QString("无法标记演示库");
        mark.close();
        if(!QDir().rename(tmp.path(),path)) throw QString("演示目录被占用");
        tmp.setAutoRemove(false);
    }
    QFile mark(path+"/fixture-v1");
    if(!mark.open(QIODevice::ReadOnly) || mark.readAll()!="AD-course-1" || !QFileInfo::exists(path+"/ad-scale.db"))
        throw QString("演示目录缺少标记或数据库，已停止");
    if(!initializeDatabase(path))throw QString("无法打开演示库");
}
