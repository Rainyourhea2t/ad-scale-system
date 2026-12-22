#include "mainwindow.h"
#include "pages/assessmentpage.h"
#include "pages/patientpage.h"
#include "pages/searchpage.h"
#include <QStatusBar>
#include <QTabWidget>

QWidget *createEntry(QWidget *,AdScale::IRecordService &);

MainWindow::MainWindow(QWidget* parent, AdScale::IRecordService* records, bool demo)
    : QMainWindow(parent)
{
    if (records) {
        reports_.emplace(*records);
    }
    setWindowTitle(QStringLiteral("认知量表录入系统"));
    resize(1060, 700);
    setMinimumSize(800, 560);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("mainTabs"));
    tabs->addTab(new PatientPage(tabs,demo ? nullptr : records), QStringLiteral("患者管理"));
    tabs->addTab(records && !demo ? createEntry(tabs,*records) : new AssessmentPage(tabs), QStringLiteral("量表填写"));
    auto* search = new SearchPage(tabs, records, reports_ ? &*reports_ : nullptr, demo);
    tabs->addTab(search, QStringLiteral("查询统计"));
    connect(tabs, &QTabWidget::currentChanged, search, [tabs, search](int index) {
        if (tabs->widget(index) == search) {
            search->refresh();
        }
    });
    setCentralWidget(tabs);
    statusBar()->showMessage(QStringLiteral("就绪"));
    if (demo) {
        tabs->setCurrentWidget(search);
    }
}
