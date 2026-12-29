#pragma once
#include "storage/workflow.h"
#include <QComboBox>

namespace DemoCases {
inline QString scenario(const QString &site,const QString &number){
    if(!site.startsWith("SIM-"))return {};
    if(number=="0001")return "开始评估";
    if(number=="0002")return "续填草稿";
    if(number=="0003")return "审核复核";
    if(number=="0004")return "处理退回";
    if(number=="0006")return "归档与复测";
    return {};
}

// Use one visit per example in landings, while patient detail keeps the entire history.
inline QSet<QString> latestVisits(const QList<AdScale::Task> &tasks){
    QHash<QString,const AdScale::Task*> latest;
    for(const auto &task:tasks){
        if(scenario(task.site,task.number).isEmpty())continue;
        const auto previous=latest.value(task.patient);
        if(!previous || previous->day<task.day)latest.insert(task.patient,&task);
    }
    QSet<QString> visits;
    for(const auto *task:latest)visits.insert(task->id);
    return visits;
}
inline QComboBox *scopePicker(bool examples){
    auto picker=new QComboBox;
    picker->setObjectName("demoDataScope");
    picker->setAccessibleName("演示数据范围");
    picker->addItems({"示例病例","全院数据"});
    picker->setCurrentIndex(examples?0:1);
    return picker;
}
}
