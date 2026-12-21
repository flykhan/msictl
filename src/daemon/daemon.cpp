#include "daemon.h"

#include "core/dbus_contract.h"
#include "core/types.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QtDebug>

using namespace msictl;

Daemon::Daemon(QObject *parent)
    : QObject(parent) {
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &Daemon::tick);
}

Daemon::~Daemon() {
    shutdown();
}

void Daemon::loadConfig() {
    QFile file(QStringLiteral("/etc/msictl/config.json"));
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    if (obj.contains("emergency_cpu_temp")) {
        m_emergencyCpuTemp = obj.value("emergency_cpu_temp").toInt(m_emergencyCpuTemp);
    }
    if (obj.contains("emergency_gpu_temp")) {
        m_emergencyGpuTemp = obj.value("emergency_gpu_temp").toInt(m_emergencyGpuTemp);
    }
    if (obj.contains("restore_delta")) {
        m_restoreDelta = obj.value("restore_delta").toInt(m_restoreDelta);
    }
    if (obj.contains("restore_on_exit")) {
        m_restoreOnExit = obj.value("restore_on_exit").toBool(m_restoreOnExit);
    }
    m_emergencyCpuTemp = qBound(70, m_emergencyCpuTemp, 100);
    m_emergencyGpuTemp = qBound(65, m_emergencyGpuTemp, 95);
    m_restoreDelta = qBound(1, m_restoreDelta, 20);
}

bool Daemon::start(QString *error) {
    loadConfig();

    QString fanError;
    m_fanAvailable = m_fan.initialize(&fanError);
    if (!m_fanAvailable) {
        qWarning().noquote() << "msictl-daemon: fan controller unavailable:" << fanError;
    }

    QString kbdError;
    if (!m_kbd.initialize(&kbdError)) {
        qWarning().noquote() << "msictl-daemon: keyboard unavailable:" << kbdError;
    }
    refreshStatusCache();

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        const QString msg = QStringLiteral("cannot connect to system D-Bus: %1").arg(bus.lastError().message());
        if (error) *error = msg;
        return false;
    }
    if (!bus.registerService(QString::fromLatin1(DBusService))) {
        const QString msg = QStringLiteral("cannot register D-Bus service %1: %2")
                                .arg(QString::fromLatin1(DBusService), bus.lastError().message());
        if (error) *error = msg;
        return false;
    }
    if (!bus.registerObject(QString::fromLatin1(DBusPath), this, QDBusConnection::ExportAllSlots)) {
        const QString msg = QStringLiteral("cannot register D-Bus object %1: %2")
                                .arg(QString::fromLatin1(DBusPath), bus.lastError().message());
        if (error) *error = msg;
        return false;
    }

    m_timer.start();
    m_started = true;
    qInfo().noquote() << "msictl-daemon: started (fan" << (m_fanAvailable ? "ok" : "unavailable")
                      << ", keyboard" << (m_kbd.isConnected() ? "ok" : "unavailable") << ")";
    return true;
}

