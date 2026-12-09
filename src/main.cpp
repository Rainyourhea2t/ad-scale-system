#include "mainwindow.h"
#include "demo/demorecordservice.h"
#include "storage/database.h"
#include "storage/recordservice.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFont>
#include <QMessageBox>
#include <memory>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("AdScaleSystem"));
    QApplication::setApplicationDisplayName(QStringLiteral("认知量表录入系统"));
    QApplication::setOrganizationName(QStringLiteral("SoftwareEngineeringGroup"));

    QFont font = app.font();
    font.setPointSize(11);
    app.setFont(font);

    QCommandLineParser parser;
    const QCommandLineOption demoOption(QStringLiteral("demo"),
        QStringLiteral("用虚构数据演示查询与导出。"));
    const QCommandLineOption seedDemoOption(QStringLiteral("seed-demo"),
        QStringLiteral("在本地数据库中添加演示医院后退出。"));
    parser.addOption(demoOption);
    parser.addOption(seedDemoOption);
    parser.process(app);

    const bool demo = parser.isSet(demoOption);
    const bool seedDemo = parser.isSet(seedDemoOption);
    if ((!demo || seedDemo) && !initializeDatabase()) {
        QMessageBox::critical(nullptr, QStringLiteral("错误"),
            QStringLiteral("数据库初始化失败，程序无法启动。"));
        return 1;
    }
    if (seedDemo) {
        return seedDemoHospitals() ? 0 : 1;
    }

    std::unique_ptr<AdScale::IRecordService> records;
    if (demo) {
        records = std::make_unique<AdScale::DemoRecordService>();
    } else {
        records = std::make_unique<AdScale::RecordService>();
    }
    MainWindow window(nullptr, records.get(), demo);
    window.show();
    return app.exec();
}
