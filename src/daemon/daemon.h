#pragma once

#include "core/fan_controller.h"
#include "core/keyboard.h"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>

class Daemon : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.msictl.Control")

public:
    explicit Daemon(QObject *parent = nullptr);
    ~Daemon() override;

    bool start(QString *error = nullptr);
    void shutdown();

public slots:
    QString Status();
    QString GetFanCurve();
    QString SetFanCurve(const QString &cpuJson, const QString &gpuJson, bool applyAdvanced);
    QString SetFanMode(const QString &mode);
    QString SetCoolerBoost(bool on);
    QString SetShiftMode(const QString &mode);
    QString SetFanSpeedPercent(int percent);
    QString SetKeyboardAll(const QString &color);
    QString SetKeyboardMap(const QString &json, bool merge);
    QString SetKeyboardBrightness(int percent);
    QString KeyboardOff();
    QString ListProfiles();
    QString SaveProfile(const QString &name);
    QString LoadProfile(const QString &name);
    QString DeleteProfile(const QString &name);

private slots:
    void tick();

private:
    void loadConfig();
    void refreshStatusCache();
    QJsonObject statusObject();
    QString ok(const QJsonObject &extra = QJsonObject()) const;
    QString fail(const QString &message) const;
    bool validateProfileName(const QString &name, QString *error) const;
    QString profileDir() const;

    msictl::FanController m_fan;
    msictl::KeyboardController m_kbd;
    QTimer m_timer;

    bool m_fanAvailable = false;
    bool m_started = false;
    bool m_shutdownDone = false;
    msictl::FanStatus m_cachedStatus;
    bool m_statusCacheValid = false;

    int m_emergencyCpuTemp = 92;
    int m_emergencyGpuTemp = 87;
    int m_restoreDelta = 5;
    bool m_restoreOnExit = true;
    bool m_boostForced = false;
    bool m_boostPrevious = false;
};