void Daemon::shutdown() {
    if (m_shutdownDone || !m_started) {
        return;
    }
    m_shutdownDone = true;
    m_timer.stop();

    if (m_fanAvailable && m_restoreOnExit) {
        QString err;
        if (m_boostForced) {
            m_fan.setCoolerBoost(m_boostPrevious, &err);
            m_boostForced = false;
        } else {
            m_fan.setCoolerBoost(false, &err);
        }
        err.clear();
        if (!m_fan.setFanMode(FanMode::Auto, &err)) {
            qWarning().noquote() << "msictl-daemon: failed to restore auto fan mode:" << err;
        }
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    bus.unregisterObject(QString::fromLatin1(DBusPath));
    bus.unregisterService(QString::fromLatin1(DBusService));
    m_started = false;
    qInfo().noquote() << "msictl-daemon: stopped";
}

QString Daemon::ok(const QJsonObject &extra) const {
    QJsonObject obj = extra;
    obj.insert("ok", true);
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

QString Daemon::fail(const QString &message) const {
    QJsonObject obj;
    obj.insert("ok", false);
    obj.insert("error", message);
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

QJsonObject Daemon::statusObject() {
    QJsonObject root = m_cachedStatus.toJson();
    root.insert("ok", true);
    root.insert("fan_available", m_fanAvailable);
    root.insert("keyboard", m_kbd.stateJson());

    QJsonObject safety;
    safety.insert("emergency_cpu_temp", m_emergencyCpuTemp);
    safety.insert("emergency_gpu_temp", m_emergencyGpuTemp);
    safety.insert("restore_delta", m_restoreDelta);
    safety.insert("restore_on_exit", m_restoreOnExit);
    safety.insert("boost_forced", m_boostForced);
    root.insert("safety", safety);
    return root;
}

QString Daemon::Status() {
    if (!m_statusCacheValid) {
        refreshStatusCache();
    }
    return ok(statusObject());
}

QString Daemon::GetFanCurve() {
    QJsonObject obj;
    obj.insert("cpu", m_fan.readCurve(true).toJson());
    obj.insert("gpu", m_fan.readCurve(false).toJson());
    refreshStatusCache();
    return ok(obj);
}

QString Daemon::SetFanCurve(const QString &cpuJson, const QString &gpuJson, bool applyAdvanced) {
    if (!m_fanAvailable) {
        return fail(QStringLiteral("fan controller unavailable"));
    }
    QString parseError;
    const FanCurve cpu = FanCurve::fromJson(QJsonDocument::fromJson(cpuJson.toUtf8()).object(), &parseError);
    if (parseError.isEmpty() == false) {
        return fail(QStringLiteral("invalid CPU curve: %1").arg(parseError));
    }
    const FanCurve gpu = FanCurve::fromJson(QJsonDocument::fromJson(gpuJson.toUtf8()).object(), &parseError);
    if (parseError.isEmpty() == false) {
        return fail(QStringLiteral("invalid GPU curve: %1").arg(parseError));
    }
    QString err;
    if (!m_fan.applyCurves(cpu, gpu, applyAdvanced, &err)) {
        return fail(err);
    }
    refreshStatusCache();
    return ok();
}

QString Daemon::SetFanMode(const QString &mode) {
    if (!m_fanAvailable) {
        return fail(QStringLiteral("fan controller unavailable"));
    }
    const FanMode parsed = fanModeFromString(mode.trimmed().toLower());
    if (parsed == FanMode::Unknown) {
        return fail(QStringLiteral("unknown fan mode: %1 (expected auto, silent or advanced)").arg(mode));
    }
    QString err;
    if (!m_fan.setFanMode(parsed, &err)) {
        return fail(err);
    }
    refreshStatusCache();
    QJsonObject extra;
    extra.insert("fan_mode", fanModeToString(parsed));
    return ok(extra);
}

QString Daemon::SetCoolerBoost(bool on) {
    if (!m_fanAvailable) {
        return fail(QStringLiteral("fan controller unavailable"));
    }
    QString err;
    if (!m_fan.setCoolerBoost(on, &err)) {
        return fail(err);
    }
    if (m_boostForced) {
        m_boostForced = false;
    }
    refreshStatusCache();
    QJsonObject extra;
    extra.insert("cooler_boost", on);
    return ok(extra);
}

QString Daemon::SetShiftMode(const QString &mode) {
    if (!m_fanAvailable) {
        return fail(QStringLiteral("fan controller unavailable"));
    }
    const ShiftMode parsed = shiftModeFromString(mode.trimmed().toLower());
    if (parsed == ShiftMode::Unknown || parsed == ShiftMode::Unspecified) {
        return fail(QStringLiteral("unknown shift mode: %1 (expected eco, comfort, sport or turbo)").arg(mode));
    }
    QString err;
    if (!m_fan.setShiftMode(parsed, &err)) {
        return fail(err);
    }
    refreshStatusCache();
    QJsonObject extra;
    extra.insert("shift_mode", shiftModeToString(parsed));
    return ok(extra);
}

QString Daemon::SetFanSpeedPercent(int percent) {
    if (!m_fanAvailable) {
        return fail(QStringLiteral("fan controller unavailable"));
    }
    if (percent < 0 || percent > 100) {
        return fail(QStringLiteral("percent must be between 0 and 100"));
    }
    QString err;
    if (!m_fan.applyFlatSpeed(percent, &err)) {
        return fail(err);
    }
    refreshStatusCache();
    QJsonObject extra;
    extra.insert("percent", percent);
    return ok(extra);
}

QString Daemon::SetKeyboardAll(const QString &color) {
    QString err;
    const QColor parsed(color.trimmed());
    if (!parsed.isValid()) {
        return fail(QStringLiteral("invalid color: %1 (expected #RRGGBB)").arg(color));
    }
    if (!m_kbd.setAll(parsed, &err)) {
        return fail(err);
    }
    QJsonObject extra;
    extra.insert("color", parsed.name(QColor::HexRgb));
    return ok(extra);
}

QString Daemon::SetKeyboardMap(const QString &json, bool merge) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return fail(QStringLiteral("invalid keyboard map JSON: %1").arg(parseError.errorString()));
    }
    const QJsonObject obj = doc.object();
    QMap<QString, QColor> keys;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        const QColor color(it.value().toString());
        if (!color.isValid()) {
            return fail(QStringLiteral("invalid color for key %1: %2").arg(it.key(), it.value().toString()));
        }
        keys.insert(it.key(), color);
    }
    QString err;
    if (!m_kbd.setMap(keys, merge, &err)) {
        return fail(err);
    }
    QJsonObject extra;
    extra.insert("keys", keys.size());
    extra.insert("merge", merge);
    return ok(extra);
}

