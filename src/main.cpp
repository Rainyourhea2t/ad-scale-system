#include "mainwindow.h"
#include "demo/demorecordservice.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFont>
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
    parser.addOption(demoOption);
    parser.process(app);

    const bool demo = parser.isSet(demoOption);
    std::unique_ptr<AdScale::IRecordService> records;
    if (demo) {
        records = std::make_unique<AdScale::DemoRecordService>();
    }
    MainWindow window(nullptr, records.get(), demo);
    window.show();
    return app.exec();
}
