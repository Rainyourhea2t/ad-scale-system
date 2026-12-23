#include "mainwindow.h"
#include "pages/assessmentpage.h"
#include "pages/patientpage.h"
#include "pages/searchpage.h"
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QLabel>

QWidget *createEntry(QWidget *,AdScale::IRecordService &);

MainWindow::MainWindow(QWidget* parent, AdScale::IRecordService* records, bool demo)
    : QMainWindow(parent)
{
    if (records) {
        reports_.emplace(*records);
    }
    setWindowTitle(QStringLiteral("认知量表录入系统"));
    resize(1240, 800);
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
    auto shell = new QWidget(this);
    auto shellLayout = new QVBoxLayout(shell);
    shellLayout->setContentsMargins(0,0,0,0);
    shellLayout->setSpacing(0);
    auto brand = new QLabel(QStringLiteral("✚  AD 临床认知评估系统"),shell);
    brand->setObjectName("appBrand");
    shellLayout->addWidget(brand);
    shellLayout->addWidget(tabs,1);
    setCentralWidget(shell);
    shell->setStyleSheet(R"QSS(
        QWidget {font-family:"Microsoft YaHei";color:#213e50}
        QLabel#appBrand {background:#163f53;color:white;font-size:21px;font-weight:bold;padding:15px 22px}
        QTabWidget::pane {border:0;background:#f2f5f7}
        QTabBar::tab {background:#e7eef1;color:#425e70;padding:12px 28px;border-bottom:3px solid transparent}
        QTabBar::tab:selected {background:white;color:#187580;border-bottom:3px solid #288890;font-weight:bold}
        QLineEdit,QComboBox,QDateEdit {background:white;border:1px solid #cad8df;border-radius:4px;padding:6px}
        QPushButton {background:white;border:1px solid #bfced6;border-radius:4px;padding:7px 14px}
        QPushButton:hover {background:#e5f3f4;border-color:#288890}
        QPushButton:disabled {color:#8799a3;background:#f1f4f6}
        QTableWidget,QListWidget {background:white;border:1px solid #d9e2e7;gridline-color:#e5ebee}
        QHeaderView::section {background:#eaf1f4;padding:8px;border:0;border-right:1px solid #dbe5e9}
    )QSS");
    statusBar()->showMessage(QStringLiteral("就绪"));
    if (demo) {
        tabs->setCurrentWidget(search);
    }
}