QString Daemon::SetKeyboardBrightness(int percent) {
    if (percent < 0 || percent > 100) {
        return fail(QStringLiteral("brightness must be between 0 and 100"));
    }
    QString err;
    if (!m_kbd.setBrightness(percent, &err)) {
        return fail(err);
    }
    QJsonObject extra;
    extra.insert("brightness", percent);
    return ok(extra);
}

QString Daemon::KeyboardOff() {
    QString err;
    if (!m_kbd.off(&err)) {
        return fail(err);
    }
    return ok();
}

QString Daemon::profileDir() const {
    return QStringLiteral("/etc/msictl/profiles");
}

bool Daemon::validateProfileName(const QString &name, QString *error) const {
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]{1,64}$"));
    if (!re.match(name).hasMatch()) {
        if (error) {
            *error = QStringLiteral("invalid profile name (allowed: letters, digits, '_' and '-')");
        }
        return false;
    }
    return true;
}

QString Daemon::ListProfiles() {
    QDir dir(profileDir());
    QStringList names;
    if (dir.exists()) {
        const QStringList files = dir.entryList(QStringList() << QStringLiteral("*.json"), QDir::Files, QDir::Name);
        for (const QString &file : files) {
            names << file.left(file.size() - 5);
        }
    }
    QJsonObject extra;
    extra.insert("profiles", QJsonArray::fromStringList(names));
    return ok(extra);
}

QString Daemon::SaveProfile(const QString &name) {
    QString err;
    if (!validateProfileName(name, &err)) {
        return fail(err);
    }
    QDir dir(profileDir());
    if (!dir.exists() && !QDir().mkpath(profileDir())) {
        return fail(QStringLiteral("cannot create profile directory %1").arg(profileDir()));
    }

    const FanStatus st = m_fan.status();
    QJsonObject obj;
    obj.insert("version", 1);
    obj.insert("fan_mode", fanModeToString(st.fanMode));
    obj.insert("cooler_boost", st.coolerBoost);
    obj.insert("shift_mode", shiftModeToString(st.shiftMode));
    obj.insert("cpu_curve", st.cpuCurve.toJson());
    obj.insert("gpu_curve", st.gpuCurve.toJson());
    QJsonObject keyboard;
    keyboard.insert("brightness", m_kbd.brightness());
    QJsonObject keys;
    const QMap<QString, QColor> map = m_kbd.currentMap();
    for (auto it = map.begin(); it != map.end(); ++it) {
        keys.insert(it.key(), it.value().name(QColor::HexRgb));
    }
    keyboard.insert("keys", keys);
    obj.insert("keyboard", keyboard);

    const QString path = dir.filePath(name + QStringLiteral(".json"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return fail(QStringLiteral("cannot write profile %1: %2").arg(path, file.errorString()));
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    file.close();

    QJsonObject extra;
    extra.insert("profile", name);
    return ok(extra);
}

QString Daemon::LoadProfile(const QString &name) {
    QString err;
    if (!validateProfileName(name, &err)) {
        return fail(err);
    }
    const QString path = profileDir() + QLatin1Char('/') + name + QStringLiteral(".json");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("profile not found: %1").arg(name));
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return fail(QStringLiteral("invalid profile JSON: %1").arg(parseError.errorString()));
    }
    const QJsonObject obj = doc.object();

    if (m_fanAvailable) {
        QString curveError;
        const FanCurve cpu = FanCurve::fromJson(obj.value("cpu_curve").toObject(), &curveError);
        if (!curveError.isEmpty()) {
            return fail(QStringLiteral("invalid CPU curve in profile: %1").arg(curveError));
        }
        const FanCurve gpu = FanCurve::fromJson(obj.value("gpu_curve").toObject(), &curveError);
        if (!curveError.isEmpty()) {
            return fail(QStringLiteral("invalid GPU curve in profile: %1").arg(curveError));
        }
        if (!m_fan.validateCurve(cpu, true, &curveError) || !m_fan.validateCurve(gpu, false, &curveError)) {
            return fail(QStringLiteral("invalid curve in profile: %1").arg(curveError));
        }
        if (!m_fan.writeCurve(true, cpu, &curveError) || !m_fan.writeCurve(false, gpu, &curveError)) {
            return fail(curveError);
        }

        const FanMode mode = fanModeFromString(obj.value("fan_mode").toString());
        if (mode != FanMode::Unknown && !m_fan.setFanMode(mode, &curveError)) {
            return fail(curveError);
        }
        if (obj.contains("cooler_boost") &&
            !m_fan.setCoolerBoost(obj.value("cooler_boost").toBool(), &curveError)) {
            return fail(curveError);
        }
        const ShiftMode shift = shiftModeFromString(obj.value("shift_mode").toString());
        if (shift != ShiftMode::Unknown && shift != ShiftMode::Unspecified &&
            !m_fan.setShiftMode(shift, &curveError)) {
            return fail(curveError);
        }
    }

    const QJsonObject keyboard = obj.value("keyboard").toObject();
    if (keyboard.contains("brightness")) {
        const int brightness = qBound(0, keyboard.value("brightness").toInt(100), 100);
        QString kbdError;
        if (!m_kbd.setBrightness(brightness, &kbdError)) {
            return fail(kbdError);
        }
    }
    const QJsonObject keysObj = keyboard.value("keys").toObject();
    if (!keysObj.isEmpty()) {
        QMap<QString, QColor> keys;
        for (auto it = keysObj.begin(); it != keysObj.end(); ++it) {
            const QColor color(it.value().toString());
            if (color.isValid()) {
                keys.insert(it.key(), color);
            }
        }
        QString kbdError;
        if (!keys.isEmpty() && !m_kbd.setMap(keys, false, &kbdError)) {
            return fail(kbdError);
        }
    }

    QJsonObject extra;
    extra.insert("profile", name);
    return ok(extra);
}

