#include "core/dbus_contract.h"
#include "core/types.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QTime>
#include <QTimer>
#include <QVariant>

#include <cmath>
#include <csignal>
#include <cstdio>
#include <optional>

#ifndef MSICTL_VERSION
#define MSICTL_VERSION "0.1.0"
#endif

namespace {

volatile sig_atomic_t g_interrupted = 0;

void handleSignal(int)
{
    g_interrupted = 1;
}

void writeOut(const QString &s)
{
    const QByteArray b = s.toUtf8();
    std::fwrite(b.constData(), 1, static_cast<size_t>(b.size()), stdout);
    std::fputc('\n', stdout);
}

void flushOut()
{
    std::fflush(stdout);
}

void writeErr(const QString &s)
{
    const QByteArray b = s.toUtf8();
    std::fwrite(b.constData(), 1, static_cast<size_t>(b.size()), stderr);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

QString usageText()
{
    return QStringLiteral(
        "Usage: msictl [--json|-j] <command> [options]\n"
        "\n"
        "Global options:\n"
        "  -j, --json          Output compact JSON\n"
        "  -h, --help          Show this help\n"
        "      help            Alias for --help\n"
        "      --version       Show version\n"
        "\n"
        "Commands:\n"
        "  status\n"
        "  monitor [--interval N]                     Poll status every N seconds (default 1)\n"
        "  fan mode <auto|silent|advanced>\n"
        "  fan boost <on|off>\n"
        "  fan curve get\n"
        "  fan curve set --cpu \"t1,t2,t3,t4,t5,t6;s1,s2,s3,s4,s5,s6,s7\"\n"
        "                --gpu \"...\" [--no-apply]\n"
        "  fan curve apply <silent|balanced|performance|max>\n"
        "  fan speed <percent>\n"
        "  shift <eco|comfort|sport|turbo>\n"
        "  kbd color <#rrggbb|off>\n"
        "  kbd brightness <0-100>\n"
        "  kbd off\n"
        "  kbd apply <file.json>\n"
        "  kbd map \"A=#ff0000,W=#00ff00\"\n"
        "  profile list\n"
        "  profile save <name>\n"
        "  profile load <name>\n"
        "  profile delete <name>\n"
        "\n"
        "Examples:\n"
        "  msictl status\n"
        "  msictl --json status\n"
        "  msictl monitor --interval 2\n"
        "  msictl fan mode auto\n"
        "  msictl fan boost on\n"
        "  msictl fan curve get\n"
        "  msictl fan curve set --cpu \"55,64,70,76,82,88;45,50,60,75,75,75,75\" \\\n"
        "                       --gpu \"55,64,70,76,82,88;45,50,60,75,75,75,75\"\n"
        "  msictl fan curve set --cpu \"...\" --gpu \"...\" --no-apply\n"
        "  msictl fan curve apply balanced\n"
        "  msictl fan speed 60\n"
        "  msictl shift turbo\n"
        "  msictl kbd color \"#ff0000\"\n"
        "  msictl kbd color off\n"
        "  msictl kbd brightness 50\n"
        "  msictl kbd off\n"
        "  msictl kbd apply colors.json\n"
        "  msictl kbd map \"A=#ff0000,W=#00ff00\"\n"
        "  msictl profile list\n"
        "  msictl profile save gaming\n"
        "  msictl profile load gaming\n"
        "  msictl profile delete gaming\n"
        "\n"
        "Exit status:\n"
        "  0  success\n"
        "  1  daemon unavailable or operation failed\n"
        "  2  invalid usage or argument\n"
        "\n"
        "See also: man msictl\n");
}

QString helpText()
{
    return QStringLiteral("msictl %1 - MSI GS65 control CLI\n\n%2").arg(
        QString::fromLatin1(MSICTL_VERSION), usageText());
}

int usageError(const QString &message)
{
    writeErr(QStringLiteral("msictl: %1\n\n%2").arg(message, usageText()));
    return 2;
}

QString compactJson(const QJsonObject &obj)
{
    return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

QString compactJson(const QJsonValue &value)
{
    if (value.isObject())
        return compactJson(value.toObject());
    if (value.isArray()) {
        return QString::fromUtf8(
            QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact));
    }
    return QString();
}

std::optional<QJsonObject> callDaemon(const QString &method,
                                      const QVariantList &args)
{
    QDBusConnection conn = QDBusConnection::systemBus();
    if (!conn.isConnected()) {
        writeErr(QStringLiteral(
            "msictl-daemon is not running (systemctl start msictl-daemon)"));
        return std::nullopt;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QString::fromLatin1(msictl::DBusService),
        QString::fromLatin1(msictl::DBusPath),
        QString::fromLatin1(msictl::DBusInterface), method);
    msg.setArguments(args);

    const QDBusMessage reply = conn.call(msg, QDBus::Block, 5000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        const QDBusError err(reply);
        if (err.type() == QDBusError::ServiceUnknown
            || err.name().contains(QLatin1String("ServiceUnknown"))) {
            writeErr(QStringLiteral(
                "msictl-daemon is not running (systemctl start msictl-daemon)"));
        } else if (err.type() == QDBusError::NoReply
                   || err.type() == QDBusError::Timeout
                   || err.type() == QDBusError::TimedOut) {
            writeErr(QStringLiteral("msictl-daemon did not respond: %1")
                         .arg(err.message()));
        } else {
            writeErr(QStringLiteral("D-Bus error (%1): %2")
                         .arg(err.name(), err.message()));
        }
        return std::nullopt;
    }
    if (reply.type() != QDBusMessage::ReplyMessage) {
        writeErr(QStringLiteral("unexpected D-Bus reply from msictl-daemon"));
        return std::nullopt;
    }

    const QList<QVariant> replyArgs = reply.arguments();
    if (replyArgs.isEmpty()) {
        writeErr(QStringLiteral("empty reply from msictl-daemon"));
        return std::nullopt;
    }

    const QString jsonText = replyArgs.first().toString();
    QJsonParseError parseError{};
    const QJsonDocument doc =
        QJsonDocument::fromJson(jsonText.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        writeErr(QStringLiteral("invalid JSON reply from msictl-daemon: %1")
                     .arg(parseError.errorString()));
        return std::nullopt;
    }

    const QJsonObject obj = doc.object();
    if (!obj.value(QStringLiteral("ok")).toBool(false)) {
        QString error = obj.value(QStringLiteral("error")).toString();
        if (error.isEmpty())
            error = QStringLiteral("request failed");
        writeErr(error);
        return std::nullopt;
    }
    return obj;
}

int simpleCall(const QString &method, const QVariantList &args,
               const QString &okMessage, bool jsonOut)
{
    const auto result = callDaemon(method, args);
    if (!result)
        return 1;
    if (jsonOut)
        writeOut(compactJson(*result));
    else
        writeOut(okMessage.isEmpty() ? QStringLiteral("ok") : okMessage);
    return 0;
}

// ---------- JSON field extraction helpers ----------

QJsonValue pick(const QJsonObject &obj, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        const auto it = obj.constFind(QString::fromLatin1(key));
        if (it != obj.constEnd() && !it->isUndefined() && !it->isNull())
            return *it;
    }
    return QJsonValue();
}

bool hasValue(const QJsonValue &v)
{
    return !v.isUndefined() && !v.isNull();
}

QString numberString(const QJsonValue &v)
{
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (d == static_cast<double>(static_cast<qint64>(d)))
            return QString::number(static_cast<qint64>(d));
        return QString::number(d);
    }
    if (v.isString())
        return v.toString();
    if (v.isBool())
        return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    return QStringLiteral("?");
}

