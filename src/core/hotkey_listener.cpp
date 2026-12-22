#include "core/hotkey_listener.h"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPointer>
#include <QSocketNotifier>

#include <array>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>

namespace msictl {

namespace {

constexpr const char kDeviceName[] = "AT Translated Set 2 keyboard";
constexpr qint64 kDebounceMs = 300;
constexpr size_t kMaxEventsPerRead = 64;

void setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
}

} // namespace

struct HotkeyListener::Impl {
    struct Device {
        int fd = -1;
        QSocketNotifier *notifier = nullptr;
        // Preserve a trailing incomplete input_event across short reads.
        std::array<unsigned char, sizeof(input_event)> pending{};
        int pendingLen = 0;
    };

    QVector<Device> devices;
    // Scancode -> monotonic timestamp (ms) of the last emitted action.
    QHash<quint32, qint64> lastEmitted;
    QElapsedTimer clock;
    quint64 generation = 0;
    bool running = false;

    Impl() { clock.start(); }

    Device *findDevice(int fd)
    {
        for (Device &device : devices) {
            if (device.fd == fd) {
                return &device;
            }
        }
        return nullptr;
    }

    QString handleEvent(const input_event &event)
    {
        if (event.type != EV_MSC || event.code != MSC_SCAN) {
            return QString();
        }

        // Unknown codes (including the Fn key repeat scancode 0x75) are
        // ignored silently so they cannot spam the journal.
        const quint32 scancode = static_cast<quint32>(event.value);
        const QString action = HotkeyListener::actionForScancode(scancode);
        if (action.isEmpty()) {
            return QString();
        }

        const qint64 now = clock.elapsed();
        const auto it = lastEmitted.constFind(scancode);
        if (it != lastEmitted.constEnd() && (now - it.value()) < kDebounceMs) {
            return QString();
        }
        lastEmitted.insert(scancode, now);
        return action;
    }

    void drain(HotkeyListener *listener, int fd)
    {
        Device *device = findDevice(fd);
        if (!device || !running) {
            return;
        }
        const quint64 drainGeneration = generation;
        const QPointer<HotkeyListener> guard(listener);

        for (;;) {
            std::array<unsigned char,
                       (kMaxEventsPerRead + 1) * sizeof(input_event)>
                buffer{};
            const size_t pendingLen = static_cast<size_t>(device->pendingLen);
            if (pendingLen > 0) {
                std::memcpy(buffer.data(), device->pending.data(), pendingLen);
            }

            errno = 0;
            const ssize_t n = ::read(
                fd, buffer.data() + pendingLen, kMaxEventsPerRead * sizeof(input_event));

            if (n > 0) {
                const size_t total = pendingLen + static_cast<size_t>(n);
                const size_t eventCount = total / sizeof(input_event);
                const size_t remaining = total % sizeof(input_event);
                const size_t tailOffset = eventCount * sizeof(input_event);

                QVector<QString> actions;
                actions.reserve(static_cast<int>(eventCount));

                size_t offset = 0;
                for (size_t i = 0; i < eventCount; ++i) {
                    input_event event{};
                    std::memcpy(&event, buffer.data() + offset, sizeof(event));
                    offset += sizeof(event);
                    const QString action = handleEvent(event);
                    if (!action.isEmpty()) {
                        actions.append(action);
                    }
                }

                device->pendingLen = static_cast<int>(remaining);
                if (remaining > 0) {
                    std::memcpy(device->pending.data(), buffer.data() + tailOffset,
                                remaining);
                }

                for (const QString &action : actions) {
                    if (!guard || !guard->isRunning() || generation != drainGeneration) {
                        return;
                    }
                    if (!findDevice(fd)) {
                        return;
                    }
                    emit listener->hotkeyPressed(action);
                }

                if (!guard || !guard->isRunning() || generation != drainGeneration) {
                    return;
                }
                // A short read is normal on non-blocking fds; keep reading
                // until the queue is empty (EAGAIN).
                continue;
            }

            if (n == 0) {
                // EOF on an evdev node usually means the device went away.
                if (device->notifier) {
                    device->notifier->setEnabled(false);
                }
                return;
            }

            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;
            }

            qWarning("msictl: hotkey read failed on fd %d: %s", fd,
                     std::strerror(errno));
            if (device->notifier) {
                device->notifier->setEnabled(false);
            }
            return;
        }
    }
};

