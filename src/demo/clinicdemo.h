#pragma once
#include "storage/database.h"
#include "storage/recordservice.h"
#include "storage/workflow.h"
#include <QStandardPaths>
#include <QTemporaryDir>

// Build in a new sibling directory; a failed seed cannot replace an existing database.
inline QString clinicDemoDirectory(){
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/clinic-demo-v2";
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
                Workflow doctor({"reviewer",h.hospitalId,true,true});
                for(int visit=0;visit<5;++visit){
                    auto day=QDate::currentDate().addDays(-160+visit*37-i);
                    auto ref=flow.create(p.patientId,visit?"定期随访":"首次评估",day,{"ESS","FAQ"});
                    auto group=flow.list({},ref).first();
                    for(auto &form:group.items){
                        bool ess=form.input.scaleCode=="ESS";
                        int sum=0;
                        for(int n=1;n<=(ess?8:10);++n){
                            int score=(n+visit+i)%3;
                            if(n<=visit)score=visit%2?0:2;
                            form.input.answers[QString::number(n)]=score;sum+=score;
                        }
                        form.input.answers["S01"]=sum;
                        flow.save(ref,form,true);
                    }
                    flow.submit(group,"虚构演示 · 已核对纸表分项","常规");
                    if(visit==4 && i==1)continue;
                    if(visit==4 && i==2){
                        doctor.decide(flow.list({},ref).first(),"returned","请核对第 3 项原始记录","ESS");continue;
                    }
                    doctor.decide(flow.list({},ref).first(),"approved","已核对分项及记录日期");
                    if(visit==4 && i==3)continue;
                    doctor.decide(flow.list({},ref).first(),"archived","");
                    if(visit==3)flow.plan(ref,QDate::currentDate().addDays(2*i-1),"评估员甲","复测预约");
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
