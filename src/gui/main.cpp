#include "mainwindow.h"

#include <QApplication>
#include <QString>
#include <QTextStream>

#ifndef MSICTL_GUI_VERSION
#define MSICTL_GUI_VERSION "0.1.0"
#endif

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--help") || arg == QStringLiteral("-h")) {
            QTextStream out(stdout);
            out << "Usage: msictl-gui [options]\n\n"
                   "MSI GS65 fan and keyboard RGB control GUI.\n\n"
                   "Options:\n"
                   "  -h, --help     Show this help\n"
                   "  -V, --version  Show version\n\n"
                   "The GUI talks to msictl-daemon over the system D-Bus.\n"
                   "See also: man msictl-gui\n";
            return 0;
        }
    }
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
