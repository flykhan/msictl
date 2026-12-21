#pragma once

#include "ec.h"
#include "types.h"

#include <QObject>
#include <QString>

namespace msictl {

class FanController : public QObject {
    Q_OBJECT

public:
    explicit FanController(QObject *parent = nullptr);

    bool initialize(QString *error = nullptr);
    bool isAvailable() const;
    QString lastError() const { return m_lastError; }

    FanStatus status() const;
    bool setFanMode(FanMode mode, QString *error = nullptr);
    bool setCoolerBoost(bool on, QString *error = nullptr);
    bool setShiftMode(ShiftMode mode, QString *error = nullptr);
    FanCurve readCurve(bool isCpu) const;
    bool validateCurve(const FanCurve &curve, bool isCpu, QString *error = nullptr) const;
    bool writeCurve(bool isCpu, const FanCurve &curve, QString *error = nullptr);
    bool applyCurves(const FanCurve &cpu, const FanCurve &gpu, bool applyAdvanced,
                     QString *error = nullptr);
    bool applyFlatSpeed(int percent, QString *error = nullptr);
    bool forceCoolerBoost(bool on, QString *error = nullptr);

private:
    bool writeSysfs(const QString &name, const QString &value, QString *error);
    QString readSysfs(const QString &name) const;
    bool ensureCurveWritable(QString *error);

    mutable QString m_lastError;
    bool m_initialized = false;
    mutable EcDevice m_ec;
    mutable FanCurve m_cpuCurveCache;
    mutable FanCurve m_gpuCurveCache;
    mutable bool m_cpuCurveValid = false;
    mutable bool m_gpuCurveValid = false;
};

} // namespace msictl
