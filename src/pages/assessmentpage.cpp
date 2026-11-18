#include "assessmentpage.h"
#include <QLabel>
#include <QVBoxLayout>

AssessmentPage::AssessmentPage(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 24, 24, 24);
    layout->setSpacing(16);

    auto* heading = new QLabel(QStringLiteral("量表填写"), this);
    QFont titleFont = heading->font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    heading->setFont(titleFont);
    layout->addWidget(heading);

    auto* description = new QLabel(
        QStringLiteral("选择患者和量表，记录本次评估的答案。"), this);
    description->setWordWrap(true);
    layout->addWidget(description);
    layout->addStretch();

    auto* empty = new QLabel(QStringLiteral("尚未选择患者"), this);
    empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty);
    auto* help = new QLabel(QStringLiteral("患者档案建立后，可在此开始一次量表评估。"), this);
    help->setWordWrap(true);
    help->setAlignment(Qt::AlignCenter);
    layout->addWidget(help);
    layout->addStretch();
}
