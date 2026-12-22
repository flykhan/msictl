#include "mainwindow.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QIcon>
#include <QTextStream>

#ifndef MSICTL_GUI_VERSION
#define MSICTL_GUI_VERSION "0.2.1"
#endif

namespace {

constexpr const char *kGuiService = "org.msictl.Gui";
constexpr const char *kGuiPath = "/org/msictl/Gui";
constexpr const char *kGuiInterface = "org.msictl.Gui";

} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QStringLiteral("--help") || arg == QStringLiteral("-h")) {
            QTextStream out(stdout);
            out << "用法 / Usage: msictl-gui [选项/options]\n\n"
                   "MSI GS65 风扇与键盘 RGB 控制图形界面。\n"
                   "MSI GS65 fan and keyboard RGB control GUI.\n\n"
                   "选项 / Options:\n"
                   "  -h, --help     显示此帮助信息 / Show this help\n"
                   "  -V, --version  显示版本信息 / Show version\n\n"
                   "说明：GUI 通过系统 D-Bus 调用 msictl-daemon，并在会话 D-Bus 上提供\n"
                   "org.msictl.Gui 单实例服务（Show() 可呼出已有窗口）。\n"
                   "Note: The GUI talks to msictl-daemon over the system D-Bus and exposes\n"
                   "org.msictl.Gui on the session D-Bus (single instance; Show() raises\n"
                   "the existing window).\n"
                   "另见 / See also: man msictl-gui\n";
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
    QApplication::setWindowIcon(MainWindow::applicationIcon());

    QDBusConnection session = QDBusConnection::sessionBus();
    if (session.isConnected()
        && !session.registerService(QString::fromLatin1(kGuiService))) {
        // Another instance owns org.msictl.Gui: ask it to show its window and
        // exit without creating a second window.
        QDBusMessage message = QDBusMessage::createMethodCall(
            QString::fromLatin1(kGuiService), QString::fromLatin1(kGuiPath),
            QString::fromLatin1(kGuiInterface), QStringLiteral("Show"));
        session.call(message, QDBus::Block, 2000);
        return 0;
    }

    MainWindow window;
    GuiService service(&window);
    if (session.isConnected()
        && !session.registerObject(QString::fromLatin1(kGuiPath), &service,
                                   QDBusConnection::ExportAllSlots)) {
        QTextStream err(stderr);
        err << "msictl-gui: failed to export " << kGuiService << ": "
            << session.lastError().message() << '\n';
    }

    window.show();
    return QApplication::exec();
}