QString valueString(const QJsonValue &v, const QString &fallback = QStringLiteral("N/A"))
{
    if (!hasValue(v))
        return fallback;
    if (v.isString() && v.toString().isEmpty())
        return fallback;
    return numberString(v);
}

QString jsonValueDisplay(const QJsonValue &v)
{
    if (v.isObject())
        return compactJson(v.toObject());
    if (v.isArray())
        return compactJson(v);
    if (v.isString())
        return v.toString();
    if (v.isBool())
        return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (v.isDouble())
        return numberString(v);
    return QStringLiteral("null");
}

QJsonObject findCurve(const QJsonObject &obj, bool isCpu)
{
    const QJsonValue direct =
        pick(obj, isCpu ? std::initializer_list<const char *>{"cpuCurve", "cpu_curve"}
                        : std::initializer_list<const char *>{"gpuCurve", "gpu_curve"});
    if (direct.isObject())
        return direct.toObject();

    for (const char *container : {"curves", "fanCurves", "fanCurve", "fan_curve"}) {
        const QJsonObject c = obj.value(QString::fromLatin1(container)).toObject();
        if (c.isEmpty())
            continue;
        const QJsonObject sub =
            c.value(isCpu ? QStringLiteral("cpu") : QStringLiteral("gpu")).toObject();
        if (!sub.isEmpty())
            return sub;
    }

    const QJsonObject dev =
        obj.value(isCpu ? QStringLiteral("cpu") : QStringLiteral("gpu")).toObject();
    if (dev.contains(QStringLiteral("temps")) || dev.contains(QStringLiteral("speeds")))
        return dev;
    if (dev.value(QStringLiteral("curve")).isObject())
        return dev.value(QStringLiteral("curve")).toObject();

    return {};
}

