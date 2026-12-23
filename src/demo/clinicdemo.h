#pragma once
#include "storage/database.h"
#include "storage/recordservice.h"
#include "storage/workflow.h"
#include <QStandardPaths>
#include <QTemporaryDir>

// Build in a new sibling directory; a failed seed cannot replace an existing database.
inline QString clinicDemoDirectory(){
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/clinic-demo-v1";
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
        auto result=service.importData(":/fixtures/mocab-demo-v1.json");
        if(!result.ok())throw result.message;
        auto sites=service.listHospitals();
        if(!sites.ok())throw sites.message;
        for(auto &h:*sites.data){
            Workflow flow({"local",h.hospitalId,true});
            PatientFilter filter;filter.hospitalId=h.hospitalId;
            auto people=service.findPatients(filter);
            if(!people.ok())throw people.message;
            int i=0;
            for(auto &p:*people.data){
                auto id=flow.create(p.patientId,i%2?"定期随访":"首次评估",QDate::currentDate().addDays(-i),
                    {"MOCAB","ESS","MMSE"},i==0?"演示组合":QString());
                if(i!=3){
                    auto t=flow.list({},id).first();
                    auto &part=t.items[0];
                    part.input.answers={{"1",1},{"3-2",2},{"4-1",1},{"4-2",0}};
                    flow.save(id,part,false);
                    if(i%2==0){
                        auto &ess=t.items[1];
                        for(int n=1;n<=8;++n)ess.input.answers[QString::number(n)]=n%3;
                        flow.save(id,ess,true);
                    }
                }
                ++i;
            }
        }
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
