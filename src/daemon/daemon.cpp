#include "daemon.h"

#include "core/dbus_contract.h"
#include "core/hotkey_listener.h"
#include "core/keyboard_presets.h"
#include "core/types.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QtDebug>

#include <pwd.h>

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
    m_hotkeyActions.clear();
    m_hotkeyActions.insert(QStringLiteral("fn_f7"), QStringLiteral("show_gui"));
    m_hotkeyActions.insert(QStringLiteral("fn_home"), QStringLiteral("next_keyboard_profile"));
    m_hotkeyActions.insert(QStringLiteral("fn_pgup_pgdn"), QStringLiteral("none"));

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

    const QJsonObject hotkeys = obj.value(QStringLiteral("hotkeys")).toObject();
    const QStringList keys = {QStringLiteral("fn_f7"), QStringLiteral("fn_home"),
                              QStringLiteral("fn_pgup_pgdn")};
    for (const QString &key : keys) {
        QString action = hotkeys.value(key).toString().trimmed().toLower();
        if (action == QStringLiteral("hardware")) {
            action = QStringLiteral("none");
        }
        if (action == QStringLiteral("show_gui") ||
            action == QStringLiteral("next_keyboard_profile") ||
            action == QStringLiteral("prev_keyboard_profile") ||
            action == QStringLiteral("none")) {
            m_hotkeyActions.insert(key, action);
        }
    }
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

    m_hotkeys = new HotkeyListener(this);
    connect(m_hotkeys, &HotkeyListener::hotkeyPressed, this, [this](const QString &key) {
        const QString result = executeHotkey(key);
        const QJsonObject obj = QJsonDocument::fromJson(result.toUtf8()).object();
        if (!obj.value(QStringLiteral("ok")).toBool()) {
            qWarning().noquote() << "msictl-daemon: hotkey" << key
                                 << "failed:" << obj.value(QStringLiteral("error")).toString();
        }
    });
    QString hotkeyError;
    if (!m_hotkeys->start(&hotkeyError)) {
        qWarning().noquote() << "msictl-daemon: hotkey listener unavailable:" << hotkeyError;
    } else {
        qInfo().noquote() << "msictl-daemon: hotkey listener active (Fn+F7 / Fn+Home)";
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
    if (m_hotkeys) {
        m_hotkeys->stop();
    }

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
    QJsonObject keyboard = m_kbd.stateJson();
    keyboard.insert(QStringLiteral("profile"), m_currentKeyboardProfile);
    root.insert("keyboard", keyboard);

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
    m_currentKeyboardProfile = QStringLiteral("custom");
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
    m_currentKeyboardProfile = QStringLiteral("custom");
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
    m_currentKeyboardProfile = QStringLiteral("custom");
    QJsonObject extra;
    extra.insert("brightness", percent);
    return ok(extra);
}

QString Daemon::KeyboardOff() {
    QString err;
    if (!m_kbd.off(&err)) {
        return fail(err);
    }
    m_currentKeyboardProfile = QStringLiteral("custom");
    return ok();
}

QString Daemon::profileDir() const {
    return QStringLiteral("/etc/msictl/profiles");
}