QString formatCurve(const QJsonObject &curve)
{
    if (curve.isEmpty())
        return QStringLiteral("N/A");
    const QJsonArray temps = curve.value(QStringLiteral("temps")).toArray();
    const QJsonArray speeds = curve.value(QStringLiteral("speeds")).toArray();
    if (temps.isEmpty() && speeds.isEmpty())
        return QStringLiteral("N/A");

    QStringList t;
    for (const QJsonValue &v : temps)
        t << numberString(v);
    QStringList s;
    for (const QJsonValue &v : speeds)
        s << numberString(v);
    return t.join(QLatin1Char(',')) + QLatin1Char(';') + s.join(QLatin1Char(','));
}

struct StatusInfo {
    QString firmware;
    QString cpuTemp;
    QString gpuTemp;
    QString cpuRpm;
    QString gpuRpm;
    QString fanMode;
    QString shiftMode;
    QString coolerBoost;
    QString cpuCurve;
    QString gpuCurve;
    QString keyboard;
    bool hasSafety = false;
    QString safety;
};

StatusInfo parseStatus(const QJsonObject &obj)
{
    StatusInfo info;

    info.firmware = valueString(
        pick(obj, {"firmware", "firmwareVersion", "fwVersion", "ecFirmware"}));

    const QJsonObject cpuObj = obj.value(QStringLiteral("cpu")).toObject();
    const QJsonObject gpuObj = obj.value(QStringLiteral("gpu")).toObject();

    QJsonValue v = pick(obj, {"cpuTemp", "cpu_temp", "cpuTemperature"});
    if (!hasValue(v))
        v = pick(cpuObj, {"temp", "temperature", "tempC", "celsius"});
    info.cpuTemp = valueString(v);

    v = pick(obj, {"gpuTemp", "gpu_temp", "gpuTemperature"});
    if (!hasValue(v))
        v = pick(gpuObj, {"temp", "temperature", "tempC", "celsius"});
    info.gpuTemp = valueString(v);

    v = pick(obj, {"cpuRpm", "cpu_rpm", "cpuFanRpm"});
    if (!hasValue(v))
        v = pick(cpuObj, {"rpm", "fanRpm", "fan_rpm", "speed"});
    info.cpuRpm = valueString(v);

    v = pick(obj, {"gpuRpm", "gpu_rpm", "gpuFanRpm"});
    if (!hasValue(v))
        v = pick(gpuObj, {"rpm", "fanRpm", "fan_rpm", "speed"});
    info.gpuRpm = valueString(v);

    v = pick(obj, {"fanMode", "fan_mode"});
    if (!hasValue(v)) {
        const QJsonObject fanObj = obj.value(QStringLiteral("fan")).toObject();
        v = pick(fanObj, {"mode", "fanMode"});
    }
    info.fanMode = valueString(v, QStringLiteral("unknown"));

    v = pick(obj, {"shiftMode", "shift_mode"});
    if (!hasValue(v)) {
        const QJsonObject shiftObj = obj.value(QStringLiteral("shift")).toObject();
        v = pick(shiftObj, {"mode", "shiftMode"});
    }
    info.shiftMode = valueString(v, QStringLiteral("unknown"));

    v = pick(obj, {"coolerBoost", "cooler_boost", "coolerBoostOn"});
    if (!hasValue(v)) {
        const QJsonObject fanObj = obj.value(QStringLiteral("fan")).toObject();
        v = pick(fanObj, {"coolerBoost", "boost"});
    }
    if (!hasValue(v)) {
        info.coolerBoost = QStringLiteral("unknown");
    } else if (v.isBool()) {
        info.coolerBoost = v.toBool() ? QStringLiteral("on") : QStringLiteral("off");
    } else {
        info.coolerBoost = numberString(v);
    }

    info.cpuCurve = formatCurve(findCurve(obj, true));
    info.gpuCurve = formatCurve(findCurve(obj, false));

    const QJsonObject kbdObj =
        pick(obj, {"keyboard", "kbd"}).toObject();
    QJsonValue conn = pick(kbdObj, {"connected", "isConnected", "available"});
    if (!hasValue(conn))
        conn = pick(obj, {"keyboardConnected", "kbdConnected", "keyboard_connected"});
    QString connText = QStringLiteral("unknown");
    if (conn.isBool())
        connText = conn.toBool() ? QStringLiteral("connected")
                                 : QStringLiteral("disconnected");
    else if (hasValue(conn))
        connText = valueString(conn, QStringLiteral("unknown"));

    QJsonValue bright = pick(kbdObj, {"brightness"});
    if (!hasValue(bright))
        bright = pick(obj, {"keyboardBrightness", "kbdBrightness", "keyboard_brightness"});
    QString brightText = hasValue(bright)
        ? QStringLiteral("%1%").arg(numberString(bright))
        : QStringLiteral("unknown");

    QJsonValue keysVal = pick(kbdObj, {"keysSet", "keysCount", "keyCount", "keyCountSet"});
    if (!hasValue(keysVal))
        keysVal = pick(obj, {"keyboardKeysSet", "keyboardKeysCount", "keysSet"});
    int keyCount = -1;
    if (keysVal.isDouble()) {
        keyCount = keysVal.toInt();
    } else if (keysVal.isObject()) {
        keyCount = keysVal.toObject().size();
    } else if (keysVal.isArray()) {
        keyCount = keysVal.toArray().size();
    } else if (kbdObj.contains(QStringLiteral("keys"))) {
        const QJsonValue kv = kbdObj.value(QStringLiteral("keys"));
        if (kv.isObject())
            keyCount = kv.toObject().size();
        else if (kv.isArray())
            keyCount = kv.toArray().size();
    } else if (kbdObj.contains(QStringLiteral("map"))) {
        const QJsonValue mv = kbdObj.value(QStringLiteral("map"));
        if (mv.isObject())
            keyCount = mv.toObject().size();
    }
    const QString keysText = keyCount >= 0
        ? QString::number(keyCount)
        : QStringLiteral("unknown");

    info.keyboard = QStringLiteral("%1, brightness %2, keys set %3")
                        .arg(connText, brightText, keysText);

    const auto safetyIt = obj.constFind(QStringLiteral("safety"));
    if (safetyIt != obj.constEnd() && !safetyIt->isUndefined() && !safetyIt->isNull()) {
        info.hasSafety = true;
        if (safetyIt->isObject()) {
            QStringList parts;
            const QJsonObject so = safetyIt->toObject();
            for (auto it = so.constBegin(); it != so.constEnd(); ++it) {
                parts << QStringLiteral("%1=%2")
                             .arg(it.key(), jsonValueDisplay(it.value()));
            }
            info.safety = parts.isEmpty() ? QStringLiteral("{}") : parts.join(QStringLiteral(", "));
        } else {
            info.safety = jsonValueDisplay(*safetyIt);
        }
    }

    return info;
}

