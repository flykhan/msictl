#pragma once

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QVariant>
#include <QWidget>

#include <functional>

class QComboBox;
class QLabel;
class QPushButton;
class QSlider;

class KeyboardWidget : public QWidget {
    Q_OBJECT

public:
    using DaemonCall = std::function<void(const QString &method, const QList<QVariant> &args,
                                          std::function<void(const QJsonObject &)> done)>;

    explicit KeyboardWidget(QWidget *parent = nullptr);

    void setDaemonCaller(DaemonCall caller);

    // called from MainWindow's status poll; known == false means the daemon
    // did not report keyboard state.
    void setKeyboardStatus(bool connected, int brightness, bool known);
    void setKeyboardProfile(const QString &profile);

signals:
    void actionFailed(const QString &title, const QString &message);
    void actionSucceeded(const QString &message);
    void refreshRequested();

private:
    void buildUi();
    void perform(const QString &method, const QList<QVariant> &args,
                 const QString &successMessage);
    void performWithMessage(const QString &method, const QList<QVariant> &args,
                            std::function<QString(const QJsonObject &)> successMessage);

    void setColor(const QColor &color);
    void updateColorPreview();
    void pickColor();
    void applyAllColor();
    void keyboardOff();
    void applyBrightness();

    void pickKeyColor();
    void updateKeyColorButton();
    void applySingleKey();

    void cycleProfile(int delta);
    void saveProfile();
    void deleteProfile();

    DaemonCall m_caller;
    QColor m_color{255, 255, 255};
    QColor m_keyColor{255, 0, 0};
    QString m_currentProfile;

    QLabel *m_connectionLabel = nullptr;
    QLabel *m_brightnessLabel = nullptr;
    QLabel *m_profileLabel = nullptr;
    QPushButton *m_colorPreview = nullptr;
    QSlider *m_brightnessSlider = nullptr;
    QLabel *m_brightnessValueLabel = nullptr;
    QComboBox *m_keyCombo = nullptr;
    QPushButton *m_keyColorButton = nullptr;
};