QString Daemon::keyboardProfileDir() const {
    return QStringLiteral("/etc/msictl/keyboard-profiles");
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
    if (!keyboard.isEmpty()) {
        m_currentKeyboardProfile = QStringLiteral("custom");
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

QStringList Daemon::keyboardProfileNames() const {
    QStringList names;
    for (const KeyboardPreset &preset : builtinKeyboardPresets()) {
        names << preset.name;
    }
    QDir dir(keyboardProfileDir());
    if (dir.exists()) {
        const QStringList files =
            dir.entryList(QStringList() << QStringLiteral("*.json"), QDir::Files, QDir::Name);
        for (const QString &file : files) {
            const QString name = file.left(file.size() - 5);
            if (!names.contains(name)) {
                names << name;
            }
        }
    }
    return names;
}

bool Daemon::applyKeyboardProfile(const QString &name, QString *error) {
    if (!m_kbd.isConnected()) {
        if (error) {
            *error = QStringLiteral("SteelSeries KLC keyboard (1038:1122) is not connected");
        }
        return false;
    }

    if (const KeyboardPreset *preset = findKeyboardPreset(name)) {
        QString kbdError;
        if (!m_kbd.setMap(preset->keys, false, &kbdError)) {
            if (error) {
                *error = kbdError;
            }
            return false;
        }
        m_currentKeyboardProfile = name;
        return true;
    }

    QString nameError;
    if (!validateProfileName(name, &nameError)) {
        if (error) {
            *error = nameError;
        }
        return false;
    }
    const QString path = keyboardProfileDir() + QLatin1Char('/') + name + QStringLiteral(".json");
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("keyboard profile not found: %1").arg(name);
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("invalid keyboard profile JSON: %1").arg(parseError.errorString());
        }
        return false;
    }
    const QJsonObject obj = doc.object();
    const QJsonObject keysObj = obj.value(QStringLiteral("keys")).toObject();
    QMap<QString, QColor> keys;
    for (auto it = keysObj.begin(); it != keysObj.end(); ++it) {
        const QColor color(it.value().toString());
        if (!color.isValid()) {
            if (error) {
                *error = QStringLiteral("invalid color for key %1 in keyboard profile: %2")
                             .arg(it.key(), it.value().toString());
            }
            return false;
        }
        keys.insert(it.key(), color);
    }
    if (keys.isEmpty()) {
        if (error) {
            *error = QStringLiteral("keyboard profile is empty: %1").arg(name);
        }
        return false;
    }

    QString kbdError;
    if (obj.contains(QStringLiteral("brightness"))) {
        const int brightness = qBound(0, obj.value(QStringLiteral("brightness")).toInt(m_kbd.brightness()), 100);
        if (!m_kbd.setBrightness(brightness, &kbdError)) {
            if (error) {
                *error = kbdError;
            }
            return false;
        }
    }
    if (!m_kbd.setMap(keys, false, &kbdError)) {
        if (error) {
            *error = kbdError;
        }
        return false;
    }
    m_currentKeyboardProfile = name;
    return true;
}

QString Daemon::ListKeyboardProfiles() {
    QStringList builtin;
    for (const KeyboardPreset &preset : builtinKeyboardPresets()) {
        builtin << preset.name;
    }
    QStringList saved;
    QDir dir(keyboardProfileDir());
    if (dir.exists()) {
        const QStringList files =
            dir.entryList(QStringList() << QStringLiteral("*.json"), QDir::Files, QDir::Name);
        for (const QString &file : files) {
            const QString name = file.left(file.size() - 5);
            if (!builtin.contains(name) && !saved.contains(name)) {
                saved << name;
            }
        }
    }
    QStringList all = builtin;
    all << saved;

    QJsonObject extra;
    extra.insert(QStringLiteral("current"), m_currentKeyboardProfile);
    extra.insert(QStringLiteral("profiles"), QJsonArray::fromStringList(all));
    extra.insert(QStringLiteral("builtin"), QJsonArray::fromStringList(builtin));
    extra.insert(QStringLiteral("saved"), QJsonArray::fromStringList(saved));
    return ok(extra);
}

