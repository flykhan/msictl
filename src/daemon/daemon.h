#pragma once

#include "core/fan_controller.h"
#include "core/keyboard.h"

#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

namespace msictl {
class HotkeyListener;
}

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
    QString ListKeyboardProfiles();
    QString SaveKeyboardProfile(const QString &name);
    QString LoadKeyboardProfile(const QString &name);
    QString DeleteKeyboardProfile(const QString &name);
    QString CycleKeyboardProfile(int delta);
    QString TriggerHotkey(const QString &action);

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
    QString keyboardProfileDir() const;
    QStringList keyboardProfileNames() const;
    bool applyKeyboardProfile(const QString &name, QString *error);
    QString executeHotkey(const QString &key);
    bool showGui(QString *error);

    msictl::FanController m_fan;
    msictl::KeyboardController m_kbd;
    msictl::HotkeyListener *m_hotkeys = nullptr;
    QTimer m_timer;

    bool m_fanAvailable = false;
    bool m_started = false;
    bool m_shutdownDone = false;
    msictl::FanStatus m_cachedStatus;
    bool m_statusCacheValid = false;
    QString m_currentKeyboardProfile = QStringLiteral("custom");
    QMap<QString, QString> m_hotkeyActions;

    int m_emergencyCpuTemp = 92;
    int m_emergencyGpuTemp = 87;
    int m_restoreDelta = 5;
    bool m_restoreOnExit = true;
    bool m_boostForced = false;
    bool m_boostPrevious = false;
};
