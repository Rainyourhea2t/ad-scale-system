#include "searchpage.h"
#include <QLabel>
#include <QVBoxLayout>

SearchPage::SearchPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    auto* heading = new QLabel(QStringLiteral("查询与统计"), this);
    QFont titleFont = heading->font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    heading->setFont(titleFont);
    layout->addWidget(heading);

    auto* description = new QLabel(
        QStringLiteral("查阅患者的历史量表，汇总评估记录并导出数据。"), this);
    description->setWordWrap(true);
    layout->addWidget(description);
    layout->addStretch();

    auto* empty = new QLabel(QStringLiteral("暂无可查询的量表记录"), this);
    empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty);
    auto* help = new QLabel(QStringLiteral("保存评估记录后，可在此查看历史记录和统计结果。"), this);
    help->setWordWrap(true);
    help->setAlignment(Qt::AlignCenter);
    layout->addWidget(help);
    layout->addStretch();
}