QString Daemon::DeleteProfile(const QString &name) {
    QString err;
    if (!validateProfileName(name, &err)) {
        return fail(err);
    }
    const QString path = profileDir() + QLatin1Char('/') + name + QStringLiteral(".json");
    if (!QFile::exists(path)) {
        return fail(QStringLiteral("profile not found: %1").arg(name));
    }
    if (!QFile::remove(path)) {
        return fail(QStringLiteral("cannot remove profile %1").arg(name));
    }
    QJsonObject extra;
    extra.insert("profile", name);
    return ok(extra);
}

void Daemon::tick() {
    if (!m_fanAvailable) {
        return;
    }
    refreshStatusCache();
    const FanStatus &st = m_cachedStatus;
    const bool overTemp = (st.cpuTemp >= m_emergencyCpuTemp) || (st.gpuTemp >= m_emergencyGpuTemp);
    const bool fanStuck = (st.cpuRpm == 0 && st.cpuTemp >= 75) || (st.gpuRpm == 0 && st.gpuTemp >= 80);
    if (overTemp || fanStuck) {
        if (!m_boostForced) {
            m_boostPrevious = st.coolerBoost;
            QString err;
            if (m_fan.forceCoolerBoost(true, &err)) {
                m_boostForced = true;
                qWarning().noquote() << "msictl-daemon: emergency cooler boost enabled (cpu"
                                     << st.cpuTemp << "C, gpu" << st.gpuTemp << "C)";
            } else {
                qWarning().noquote() << "msictl-daemon: failed to enable emergency cooler boost:" << err;
            }
        }
        return;
    }
    if (m_boostForced &&
        st.cpuTemp <= (m_emergencyCpuTemp - m_restoreDelta) &&
        st.gpuTemp <= (m_emergencyGpuTemp - m_restoreDelta)) {
        QString err;
        if (m_fan.setCoolerBoost(m_boostPrevious, &err)) {
            m_boostForced = false;
            qInfo().noquote() << "msictl-daemon: emergency cooler boost restored";
        }
    }
}

void Daemon::refreshStatusCache() {
    if (!m_fanAvailable) {
        m_statusCacheValid = false;
        return;
    }
    m_cachedStatus = m_fan.status();
    m_statusCacheValid = true;
}