HotkeyListener::HotkeyListener(QObject *parent)
    : QObject(parent)
    , m_impl(new Impl)
{
}

HotkeyListener::~HotkeyListener()
{
    stop();
    delete m_impl;
    m_impl = nullptr;
}

QString HotkeyListener::actionForScancode(quint32 scancode)
{
    switch (scancode) {
    case 0x8a:
        return QStringLiteral("fn_f7");
    case 0x96:
        return QStringLiteral("fn_home");
    case 0x8e:
        return QStringLiteral("fn_pgup_pgdn");
    default:
        return QString();
    }
}

bool HotkeyListener::start(QString *error)
{
    if (error) {
        error->clear();
    }
    if (isRunning()) {
        return true;
    }

    // Clean up anything left from an earlier stopped/failed start.
    stop();

    const QDir inputDir(QStringLiteral("/sys/class/input"));
    if (!inputDir.exists()) {
        setError(error,
                 QStringLiteral("Cannot access /sys/class/input to locate input devices"));
        return false;
    }

    const QStringList entries = inputDir.entryList(
        QStringList{QStringLiteral("event*")},
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::System, QDir::Name);

    QStringList matched;
    for (const QString &entry : entries) {
        const QString namePath =
            inputDir.filePath(entry + QStringLiteral("/device/name"));
        QFile nameFile(namePath);
        if (!nameFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        const QString name =
            QString::fromUtf8(nameFile.read(256)).trimmed();
        if (name == QLatin1String(kDeviceName)) {
            matched.append(entry);
        }
    }

    if (matched.isEmpty()) {
        setError(error,
                 QStringLiteral("No \"%1\" input device found under /sys/class/input")
                     .arg(QLatin1String(kDeviceName)));
        return false;
    }

    QVector<Impl::Device> opened;
    opened.reserve(matched.size());

    for (const QString &entry : matched) {
        const QString devicePath = QStringLiteral("/dev/input/") + entry;
        const QByteArray encodedPath = QFile::encodeName(devicePath);
        const int fd = ::open(encodedPath.constData(),
                              O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            const int err = errno;
            for (const Impl::Device &device : opened) {
                if (device.fd >= 0) {
                    ::close(device.fd);
                }
            }
            QString message =
                QStringLiteral("Failed to open %1: %2")
                    .arg(devicePath, QString::fromLocal8Bit(std::strerror(err)));
            if (err == EACCES || err == EPERM) {
                message += QStringLiteral(
                    " (add the user to the 'input' group or run as root)");
            }
            setError(error, message);
            return false;
        }

        Impl::Device device;
        device.fd = fd;
        opened.append(device);
    }

    for (Impl::Device &device : opened) {
        auto *notifier = new QSocketNotifier(device.fd, QSocketNotifier::Read, this);
        const int fd = device.fd;
        connect(notifier, &QSocketNotifier::activated, this,
                [this, fd]() { m_impl->drain(this, fd); });
        notifier->setEnabled(true);
        device.notifier = notifier;
    }

    m_impl->lastEmitted.clear();
    m_impl->clock.restart();
    m_impl->devices = std::move(opened);
    ++m_impl->generation;
    m_impl->running = true;
    return true;
}

void HotkeyListener::stop()
{
    if (!m_impl) {
        return;
    }

    m_impl->running = false;
    ++m_impl->generation;

    for (Impl::Device &device : m_impl->devices) {
        if (device.notifier) {
            device.notifier->setEnabled(false);
            device.notifier->disconnect(this);
            delete device.notifier;
            device.notifier = nullptr;
        }
        if (device.fd >= 0) {
            ::close(device.fd);
            device.fd = -1;
        }
    }
    m_impl->devices.clear();
    m_impl->lastEmitted.clear();
}

bool HotkeyListener::isRunning() const
{
    return m_impl && m_impl->running;
}

} // namespace msictl
