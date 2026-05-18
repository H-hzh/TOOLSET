#include <QApplication>
#include <QCoreApplication>
#include <QMetaType>

#include "core/copyplan.h"
#include "ui/mainwindow.h"

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName(QStringLiteral("Toolset"));
    QCoreApplication::setApplicationName(QStringLiteral("Toolset"));
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication application(argc, argv);

    qRegisterMetaType<CopySummary>("CopySummary");

    MainWindow window;
    window.show();

    return application.exec();
}