bool isHexColor(const QString &s)
{
    static const QRegularExpression re(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return re.match(s).hasMatch();
}

bool parsePercent(const QString &s, int *out)
{
    bool ok = false;
    const int value = s.toInt(&ok);
    if (!ok || value < 0 || value > 100)
        return false;
    *out = value;
    return true;
}

// ---------- commands ----------

int cmdStatus(bool jsonOut)
{
    const auto result = callDaemon(QStringLiteral("Status"), {});
    if (!result)
        return 1;
    if (jsonOut) {
        writeOut(compactJson(*result));
        return 0;
    }

    const StatusInfo info = parseStatus(*result);
    writeOut(QStringLiteral("Firmware:      %1").arg(info.firmware));
    writeOut(QStringLiteral("CPU:           %1°C, %2 RPM").arg(info.cpuTemp, info.cpuRpm));
    writeOut(QStringLiteral("GPU:           %1°C, %2 RPM").arg(info.gpuTemp, info.gpuRpm));
    writeOut(QStringLiteral("Fan mode:      %1").arg(info.fanMode));
    writeOut(QStringLiteral("Shift mode:    %1").arg(info.shiftMode));
    writeOut(QStringLiteral("Cooler boost:  %1").arg(info.coolerBoost));
    writeOut(QStringLiteral("CPU curve:     %1").arg(info.cpuCurve));
    writeOut(QStringLiteral("GPU curve:     %1").arg(info.gpuCurve));
    writeOut(QStringLiteral("Keyboard:      %1").arg(info.keyboard));
    if (info.hasSafety)
        writeOut(QStringLiteral("Safety:        %1").arg(info.safety));
    return 0;
}

int cmdMonitor(const QStringList &args, bool jsonOut)
{
    double intervalSec = 1.0;
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QLatin1String("--interval")) {
            if (i + 1 >= args.size())
                return usageError(QStringLiteral("missing value for --interval"));
            const QString val = args.at(++i);
            bool ok = false;
            const double v = val.toDouble(&ok);
            if (!ok || !std::isfinite(v) || v <= 0.0)
                return usageError(QStringLiteral("invalid --interval value: %1").arg(val));
            intervalSec = v;
        } else if (a.startsWith(QLatin1String("--interval="))) {
            const QString val = a.mid(11);
            bool ok = false;
            const double v = val.toDouble(&ok);
            if (!ok || !std::isfinite(v) || v <= 0.0)
                return usageError(QStringLiteral("invalid --interval value: %1").arg(val));
            intervalSec = v;
        } else {
            return usageError(QStringLiteral("unknown monitor option: %1").arg(a));
        }
    }

    struct sigaction sa {};
    sa.sa_handler = handleSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);

    auto sample = [jsonOut]() -> bool {
        const auto result = callDaemon(QStringLiteral("Status"), {});
        if (!result)
            return false;
        if (jsonOut) {
            writeOut(compactJson(*result));
        } else {
            const StatusInfo info = parseStatus(*result);
            writeOut(QStringLiteral("%1  %2°C  %3 RPM  %4°C  %5 RPM  %6  %7")
                         .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")),
                              info.cpuTemp, info.cpuRpm, info.gpuTemp, info.gpuRpm,
                              info.fanMode, info.coolerBoost));
        }
        flushOut();
        return true;
    };

    if (!sample())
        return g_interrupted ? 0 : 1;

    if (g_interrupted)
        return 0;

    QTimer sampleTimer;
    const double intervalMs = intervalSec * 1000.0;
    const int timerMs = intervalMs >= 2147483647.0
        ? 2147483647
        : qMax(1, qRound(intervalMs));
    sampleTimer.setInterval(timerMs);
    QObject::connect(&sampleTimer, &QTimer::timeout, [&sample]() {
        if (g_interrupted) {
            QCoreApplication::quit();
            return;
        }
        if (!sample())
            QCoreApplication::exit(1);
    });
    sampleTimer.start();

    QTimer watchTimer;
    watchTimer.setInterval(50);
    QObject::connect(&watchTimer, &QTimer::timeout, []() {
        if (g_interrupted)
            QCoreApplication::quit();
    });
    watchTimer.start();

    return QCoreApplication::exec();
}

