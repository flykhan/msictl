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
    using DaemonCall = std::function<QJsonObject(const QString &method, const QList<QVariant> &args)>;

    explicit KeyboardWidget(QWidget *parent = nullptr);

    void setDaemonCaller(DaemonCall caller);

    // called from MainWindow's status poll; known == false means the daemon
    // did not report keyboard state.
    void setKeyboardStatus(bool connected, int brightness, bool known);

signals:
    void actionFailed(const QString &title, const QString &message);
    void actionSucceeded(const QString &message);
    void refreshRequested();

private:
    void buildUi();
    QJsonObject callDaemon(const QString &method, const QList<QVariant> &args = {});
    QJsonObject perform(const QString &method, const QList<QVariant> &args,
                        const QString &successMessage);

    void setColor(const QColor &color);
    void updateColorPreview();
    void pickColor();
    void applyAllColor();
    void keyboardOff();
    void applyBrightness();

    void pickKeyColor();
    void updateKeyColorButton();
    void applySingleKey();

    DaemonCall m_caller;
    QColor m_color{255, 255, 255};
    QColor m_keyColor{255, 0, 0};

    QLabel *m_connectionLabel = nullptr;
    QLabel *m_brightnessLabel = nullptr;
    QPushButton *m_colorPreview = nullptr;
    QSlider *m_brightnessSlider = nullptr;
    QLabel *m_brightnessValueLabel = nullptr;
    QComboBox *m_keyCombo = nullptr;
    QPushButton *m_keyColorButton = nullptr;
};
