#include "types.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QStringList>

#include <cmath>
#include <limits>

namespace msictl {

namespace {

constexpr int kTempCount = 6;
constexpr int kSpeedCount = 7;
constexpr int kTempMin = 30;
constexpr int kTempMax = 100;
constexpr int kSpeedMin = 0;
constexpr int kSpeedMax = 100;

bool checkCurveStructure(const FanCurve &curve, QString *why)
{
    auto fail = [&](const QString &msg) {
        if (why)
            *why = msg;
        return false;
    };

    if (curve.temps.size() != kTempCount)
        return fail(QStringLiteral("温度点数量必须为 %1（当前 %2）")
                        .arg(kTempCount)
                        .arg(curve.temps.size()));
    for (int i = 0; i < curve.temps.size(); ++i) {
        const int t = curve.temps.at(i);
        if (t < kTempMin || t > kTempMax)
            return fail(QStringLiteral("温度点[%1]=%2 超出范围 %3..%4")
                            .arg(i)
                            .arg(t)
                            .arg(kTempMin)
                            .arg(kTempMax));
        if (i > 0 && t <= curve.temps.at(i - 1))
            return fail(QStringLiteral("温度点必须严格递增（温度点[%1]=%2 不大于前一个 %3）")
                            .arg(i)
                            .arg(t)
                            .arg(curve.temps.at(i - 1)));
    }

    if (curve.speeds.size() != kSpeedCount)
        return fail(QStringLiteral("速度档位数量必须为 %1（当前 %2）")
                        .arg(kSpeedCount)
                        .arg(curve.speeds.size()));
    for (int i = 0; i < curve.speeds.size(); ++i) {
        const int s = curve.speeds.at(i);
        if (s < kSpeedMin || s > kSpeedMax)
            return fail(QStringLiteral("速度档位[%1]=%2 超出范围 %3..%4")
                            .arg(i)
                            .arg(s)
                            .arg(kSpeedMin)
                            .arg(kSpeedMax));
    }
    return true;
}

bool parseJsonInt(const QJsonValue &value, int *out)
{
    if (!value.isDouble())
        return false;
    const double d = value.toDouble();
    if (!std::isfinite(d) || std::floor(d) != d)
        return false;
    if (d < static_cast<double>(std::numeric_limits<int>::min())
        || d > static_cast<double>(std::numeric_limits<int>::max()))
        return false;
    *out = static_cast<int>(d);
    return true;
}

bool parseIntList(const QJsonValue &value, int expected, QVector<int> *out, QString *why,
                  const QString &label)
{
    if (!value.isArray()) {
        if (why)
            *why = QStringLiteral("%1 必须是数组").arg(label);
        return false;
    }
    const QJsonArray array = value.toArray();
    if (array.size() != expected) {
        if (why)
            *why = QStringLiteral("%1 必须恰好包含 %2 个整数（当前 %3 个）")
                       .arg(label)
                       .arg(expected)
                       .arg(array.size());
        return false;
    }
    QVector<int> result;
    result.reserve(expected);
    for (int i = 0; i < array.size(); ++i) {
        int v = 0;
        if (!parseJsonInt(array.at(i), &v)) {
            if (why)
                *why = QStringLiteral("%1[%2] 不是整数").arg(label).arg(i);
            return false;
        }
        result.append(v);
    }
    *out = result;
    return true;
}

bool parseCompactInt(const QString &token, int *out)
{
    const QString trimmed = token.trimmed();
    if (trimmed.isEmpty())
        return false;
    bool ok = false;
    const int v = trimmed.toInt(&ok);
    if (!ok)
        return false;
    *out = v;
    return true;
}

} // namespace

bool FanCurve::isValid() const
{
    return checkCurveStructure(*this, nullptr);
}

QJsonObject FanCurve::toJson() const
{
    QJsonArray tempArray;
    for (int t : temps)
        tempArray.append(t);
    QJsonArray speedArray;
    for (int s : speeds)
        speedArray.append(s);

    QJsonObject obj;
    obj.insert(QStringLiteral("temps"), tempArray);
    obj.insert(QStringLiteral("speeds"), speedArray);
    return obj;
}

FanCurve FanCurve::fromJson(const QJsonObject &obj, QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        if (error)
            *error = msg;
        return FanCurve{};
    };

    FanCurve curve;
    QString why;
    if (!parseIntList(obj.value(QStringLiteral("temps")), kTempCount, &curve.temps, &why,
                      QStringLiteral("temps")))
        return fail(why);
    if (!parseIntList(obj.value(QStringLiteral("speeds")), kSpeedCount, &curve.speeds, &why,
                      QStringLiteral("speeds")))
        return fail(why);

    if (!checkCurveStructure(curve, &why))
        return fail(QStringLiteral("无效的风扇曲线：%1").arg(why));

    return curve;
}

