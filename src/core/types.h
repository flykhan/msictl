#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace msictl {

enum class FanMode {
    Auto,
    Silent,
    Advanced,
    Unknown,
};

enum class ShiftMode {
    Eco,
    Comfort,
    Sport,
    Turbo,
    Unspecified,
    Unknown,
};

// MSI EC fan curve layout for MS-16Q2 (GS65 8RE/8RF):
// 6 temperature thresholds (deg C) and 7 fan duty values (percent).
// speed[0] applies below temps[0], speed[i] applies from temps[i-1] to temps[i],
// and speed[6] applies above temps[5].
struct FanCurve {
    QVector<int> temps;   // 6 values, strictly increasing
    QVector<int> speeds;  // 7 values, 0..100

    bool isValid() const;
    QJsonObject toJson() const;
    static FanCurve fromJson(const QJsonObject &obj, QString *error = nullptr);
    // Compact form: "55,64,70,76,82,88;45,50,60,75,75,75,75"
    static FanCurve fromCompact(const QString &spec, QString *error = nullptr);
    static FanCurve preset(const QString &name, bool isCpu);
};

struct FanStatus {
    QString firmware;
    int cpuTemp = -1;
    int gpuTemp = -1;
    int cpuRpm = -1;
    int gpuRpm = -1;
    int fanModeRaw = -1;
    FanMode fanMode = FanMode::Unknown;
    QStringList availableFanModes;
    int shiftModeRaw = -1;
    ShiftMode shiftMode = ShiftMode::Unknown;
    bool coolerBoost = false;
    FanCurve cpuCurve;
    FanCurve gpuCurve;

    QJsonObject toJson() const;
};

QString fanModeToString(FanMode mode);
FanMode fanModeFromString(const QString &name);
QString shiftModeToString(ShiftMode mode);
ShiftMode shiftModeFromString(const QString &name);

} // namespace msictl
