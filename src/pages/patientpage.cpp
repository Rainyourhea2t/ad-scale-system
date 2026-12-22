#include "patientpage.h"
#include <QComboBox>
#include <QDateEdit>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace AdScale;
PatientPage::PatientPage(QWidget* parent, IRecordService *service) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    auto* heading = new QLabel(QStringLiteral("患者档案"), this);
    QFont titleFont = heading->font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    heading->setFont(titleFont);
    layout->addWidget(heading);

    auto* description = new QLabel(
        QStringLiteral("统一管理患者基本资料，关联历次量表评估。"), this);
    description->setWordWrap(true);
    layout->addWidget(description);

    auto* form = new QFormLayout();  //自动排成"左边标签、右边输入框"

    nameEdit = new QLineEdit(this);
    nameEdit->setPlaceholderText(QStringLiteral("请填写姓名"));
    form->addRow(QStringLiteral("姓名 *"), nameEdit);// * 表示必填
    noEdit = new QLineEdit(this);
    noEdit->setPlaceholderText(QStringLiteral("本院患者编号（可空）"));
    form->addRow(QStringLiteral("患者编号"), noEdit);


    auto* sexRow = new QHBoxLayout();
    maleRadio = new QRadioButton(QStringLiteral("男"), this);
    femaleRadio = new QRadioButton(QStringLiteral("女"), this);
    sexRow->addWidget(maleRadio);
    sexRow->addWidget(femaleRadio);
    sexRow->addStretch();
    form->addRow(QStringLiteral("性别"), sexRow);

    birthEdit = new QDateEdit(this);
    birthEdit->setCalendarPopup(true);
    birthEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    form->addRow(QStringLiteral("出生日期"), birthEdit);

    hospitalCombo = new QComboBox(this);
    hospitalCombo->addItem(QStringLiteral("请选择医院"), QString());
    if (service) {
        auto hospitals=service->listHospitals();
        if (hospitals.data) for (const auto &h:*hospitals.data) hospitalCombo->addItem(h.name,h.hospitalId);
    }
    birthEdit->setMinimumDate(QDate(1800,1,1));
    birthEdit->setMaximumDate(QDate::currentDate());
    birthEdit->setSpecialValueText("未知");
    birthEdit->setDate(birthEdit->minimumDate());
    form->addRow(QStringLiteral("登记医院 *"), hospitalCombo);

    layout->addLayout(form);

    auto* buttons = new QHBoxLayout();
    auto* draftBtn = new QPushButton(QStringLiteral("暂存草稿"), this);
    auto* submitBtn = new QPushButton(QStringLiteral("正式提交"), this);
    buttons->addWidget(draftBtn);
    buttons->addWidget(submitBtn);
    buttons->addStretch();
    layout->addLayout(buttons);

    auto* table = new QTableWidget(0, 5, this);
    table->setObjectName(QStringLiteral("patientTable"));
    table->setHorizontalHeaderLabels({QStringLiteral("患者编号"), QStringLiteral("姓名"),
        QStringLiteral("性别"), QStringLiteral("出生日期"), QStringLiteral("登记医院")});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAccessibleName(QStringLiteral("患者档案列表"));
    layout->addWidget(table, 1);

    draftBtn->setText("新建 / 清空表单");
    submitBtn->setText("保存患者");
    if (!service) { submitBtn->setEnabled(false); return; }
    auto refresh=[=] {
        auto patients=service->findPatients({});
        table->setRowCount(0);
        if (!patients.data) return;
        for (const auto &p:*patients.data) {
            const auto row=table->rowCount();
            table->insertRow(row);
            QStringList values={p.localPatientNo,p.name,p.sex==Sex::Male?"男":p.sex==Sex::Female?"女":"未知",
                p.birthDate.toString(Qt::ISODate),p.hospitalId};
            for (int i=0;i<values.size();++i) table->setItem(row,i,new QTableWidgetItem(values[i]));
            table->item(row,0)->setData(Qt::UserRole,p.patientId);
        }
    };
    connect(table,&QTableWidget::cellDoubleClicked,this,[=](int row,int){
        const auto id=table->item(row,0)->data(Qt::UserRole).toString();
        auto result=service->getPatient(id);
        if (!result.data) return;
        const auto &p=*result.data;
        nameEdit->setProperty("id",id);
        nameEdit->setText(p.name);
        noEdit->setText(p.localPatientNo);
        for (auto radio:{maleRadio,femaleRadio}) {
            radio->setAutoExclusive(false);
            radio->setChecked(false);
            radio->setAutoExclusive(true);
        }
        if(p.sex!=Sex::Unknown) (p.sex==Sex::Male?maleRadio:femaleRadio)->setChecked(true);
        birthEdit->setDate(p.birthDate.isValid()?p.birthDate:birthEdit->minimumDate());
        hospitalCombo->setCurrentIndex(hospitalCombo->findData(p.hospitalId));
        hospitalCombo->setEnabled(false);
        submitBtn->setText("保存修改");
    });
    connect(draftBtn,&QPushButton::clicked,this,[=] {
        nameEdit->setProperty("id",QVariant());
        nameEdit->clear();
        noEdit->clear();
        for (auto radio:{maleRadio,femaleRadio}) {
            radio->setAutoExclusive(false);
            radio->setChecked(false);
            radio->setAutoExclusive(true);
        }
        birthEdit->setDate(birthEdit->minimumDate());
        hospitalCombo->setEnabled(true);
        hospitalCombo->setCurrentIndex(0);
        submitBtn->setText("保存患者");
    });
    connect(submitBtn,&QPushButton::clicked,this,[=] {
        if (!maleRadio->isChecked() && !femaleRadio->isChecked()) {
            QMessageBox::warning(this,"患者档案","请选择性别");
            return;
        }
        PatientInput input;
        input.patientId=nameEdit->property("id").toString();
        input.hospitalId=hospitalCombo->currentData().toString();
        input.name=nameEdit->text().trimmed();
        input.localPatientNo=noEdit->text().trimmed();
        input.sex=maleRadio->isChecked()?Sex::Male:Sex::Female;
        if (birthEdit->date()!=birthEdit->minimumDate()) input.birthDate=birthEdit->date();
        auto result=service->savePatient(input);
        if (!result.ok()) { QMessageBox::warning(this,"保存失败",result.message); return; }
        refresh();
        draftBtn->click();
    });
    refresh();
}
