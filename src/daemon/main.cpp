#include "daemon.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <csignal>
#include <unistd.h>

namespace {
volatile std::sig_atomic_t g_stopRequested = 0;

void handleSignal(int) {
    g_stopRequested = 1;
}
} // namespace

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("msictl-daemon"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("MSI GS65 fan and keyboard RGB control daemon"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    if (::geteuid() != 0) {
        qCritical("msictl-daemon: must run as root (needs EC and hidraw access)");
        return 1;
    }

    std::signal(SIGTERM, handleSignal);
    std::signal(SIGINT, handleSignal);

    Daemon daemon;
    QString error;
    if (!daemon.start(&error)) {
        qCritical().noquote() << "msictl-daemon:" << error;
        return 1;
    }

    QTimer stopPoll;
    stopPoll.setInterval(200);
    QObject::connect(&stopPoll, &QTimer::timeout, &app, [&app]() {
        if (g_stopRequested) {
            app.quit();
        }
    });
    stopPoll.start();

    const int rc = app.exec();
    daemon.shutdown();
    return rc;
}
