#include "mainwindow.h"
#include <QApplication>
#include <QFont>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("AdScaleSystem"));
    QApplication::setApplicationDisplayName(QStringLiteral("认知量表录入系统"));
    QApplication::setOrganizationName(QStringLiteral("SoftwareEngineeringGroup"));

    QFont font = app.font();
    font.setPointSize(11);
    app.setFont(font);

    MainWindow window;
    window.show();
    return app.exec();
}
