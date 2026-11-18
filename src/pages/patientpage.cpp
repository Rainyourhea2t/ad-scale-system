#include "patientpage.h"
#include <QHeaderView>
#include <QLabel>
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
