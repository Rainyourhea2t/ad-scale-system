#include "pages/notice.h"
#include "patientpage.h"
#include <QtWidgets>
using namespace AdScale;
QString editPatient(QWidget *parent,IRecordService &records,QString site,QString id){
    QDialog d(parent);
    d.setWindowTitle(id.isEmpty()?"新建患者":"编辑患者");
    d.setMinimumWidth(420);
    auto form=new QFormLayout(&d);
    form->setContentsMargins(24,24,24,24);
    form->setSpacing(15);
    auto name=new QLineEdit;
    name->setObjectName("patientName");
    auto number=new QLineEdit;
    number->setObjectName("patientNumber");
    auto sex=new QComboBox;
    sex->addItems({"未知","男","女"});
    auto birth=new QDateEdit;
    birth->setCalendarPopup(true);
    birth->setDateRange(QDate(1800,1,1),QDate::currentDate());
    birth->setSpecialValueText("未知");
    birth->setDisplayFormat("yyyy-MM-dd");
    birth->setDate(birth->minimumDate());
    auto sites=new QComboBox;
    auto hospitals=records.listHospitals();
    if(hospitals.data) for(auto &h:*hospitals.data) sites->addItem(h.name,h.hospitalId);
    sites->setCurrentIndex(sites->findData(site));
    sites->setEnabled(false);
    if(!id.isEmpty()){
        auto r=records.getPatient(id);
        if(!r.ok() || r.data->hospitalId!=site){Notice::warning(parent,"读取失败",r.message);return {};}
        name->setText(r.data->name); number->setText(r.data->localPatientNo);
        sex->setCurrentIndex(int(r.data->sex));
        if(r.data->birthDate.isValid()) birth->setDate(r.data->birthDate);
    }
    form->addRow("登记医院",sites);
    form->addRow("姓名 *",name);
    form->addRow("院内编号",number);
    form->addRow("性别",sex);
    form->addRow("出生日期",birth);
    auto actions=new QDialogButtonBox(QDialogButtonBox::Cancel);
    actions->button(QDialogButtonBox::Cancel)->setText("取消");
    auto save=actions->addButton("保存患者",QDialogButtonBox::ActionRole);
    save->setObjectName("primary");
    form->addRow(actions);
    QObject::connect(actions,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    QObject::connect(save,&QPushButton::clicked,&d,[&]{
        if(name->text().trimmed().isEmpty()){
            Notice::warning(&d,"必填项未填","请填写姓名后再保存。");return;
        }
        PatientInput input{id,site,number->text(),name->text(),Sex(sex->currentIndex()),
            birth->date()==birth->minimumDate()?QDate():birth->date()};
        auto result=records.savePatient(input);
        if(!result.ok()){Notice::warning(&d,"保存失败",result.message);return;}
        id=result.data->patientId;d.accept();
    });
    return d.exec()==QDialog::Accepted?id:QString();
}