FanCurve FanCurve::fromCompact(const QString &spec, QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        if (error)
            *error = msg;
        return FanCurve{};
    };

    const QStringList sections = spec.split(QLatin1Char(';'));
    if (sections.size() != 2)
        return fail(QStringLiteral("紧凑格式必须形如 \"t1,t2,t3,t4,t5,t6;s1,s2,s3,s4,s5,s6,s7\"（需要 1 个分号）"));

    const QStringList tempTokens = sections.at(0).split(QLatin1Char(','));
    const QStringList speedTokens = sections.at(1).split(QLatin1Char(','));
    if (tempTokens.size() != kTempCount)
        return fail(QStringLiteral("温度部分必须恰好包含 %1 个值（当前 %2 个）")
                        .arg(kTempCount)
                        .arg(tempTokens.size()));
    if (speedTokens.size() != kSpeedCount)
        return fail(QStringLiteral("速度部分必须恰好包含 %1 个值（当前 %2 个）")
                        .arg(kSpeedCount)
                        .arg(speedTokens.size()));

    FanCurve curve;
    curve.temps.reserve(kTempCount);
    for (int i = 0; i < tempTokens.size(); ++i) {
        int v = 0;
        if (!parseCompactInt(tempTokens.at(i), &v))
            return fail(QStringLiteral("温度值[%1] 不是合法整数：\"%2\"")
                            .arg(i)
                            .arg(tempTokens.at(i).trimmed()));
        curve.temps.append(v);
    }
    curve.speeds.reserve(kSpeedCount);
    for (int i = 0; i < speedTokens.size(); ++i) {
        int v = 0;
        if (!parseCompactInt(speedTokens.at(i), &v))
            return fail(QStringLiteral("速度值[%1] 不是合法整数：\"%2\"")
                            .arg(i)
                            .arg(speedTokens.at(i).trimmed()));
        curve.speeds.append(v);
    }

    QString why;
    if (!checkCurveStructure(curve, &why))
        return fail(QStringLiteral("无效的风扇曲线：%1").arg(why));

    return curve;
}

FanCurve FanCurve::preset(const QString &name, bool isCpu)
{
    const QString key = name.trimmed().toLower();

    if (key == QStringLiteral("silent")) {
        if (isCpu)
            return FanCurve{{40, 50, 60, 70, 80, 90}, {25, 25, 30, 40, 55, 75, 90}};
        return FanCurve{{40, 50, 60, 70, 80, 90}, {0, 0, 0, 20, 35, 50, 65}};
    }
    if (key == QStringLiteral("balanced")) {
        if (isCpu)
            return FanCurve{{45, 55, 65, 75, 85, 95}, {30, 35, 45, 60, 75, 90, 100}};
        return FanCurve{{45, 55, 65, 75, 85, 95}, {0, 15, 30, 45, 60, 80, 100}};
    }
    if (key == QStringLiteral("performance")) {
        if (isCpu)
            return FanCurve{{40, 50, 60, 70, 80, 90}, {40, 45, 55, 70, 85, 95, 100}};
        return FanCurve{{40, 50, 60, 70, 80, 90}, {20, 30, 45, 60, 75, 90, 100}};
    }
    if (key == QStringLiteral("max")) {
        return FanCurve{{40, 50, 60, 70, 80, 90}, {100, 100, 100, 100, 100, 100, 100}};
    }

    // Unknown preset: return an invalid curve (empty vectors).
    return FanCurve{};
}

QJsonObject FanStatus::toJson() const
{
    QJsonObject cpu;
    cpu.insert(QStringLiteral("temp"), cpuTemp);
    cpu.insert(QStringLiteral("rpm"), cpuRpm);

    QJsonObject gpu;
    gpu.insert(QStringLiteral("temp"), gpuTemp);
    gpu.insert(QStringLiteral("rpm"), gpuRpm);

    QJsonArray modes;
    for (const QString &mode : availableFanModes)
        modes.append(mode);

    QJsonObject curves;
    curves.insert(QStringLiteral("cpu"), cpuCurve.toJson());
    curves.insert(QStringLiteral("gpu"), gpuCurve.toJson());

    QJsonObject obj;
    obj.insert(QStringLiteral("firmware"), firmware);
    obj.insert(QStringLiteral("cpu"), cpu);
    obj.insert(QStringLiteral("gpu"), gpu);
    obj.insert(QStringLiteral("fan_mode"), fanModeToString(fanMode));
    obj.insert(QStringLiteral("fan_mode_raw"), fanModeRaw);
    obj.insert(QStringLiteral("available_fan_modes"), modes);
    obj.insert(QStringLiteral("shift_mode"), shiftModeToString(shiftMode));
    obj.insert(QStringLiteral("shift_mode_raw"), shiftModeRaw);
    obj.insert(QStringLiteral("cooler_boost"), coolerBoost);
    obj.insert(QStringLiteral("curves"), curves);
    return obj;
}

QString fanModeToString(FanMode mode)
{
    switch (mode) {
    case FanMode::Auto:
        return QStringLiteral("auto");
    case FanMode::Silent:
        return QStringLiteral("silent");
    case FanMode::Advanced:
        return QStringLiteral("advanced");
    case FanMode::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

FanMode fanModeFromString(const QString &name)
{
    const QString key = name.trimmed().toLower();
    if (key == QStringLiteral("auto"))
        return FanMode::Auto;
    if (key == QStringLiteral("silent"))
        return FanMode::Silent;
    if (key == QStringLiteral("advanced"))
        return FanMode::Advanced;
    return FanMode::Unknown;
}

QString shiftModeToString(ShiftMode mode)
{
    switch (mode) {
    case ShiftMode::Eco:
        return QStringLiteral("eco");
    case ShiftMode::Comfort:
        return QStringLiteral("comfort");
    case ShiftMode::Sport:
        return QStringLiteral("sport");
    case ShiftMode::Turbo:
        return QStringLiteral("turbo");
    case ShiftMode::Unspecified:
        return QStringLiteral("unspecified");
    case ShiftMode::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

ShiftMode shiftModeFromString(const QString &name)
{
    const QString key = name.trimmed().toLower();
    if (key == QStringLiteral("eco"))
        return ShiftMode::Eco;
    if (key == QStringLiteral("comfort"))
        return ShiftMode::Comfort;
    if (key == QStringLiteral("sport"))
        return ShiftMode::Sport;
    if (key == QStringLiteral("turbo"))
        return ShiftMode::Turbo;
    if (key == QStringLiteral("unspecified"))
        return ShiftMode::Unspecified;
    return ShiftMode::Unknown;
}

} // namespace msictl