int cmdFanMode(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl fan mode <auto|silent|advanced>"));
    const QString mode = args.at(0);
    if (mode != QLatin1String("auto") && mode != QLatin1String("silent")
        && mode != QLatin1String("advanced")) {
        return usageError(QStringLiteral("invalid fan mode: %1").arg(mode));
    }
    return simpleCall(QStringLiteral("SetFanMode"), {mode},
                      QStringLiteral("ok: fan mode set to %1").arg(mode), jsonOut);
}

int cmdFanBoost(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl fan boost <on|off>"));
    const QString arg = args.at(0);
    if (arg != QLatin1String("on") && arg != QLatin1String("off"))
        return usageError(QStringLiteral("invalid fan boost value: %1").arg(arg));
    const bool on = (arg == QLatin1String("on"));
    return simpleCall(QStringLiteral("SetCoolerBoost"), {QVariant(on)},
                      QStringLiteral("ok: cooler boost %1").arg(arg), jsonOut);
}

int cmdFanCurveGet(bool jsonOut)
{
    const auto result = callDaemon(QStringLiteral("GetFanCurve"), {});
    if (!result)
        return 1;
    if (jsonOut) {
        writeOut(compactJson(*result));
        return 0;
    }
    writeOut(QStringLiteral("CPU curve: %1").arg(formatCurve(findCurve(*result, true))));
    writeOut(QStringLiteral("GPU curve: %1").arg(formatCurve(findCurve(*result, false))));
    return 0;
}

