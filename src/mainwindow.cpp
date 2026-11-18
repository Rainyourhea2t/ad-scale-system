#include "mainwindow.h"
#include "pages/assessmentpage.h"
#include "pages/patientpage.h"
#include "pages/searchpage.h"
#include "shared/service_contract.h"
#include <QStatusBar>
#include <QTabWidget>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("认知量表录入系统"));
    resize(1060, 700);
    setMinimumSize(800, 560);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("mainTabs"));
    tabs->addTab(new PatientPage(tabs), QStringLiteral("患者管理"));
    tabs->addTab(new AssessmentPage(tabs), QStringLiteral("量表填写"));
    tabs->addTab(new SearchPage(tabs), QStringLiteral("查询统计"));
    setCentralWidget(tabs);
    statusBar()->showMessage(QStringLiteral("就绪"));
}
