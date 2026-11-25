#include "mainwindow.h"
#include <QApplication>
#include <QFont>
#include "storage/database.h"
#include <QMessageBox>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("AdScaleSystem"));
    QApplication::setApplicationDisplayName(QStringLiteral("认知量表录入系统"));
    QApplication::setOrganizationName(QStringLiteral("SoftwareEngineeringGroup"));
    if (!initializeDatabase()) {
    QMessageBox::critical(nullptr, QStringLiteral("错误"),
                          QStringLiteral("数据库初始化失败，程序无法启动。"));
    return 1;
}

    QFont font = app.font();
    font.setPointSize(11);
    app.setFont(font);

    MainWindow window;
    window.show();
    return app.exec();
}