int cmdFanCurveSet(const QStringList &args, bool jsonOut)
{
    QString cpuSpec, gpuSpec;
    bool haveCpu = false, haveGpu = false;
    bool noApply = false;

    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QLatin1String("--cpu")) {
            if (i + 1 >= args.size())
                return usageError(QStringLiteral("missing value for --cpu"));
            cpuSpec = args.at(++i);
            haveCpu = true;
        } else if (a.startsWith(QLatin1String("--cpu="))) {
            cpuSpec = a.mid(6);
            haveCpu = true;
        } else if (a == QLatin1String("--gpu")) {
            if (i + 1 >= args.size())
                return usageError(QStringLiteral("missing value for --gpu"));
            gpuSpec = args.at(++i);
            haveGpu = true;
        } else if (a.startsWith(QLatin1String("--gpu="))) {
            gpuSpec = a.mid(6);
            haveGpu = true;
        } else if (a == QLatin1String("--no-apply")) {
            noApply = true;
        } else {
            return usageError(QStringLiteral("unknown option for fan curve set: %1").arg(a));
        }
    }

    if (!haveCpu || !haveGpu)
        return usageError(QStringLiteral("fan curve set requires --cpu and --gpu"));

    QString error;
    const msictl::FanCurve cpu = msictl::FanCurve::fromCompact(cpuSpec, &error);
    if (!error.isEmpty() || !cpu.isValid()) {
        return usageError(QStringLiteral("invalid CPU curve: %1")
                              .arg(error.isEmpty() ? QStringLiteral("validation failed") : error));
    }
    error.clear();
    const msictl::FanCurve gpu = msictl::FanCurve::fromCompact(gpuSpec, &error);
    if (!error.isEmpty() || !gpu.isValid()) {
        return usageError(QStringLiteral("invalid GPU curve: %1")
                              .arg(error.isEmpty() ? QStringLiteral("validation failed") : error));
    }

    const QString cpuJson = compactJson(cpu.toJson());
    const QString gpuJson = compactJson(gpu.toJson());
    return simpleCall(QStringLiteral("SetFanCurve"),
                      {cpuJson, gpuJson, QVariant(!noApply)},
                      noApply ? QStringLiteral("ok: fan curve saved (not applied)")
                              : QStringLiteral("ok: fan curve applied"),
                      jsonOut);
}

int cmdFanCurveApply(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1) {
        return usageError(
            QStringLiteral("usage: msictl fan curve apply <silent|balanced|performance|max>"));
    }
    const QString name = args.at(0);
    if (name != QLatin1String("silent") && name != QLatin1String("balanced")
        && name != QLatin1String("performance") && name != QLatin1String("max")) {
        return usageError(QStringLiteral("invalid fan curve preset: %1").arg(name));
    }

    const msictl::FanCurve cpu = msictl::FanCurve::preset(name, true);
    const msictl::FanCurve gpu = msictl::FanCurve::preset(name, false);
    if (!cpu.isValid() || !gpu.isValid()) {
        writeErr(QStringLiteral("failed to build fan curve preset: %1").arg(name));
        return 1;
    }

    return simpleCall(QStringLiteral("SetFanCurve"),
                      {compactJson(cpu.toJson()), compactJson(gpu.toJson()), QVariant(true)},
                      QStringLiteral("ok: fan curve preset applied: %1").arg(name), jsonOut);
}

int cmdFanSpeed(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl fan speed <percent>"));
    int percent = 0;
    if (!parsePercent(args.at(0), &percent))
        return usageError(QStringLiteral("invalid fan speed percent: %1").arg(args.at(0)));
    return simpleCall(QStringLiteral("SetFanSpeedPercent"), {QVariant(percent)},
                      QStringLiteral("ok: fan speed set to %1%").arg(percent), jsonOut);
}

int cmdShift(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl shift <eco|comfort|sport|turbo>"));
    const QString mode = args.at(0);
    if (mode != QLatin1String("eco") && mode != QLatin1String("comfort")
        && mode != QLatin1String("sport") && mode != QLatin1String("turbo")) {
        return usageError(QStringLiteral("invalid shift mode: %1").arg(mode));
    }
    return simpleCall(QStringLiteral("SetShiftMode"), {mode},
                      QStringLiteral("ok: shift mode set to %1").arg(mode), jsonOut);
}

int cmdKbdColor(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl kbd color <#rrggbb|off>"));
    const QString color = args.at(0);
    if (color.compare(QLatin1String("off"), Qt::CaseInsensitive) == 0)
        return simpleCall(QStringLiteral("KeyboardOff"), {},
                          QStringLiteral("ok: keyboard off"), jsonOut);
    if (!isHexColor(color))
        return usageError(QStringLiteral("invalid keyboard color: %1").arg(color));
    return simpleCall(QStringLiteral("SetKeyboardAll"), {color},
                      QStringLiteral("ok: keyboard color set to %1").arg(color), jsonOut);
}

int cmdKbdBrightness(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl kbd brightness <0-100>"));
    int percent = 0;
    if (!parsePercent(args.at(0), &percent))
        return usageError(QStringLiteral("invalid keyboard brightness: %1").arg(args.at(0)));
    return simpleCall(QStringLiteral("SetKeyboardBrightness"), {QVariant(percent)},
                      QStringLiteral("ok: keyboard brightness set to %1%").arg(percent),
                      jsonOut);
}

int cmdKbdOff(const QStringList &args, bool jsonOut)
{
    if (!args.isEmpty())
        return usageError(QStringLiteral("usage: msictl kbd off"));
    return simpleCall(QStringLiteral("KeyboardOff"), {},
                      QStringLiteral("ok: keyboard off"), jsonOut);
}

