#pragma once

#include <QIcon>
#include <QJsonObject>
#include <QList>
#include <QMainWindow>
#include <QObject>
#include <QVariant>
#include <QVector>

#include <array>
#include <functional>

class QAction;
class QButtonGroup;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QSystemTrayIcon;
class QTabWidget;
class QTimer;

class CurveWidget;
class KeyboardWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    static QIcon applicationIcon();
    void showFromHotkey();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    QWidget *buildTopBar();
    QWidget *buildFanPage();
    void setupTray();
    QIcon makeTrayIcon() const;

    QJsonObject callDaemon(const QString &method, const QList<QVariant> &args = {});
    using DaemonCallback = std::function<void(const QJsonObject &)>;
    void callDaemonAsync(const QString &method, const QList<QVariant> &args,
                         DaemonCallback onDone);
    static bool replyOk(const QJsonObject &reply);
    static QString replyError(const QJsonObject &reply);
    void showActionError(const QString &title, const QString &message);

    void refreshStatus();
    void setDaemonOnline(bool online, const QString &detail = {});
    void updateFanStatus(const QJsonObject &status);
    void updateKeyboardStatus(const QJsonObject &reply);
    void updateTrayState(bool coolerBoost);

    void applyFanMode(const QString &mode);
    void applyCoolerBoost(bool on);
    void applyShiftMode(int index);
    void restoreAuto();

    void readCurve(bool silent = false);
    void applyCurve(bool advanced);
    void applyPreset();
    void applyFlatSpeed();
    void onSpinChanged();
    void onCurveDragged(const QVector<int> &cpuTemps, const QVector<int> &cpuSpeeds,
                        const QVector<int> &gpuTemps, const QVector<int> &gpuSpeeds);
    void setCurveEditor(const QVector<int> &cpuTemps, const QVector<int> &cpuSpeeds,
                        const QVector<int> &gpuTemps, const QVector<int> &gpuSpeeds);
    bool collectCurve(QVector<int> &cpuTemps, QVector<int> &cpuSpeeds,
                      QVector<int> &gpuTemps, QVector<int> &gpuSpeeds,
                      QString *error = nullptr) const;

    void showWindow();
    void quitApplication();

    QTabWidget *m_tabs = nullptr;
    QLabel *m_daemonStatusLabel = nullptr;
    QLabel *m_daemonDetailLabel = nullptr;

    // Fan status panel.
    QLabel *m_firmwareLabel = nullptr;
    QLabel *m_cpuStatusLabel = nullptr;
    QLabel *m_gpuStatusLabel = nullptr;
    QLabel *m_fanModeLabel = nullptr;
    QLabel *m_shiftModeLabel = nullptr;
    QLabel *m_coolerLabel = nullptr;

    // Fan controls.
    QButtonGroup *m_modeGroup = nullptr;
    QPushButton *m_modeAutoBtn = nullptr;
    QPushButton *m_modeSilentBtn = nullptr;
    QPushButton *m_modeAdvancedBtn = nullptr;
    QCheckBox *m_coolerCheck = nullptr;
    QComboBox *m_shiftCombo = nullptr;
    QPushButton *m_restoreAutoBtn = nullptr;

    // Curve editor.
    CurveWidget *m_curveWidget = nullptr;
    std::array<QSpinBox *, 6> m_cpuTempSpins{};
    std::array<QSpinBox *, 7> m_cpuSpeedSpins{};
    std::array<QSpinBox *, 6> m_gpuTempSpins{};
    std::array<QSpinBox *, 7> m_gpuSpeedSpins{};
    QComboBox *m_presetCombo = nullptr;
    QSpinBox *m_flatSpeedSpin = nullptr;
    bool m_updatingCurve = false;

    KeyboardWidget *m_keyboardWidget = nullptr;

    QTimer *m_statusTimer = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QAction *m_trayAutoAction = nullptr;
    QAction *m_trayCoolerAction = nullptr;
    QAction *m_trayKbOffAction = nullptr;
    bool m_trayHintShown = false;
    bool m_quitRequested = false;
    bool m_online = false;
    bool m_statusPending = false;
};

// Exported on the session bus so the daemon / Fn hotkey helper can bring the
// (possibly tray-hidden) window back to the foreground.
class GuiService : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.msictl.Gui")

public:
    explicit GuiService(MainWindow *window, QObject *parent = nullptr)
        : QObject(parent)
        , m_window(window)
    {
    }

public slots:
    void Show()
    {
        if (m_window) {
            m_window->showFromHotkey();
        }
    }

private:
    MainWindow *m_window = nullptr;
};