QString Daemon::SaveKeyboardProfile(const QString &name) {
    QString err;
    if (!validateProfileName(name, &err)) {
        return fail(err);
    }
    if (findKeyboardPreset(name)) {
        return fail(QStringLiteral("cannot override built-in keyboard profile name: %1").arg(name));
    }
    if (!m_kbd.isConnected()) {
        return fail(QStringLiteral("SteelSeries KLC keyboard (1038:1122) is not connected"));
    }
    const QMap<QString, QColor> map = m_kbd.currentMap();
    if (map.isEmpty()) {
        return fail(QStringLiteral("no keyboard colors are currently set; apply a color or map first"));
    }
    QDir dir(keyboardProfileDir());
    if (!dir.exists() && !QDir().mkpath(keyboardProfileDir())) {
        return fail(QStringLiteral("cannot create keyboard profile directory %1").arg(keyboardProfileDir()));
    }

    QJsonObject keysObj;
    for (auto it = map.begin(); it != map.end(); ++it) {
        keysObj.insert(it.key(), it.value().name(QColor::HexRgb));
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("version"), 1);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("brightness"), m_kbd.brightness());
    obj.insert(QStringLiteral("keys"), keysObj);

    const QString path = dir.filePath(name + QStringLiteral(".json"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return fail(QStringLiteral("cannot write keyboard profile %1: %2").arg(path, file.errorString()));
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    file.close();
    m_currentKeyboardProfile = name;

    QJsonObject extra;
    extra.insert(QStringLiteral("profile"), name);
    return ok(extra);
}

QString Daemon::LoadKeyboardProfile(const QString &name) {
    QString err;
    if (!validateProfileName(name, &err)) {
        return fail(err);
    }
    if (!applyKeyboardProfile(name, &err)) {
        return fail(err);
    }
    QJsonObject extra;
    extra.insert(QStringLiteral("profile"), name);
    return ok(extra);
}

QString Daemon::DeleteKeyboardProfile(const QString &name) {
    QString err;
    if (!validateProfileName(name, &err)) {
        return fail(err);
    }
    if (findKeyboardPreset(name)) {
        return fail(QStringLiteral("cannot delete built-in keyboard profile: %1").arg(name));
    }
    const QString path = keyboardProfileDir() + QLatin1Char('/') + name + QStringLiteral(".json");
    if (!QFile::exists(path)) {
        return fail(QStringLiteral("keyboard profile not found: %1").arg(name));
    }
    if (!QFile::remove(path)) {
        return fail(QStringLiteral("cannot remove keyboard profile %1").arg(name));
    }
    if (m_currentKeyboardProfile == name) {
        m_currentKeyboardProfile = QStringLiteral("custom");
    }
    QJsonObject extra;
    extra.insert(QStringLiteral("profile"), name);
    return ok(extra);
}

QString Daemon::CycleKeyboardProfile(int delta) {
    const QStringList names = keyboardProfileNames();
    if (names.isEmpty()) {
        return fail(QStringLiteral("no keyboard profiles available"));
    }
    const int step = delta >= 0 ? 1 : -1;
    int index = names.indexOf(m_currentKeyboardProfile);
    if (index < 0) {
        index = step > 0 ? -1 : 0;
    }
    const int next = (index + step + names.size()) % names.size();
    QString err;
    if (!applyKeyboardProfile(names.at(next), &err)) {
        return fail(err);
    }
    QJsonObject extra;
    extra.insert(QStringLiteral("profile"), names.at(next));
    return ok(extra);
}

bool Daemon::showGui(QString *error) {
    QDir runUser(QStringLiteral("/run/user"));
    const QStringList userDirs = runUser.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    QList<uid_t> uids;
    for (const QString &dir : userDirs) {
        bool okId = false;
        const uid_t uid = static_cast<uid_t>(dir.toUInt(&okId));
        if (okId && QFile::exists(QStringLiteral("/run/user/%1/bus").arg(uid))) {
            uids << uid;
        }
    }

    // First try the user's session bus (D-Bus activation starts msictl-gui if needed).
    for (uid_t uid : uids) {
        const QString busPath = QStringLiteral("/run/user/%1/bus").arg(uid);
        const QString connName = QStringLiteral("msictl-user-bus-%1").arg(uid);
        QDBusConnection bus =
            QDBusConnection::connectToBus(QStringLiteral("unix:path=%1").arg(busPath), connName);
        if (!bus.isConnected()) {
            QDBusConnection::disconnectFromBus(connName);
            continue;
        }
        const QDBusMessage message =
            QDBusMessage::createMethodCall(QStringLiteral("org.msictl.Gui"),
                                           QStringLiteral("/org/msictl/Gui"),
                                           QStringLiteral("org.msictl.Gui"),
                                           QStringLiteral("Show"));
        const QDBusMessage reply = bus.call(message, QDBus::Block, 3000);
        const bool succeeded = reply.type() != QDBusMessage::ErrorMessage;
        QDBusConnection::disconnectFromBus(connName);
        if (succeeded) {
            return true;
        }
    }

    // Fallback: start the GUI directly as the logged-in user with a Wayland environment.
    QString guiPath = QCoreApplication::applicationDirPath() + QStringLiteral("/msictl-gui");
    if (!QFileInfo::exists(guiPath) || !QFileInfo(guiPath).isExecutable()) {
        guiPath = QStandardPaths::findExecutable(QStringLiteral("msictl-gui"));
    }
    QString runuser = QStandardPaths::findExecutable(QStringLiteral("runuser"));
    if (runuser.isEmpty()) {
        runuser = QStringLiteral("/usr/bin/runuser");
    }
    if (!guiPath.isEmpty() && QFileInfo::exists(runuser)) {
        for (uid_t uid : uids) {
            const struct passwd *pw = ::getpwuid(uid);
            if (!pw || !pw->pw_name) {
                continue;
            }
            const QString runtimeDir = QStringLiteral("/run/user/%1").arg(uid);
            QString waylandDisplay;
            QDir dir(runtimeDir);
            const QFileInfoList entries =
                dir.entryInfoList(QStringList() << QStringLiteral("wayland-*"),
                                  QDir::Files | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
            for (const QFileInfo &entry : entries) {
                if (entry.fileName().endsWith(QStringLiteral(".lock"))) {
                    continue;
                }
                waylandDisplay = entry.fileName();
                break;
            }
            QStringList envs;
            envs << QStringLiteral("XDG_RUNTIME_DIR=%1").arg(runtimeDir);
            envs << QStringLiteral("DBUS_SESSION_BUS_ADDRESS=unix:path=%1/bus").arg(runtimeDir);
            if (!waylandDisplay.isEmpty()) {
                envs << QStringLiteral("WAYLAND_DISPLAY=%1").arg(waylandDisplay);
                envs << QStringLiteral("QT_QPA_PLATFORM=wayland");
            } else {
                envs << QStringLiteral("DISPLAY=:0");
            }
            QStringList args;
            args << QStringLiteral("-u") << QString::fromLocal8Bit(pw->pw_name) << QStringLiteral("--")
                 << QStringLiteral("env") << envs << guiPath;
            qint64 pid = 0;
            if (QProcess::startDetached(runuser, args, QString(), &pid)) {
                return true;
            }
        }
    }

    if (error) {
        *error = QStringLiteral("could not find an active graphical user session to launch msictl-gui");
    }
    return false;
}

QString Daemon::executeHotkey(const QString &key) {
    const QString action = m_hotkeyActions.value(key, QStringLiteral("none"));
    if (action == QStringLiteral("show_gui")) {
        QString err;
        if (!showGui(&err)) {
            return fail(err);
        }
        QJsonObject extra;
        extra.insert(QStringLiteral("action"), key);
        extra.insert(QStringLiteral("configured"), action);
        return ok(extra);
    }
    if (action == QStringLiteral("next_keyboard_profile") ||
        action == QStringLiteral("prev_keyboard_profile")) {
        const int delta = action == QStringLiteral("next_keyboard_profile") ? 1 : -1;
        const QString result = CycleKeyboardProfile(delta);
        QJsonObject extra = QJsonDocument::fromJson(result.toUtf8()).object();
        if (!extra.value(QStringLiteral("ok")).toBool()) {
            return result;
        }
        extra.remove(QStringLiteral("ok"));
        extra.insert(QStringLiteral("action"), key);
        extra.insert(QStringLiteral("configured"), action);
        return ok(extra);
    }
    QJsonObject extra;
    extra.insert(QStringLiteral("action"), key);
    extra.insert(QStringLiteral("configured"), action);
    return ok(extra);
}

QString Daemon::TriggerHotkey(const QString &action) {
    QString normalized = action.trimmed().toLower();
    normalized.replace(QLatin1Char('-'), QLatin1Char('_'));
    QString key;
    if (normalized == QStringLiteral("fn_f7")) {
        key = QStringLiteral("fn_f7");
    } else if (normalized == QStringLiteral("fn_home")) {
        key = QStringLiteral("fn_home");
    } else if (normalized == QStringLiteral("fn_pgup_pgdn") ||
               normalized == QStringLiteral("fn_pgup") ||
               normalized == QStringLiteral("fn_pgdn")) {
        key = QStringLiteral("fn_pgup_pgdn");
    } else {
        return fail(QStringLiteral("unknown hotkey: %1 (expected fn_f7, fn_home or fn_pgup_pgdn)").arg(action));
    }
    return executeHotkey(key);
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