int cmdKbdApply(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl kbd apply <file.json>"));
    const QString path = args.at(0);

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return usageError(QStringLiteral("cannot read file %1: %2")
                              .arg(path, file.errorString()));
    }
    const QByteArray data = file.readAll();
    file.close();

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return usageError(QStringLiteral("invalid JSON file %1: %2")
                              .arg(path, parseError.errorString()));
    }

    const QJsonObject obj = doc.object();
    if (obj.contains(QStringLiteral("all"))) {
        const QJsonValue all = obj.value(QStringLiteral("all"));
        if (!all.isString()) {
            return usageError(QStringLiteral("\"all\" must be a string in %1").arg(path));
        }
        return simpleCall(QStringLiteral("SetKeyboardAll"), {all.toString()},
                          QStringLiteral("ok: keyboard color set to %1").arg(all.toString()),
                          jsonOut);
    }
    if (obj.contains(QStringLiteral("keys"))) {
        const QJsonValue keys = obj.value(QStringLiteral("keys"));
        if (!keys.isObject()) {
            return usageError(QStringLiteral("\"keys\" must be an object in %1").arg(path));
        }
        return simpleCall(QStringLiteral("SetKeyboardMap"),
                          {compactJson(keys.toObject()), QVariant(true)},
                          QStringLiteral("ok: keyboard map applied"), jsonOut);
    }
    return simpleCall(QStringLiteral("SetKeyboardMap"),
                      {compactJson(obj), QVariant(false)},
                      QStringLiteral("ok: keyboard map applied"), jsonOut);
}

int cmdKbdMap(const QStringList &args, bool jsonOut)
{
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl kbd map \"A=#ff0000,W=#00ff00\""));
    const QString spec = args.at(0).trimmed();
    if (spec.isEmpty())
        return usageError(QStringLiteral("empty keyboard map"));

    QJsonObject map;
    const QStringList parts = spec.split(QLatin1Char(','));
    for (const QString &rawPart : parts) {
        const QString part = rawPart.trimmed();
        const int eq = part.indexOf(QLatin1Char('='));
        if (eq <= 0)
            return usageError(QStringLiteral("invalid key mapping: %1").arg(part));
        const QString key = part.left(eq).trimmed();
        const QString color = part.mid(eq + 1).trimmed();
        if (key.isEmpty() || !isHexColor(color)) {
            return usageError(QStringLiteral("invalid key mapping: %1").arg(part));
        }
        map.insert(key, color);
    }
    if (map.isEmpty())
        return usageError(QStringLiteral("empty keyboard map"));

    return simpleCall(QStringLiteral("SetKeyboardMap"),
                      {compactJson(map), QVariant(true)},
                      QStringLiteral("ok: keyboard map applied"), jsonOut);
}

int cmdProfileList(bool jsonOut)
{
    const auto result = callDaemon(QStringLiteral("ListProfiles"), {});
    if (!result)
        return 1;
    if (jsonOut) {
        writeOut(compactJson(*result));
        return 0;
    }

    QStringList names;
    const QJsonValue profiles = pick(*result, {"profiles", "names"});
    if (profiles.isArray()) {
        for (const QJsonValue &v : profiles.toArray()) {
            if (v.isString()) {
                names << v.toString();
            } else if (v.isObject()) {
                const QJsonObject po = v.toObject();
                QString n = po.value(QStringLiteral("name")).toString();
                if (n.isEmpty())
                    n = po.value(QStringLiteral("id")).toString();
                names << (n.isEmpty() ? compactJson(po) : n);
            } else {
                names << numberString(v);
            }
        }
    } else if (profiles.isString()) {
        names << profiles.toString();
    } else if (profiles.isObject()) {
        names = profiles.toObject().keys();
    }

    if (names.isEmpty())
        writeOut(QStringLiteral("No profiles"));
    else
        for (const QString &n : names)
            writeOut(n);
    return 0;
}

int cmdProfileAction(const QString &action, const QStringList &args, bool jsonOut)
{
    const QString method = action == QLatin1String("save") ? QStringLiteral("SaveProfile")
                         : action == QLatin1String("load") ? QStringLiteral("LoadProfile")
                                                           : QStringLiteral("DeleteProfile");
    if (args.size() != 1)
        return usageError(QStringLiteral("usage: msictl profile %1 <name>").arg(action));
    const QString name = args.at(0);
    if (name.isEmpty())
        return usageError(QStringLiteral("profile name must not be empty"));
    const QString past = action == QLatin1String("save") ? QStringLiteral("saved")
                     : action == QLatin1String("load") ? QStringLiteral("loaded")
                                                       : QStringLiteral("deleted");
    return simpleCall(method, {name},
                      QStringLiteral("ok: profile '%1' %2").arg(name, past), jsonOut);
}

