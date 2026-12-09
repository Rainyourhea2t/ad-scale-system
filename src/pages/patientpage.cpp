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

PatientPage::PatientPage(QWidget* parent) : QWidget(parent)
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
    hospitalCombo->addItem(QStringLiteral("演示医院一"), QStringLiteral("H001"));
    form->addRow(QStringLiteral("登记医院 *"), hospitalCombo);

    layout->addLayout(form);

    auto* buttons = new QHBoxLayout();
    auto* draftBtn = new QPushButton(QStringLiteral("暂存草稿"), this);
    auto* submitBtn = new QPushButton(QStringLiteral("正式提交"), this);
    buttons->addWidget(draftBtn);
    buttons->addWidget(submitBtn);
    buttons->addStretch();
    layout->addLayout(buttons);

    connect(draftBtn, &QPushButton::clicked, this, [this]() {
        QMessageBox::information(this, QStringLiteral("暂存"),
            QStringLiteral("草稿保存将在存储模块完成后接入。"));
    });

        connect(submitBtn, &QPushButton::clicked, this, [this]() {
        if (nameEdit->text().trimmed().isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("填写错误"),
                QStringLiteral("请填写患者姓名"));
            nameEdit->setFocus();
            return;
        }
        if (!maleRadio->isChecked() && !femaleRadio->isChecked()) {
            QMessageBox::warning(this, QStringLiteral("填写错误"),
                QStringLiteral("请选择性别"));
            maleRadio->setFocus();
            return;
        }
        if (hospitalCombo->currentIndex() <= 0) {
            QMessageBox::warning(this, QStringLiteral("填写错误"),
                QStringLiteral("请选择登记医院"));
            hospitalCombo->setFocus();
            return;
        }
        QMessageBox::information(this, QStringLiteral("提交成功"),
            QStringLiteral("姓名：%1，必填项已检查通过").arg(nameEdit->text()));
    });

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

    layout->addWidget(new QLabel(QStringLiteral("暂无患者记录。"), this));
}