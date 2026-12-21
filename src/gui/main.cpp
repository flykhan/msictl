#include "mainwindow.h"

#include <QApplication>
#include <QTextStream>

#ifndef MSICTL_GUI_VERSION
#define MSICTL_GUI_VERSION "0.1.0"
#endif

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--version") || arg == QStringLiteral("-V")) {
            QTextStream out(stdout);
            out << "msictl-gui " << MSICTL_GUI_VERSION << '\n';
            return 0;
        }
    }

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("msictl-gui"));
    QApplication::setApplicationDisplayName(QStringLiteral("MSIctl"));
    QApplication::setOrganizationName(QStringLiteral("msictl"));
    QApplication::setApplicationVersion(QStringLiteral(MSICTL_GUI_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("msictl-gui"));

    MainWindow window;
    window.show();
    return QApplication::exec();
}