int dispatch(QStringList args, bool jsonOut)
{
    const QString cmd = args.takeFirst();

    if (cmd == QLatin1String("status")) {
        if (!args.isEmpty())
            return usageError(QStringLiteral("status takes no arguments"));
        return cmdStatus(jsonOut);
    }
    if (cmd == QLatin1String("monitor"))
        return cmdMonitor(args, jsonOut);
    if (cmd == QLatin1String("shift"))
        return cmdShift(args, jsonOut);

    if (cmd == QLatin1String("fan")) {
        if (args.isEmpty())
            return usageError(QStringLiteral("missing fan subcommand"));
        const QString sub = args.takeFirst();
        if (sub == QLatin1String("mode"))
            return cmdFanMode(args, jsonOut);
        if (sub == QLatin1String("boost"))
            return cmdFanBoost(args, jsonOut);
        if (sub == QLatin1String("speed"))
            return cmdFanSpeed(args, jsonOut);
        if (sub == QLatin1String("curve")) {
            if (args.isEmpty())
                return usageError(QStringLiteral("missing fan curve subcommand"));
            const QString curveSub = args.takeFirst();
            if (curveSub == QLatin1String("get")) {
                if (!args.isEmpty())
                    return usageError(QStringLiteral("usage: msictl fan curve get"));
                return cmdFanCurveGet(jsonOut);
            }
            if (curveSub == QLatin1String("set"))
                return cmdFanCurveSet(args, jsonOut);
            if (curveSub == QLatin1String("apply"))
                return cmdFanCurveApply(args, jsonOut);
            return usageError(QStringLiteral("unknown fan curve subcommand: %1").arg(curveSub));
        }
        return usageError(QStringLiteral("unknown fan subcommand: %1").arg(sub));
    }

    if (cmd == QLatin1String("kbd")) {
        if (args.isEmpty())
            return usageError(QStringLiteral("missing kbd subcommand"));
        const QString sub = args.takeFirst();
        if (sub == QLatin1String("color"))
            return cmdKbdColor(args, jsonOut);
        if (sub == QLatin1String("brightness"))
            return cmdKbdBrightness(args, jsonOut);
        if (sub == QLatin1String("off"))
            return cmdKbdOff(args, jsonOut);
        if (sub == QLatin1String("apply"))
            return cmdKbdApply(args, jsonOut);
        if (sub == QLatin1String("map"))
            return cmdKbdMap(args, jsonOut);
        return usageError(QStringLiteral("unknown kbd subcommand: %1").arg(sub));
    }

    if (cmd == QLatin1String("profile")) {
        if (args.isEmpty())
            return usageError(QStringLiteral("missing profile subcommand"));
        const QString sub = args.takeFirst();
        if (sub == QLatin1String("list")) {
            if (!args.isEmpty())
                return usageError(QStringLiteral("usage: msictl profile list"));
            return cmdProfileList(jsonOut);
        }
        if (sub == QLatin1String("save") || sub == QLatin1String("load")
            || sub == QLatin1String("delete")) {
            return cmdProfileAction(sub, args, jsonOut);
        }
        return usageError(QStringLiteral("unknown profile subcommand: %1").arg(sub));
    }

    return usageError(QStringLiteral("unknown command: %1").arg(cmd));
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("msictl"));
    app.setApplicationVersion(QString::fromLatin1(MSICTL_VERSION));

    QStringList rawArgs = QCoreApplication::arguments();
    if (!rawArgs.isEmpty())
        rawArgs.removeFirst();

    bool jsonOut = false;
    bool wantHelp = false;
    bool wantVersion = false;
    QStringList args;
    for (const QString &a : rawArgs) {
        if (a == QLatin1String("-j") || a == QLatin1String("--json")) {
            jsonOut = true;
        } else if (a == QLatin1String("-h") || a == QLatin1String("--help")) {
            wantHelp = true;
        } else if (a == QLatin1String("--version")) {
            wantVersion = true;
        } else {
            args.append(a);
        }
    }

    if (wantHelp) {
        writeOut(helpText());
        return 0;
    }
    if (!args.isEmpty() && args.first() == QLatin1String("help")) {
        writeOut(helpText());
        return 0;
    }
    if (wantVersion) {
        writeOut(QStringLiteral("msictl %1").arg(QString::fromLatin1(MSICTL_VERSION)));
        return 0;
    }
    if (args.isEmpty())
        return usageError(QStringLiteral("missing command"));

    return dispatch(args, jsonOut);
}
