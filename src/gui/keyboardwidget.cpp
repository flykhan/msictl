#include "keyboardwidget.h"

#include <QColorDialog>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QPair>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStringList>
#include <QVBoxLayout>
#include <QVector>

namespace {

QString colorHex(const QColor &color)
{
    return color.name(QColor::HexRgb);
}

QString contrastText(const QColor &color)
{
    return color.lightness() < 128 ? QStringLiteral("#ffffff") : QStringLiteral("#000000");
}

QStringList keyNames()
{
    return {
        QStringLiteral("ESC"),
        QStringLiteral("F1"), QStringLiteral("F2"), QStringLiteral("F3"),
        QStringLiteral("F4"), QStringLiteral("F5"), QStringLiteral("F6"),
        QStringLiteral("F7"), QStringLiteral("F8"), QStringLiteral("F9"),
        QStringLiteral("F10"), QStringLiteral("F11"), QStringLiteral("F12"),
        QStringLiteral("SYSRQ"), QStringLiteral("SCROLLLOCK"), QStringLiteral("PAUSE"),
        QStringLiteral("GRAVE"), QStringLiteral("102ND"),
        QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"),
        QStringLiteral("4"), QStringLiteral("5"), QStringLiteral("6"),
        QStringLiteral("7"), QStringLiteral("8"), QStringLiteral("9"),
        QStringLiteral("0"),
        QStringLiteral("MINUS"), QStringLiteral("EQUAL"), QStringLiteral("BACKSPACE"),
        QStringLiteral("TAB"),
        QStringLiteral("Q"), QStringLiteral("W"), QStringLiteral("E"),
        QStringLiteral("R"), QStringLiteral("T"), QStringLiteral("Y"),
        QStringLiteral("U"), QStringLiteral("I"), QStringLiteral("O"),
        QStringLiteral("P"),
        QStringLiteral("LEFTBRACE"), QStringLiteral("RIGHTBRACE"), QStringLiteral("BACKSLASH"),
        QStringLiteral("CAPSLOCK"),
        QStringLiteral("A"), QStringLiteral("S"), QStringLiteral("D"),
        QStringLiteral("F"), QStringLiteral("G"), QStringLiteral("H"),
        QStringLiteral("J"), QStringLiteral("K"), QStringLiteral("L"),
        QStringLiteral("SEMICOLON"), QStringLiteral("APOSTROPHE"), QStringLiteral("ENTER"),
        QStringLiteral("LEFTSHIFT"),
        QStringLiteral("Z"), QStringLiteral("X"), QStringLiteral("C"),
        QStringLiteral("V"), QStringLiteral("B"), QStringLiteral("N"),
        QStringLiteral("M"),
        QStringLiteral("COMMA"), QStringLiteral("DOT"), QStringLiteral("SLASH"),
        QStringLiteral("RIGHTSHIFT"),
        QStringLiteral("LEFTCTRL"), QStringLiteral("LEFTMETA"), QStringLiteral("LEFTALT"),
        QStringLiteral("SPACE"), QStringLiteral("FN"),
        QStringLiteral("RIGHTCTRL"), QStringLiteral("RIGHTALT"),
        QStringLiteral("INSERT"), QStringLiteral("DELETE"), QStringLiteral("HOME"),
        QStringLiteral("END"), QStringLiteral("PAGEUP"), QStringLiteral("PAGEDOWN"),
        QStringLiteral("UP"), QStringLiteral("DOWN"), QStringLiteral("LEFT"),
        QStringLiteral("RIGHT"), QStringLiteral("NUMLOCK"),
        QStringLiteral("KPSLASH"), QStringLiteral("KPASTERISK"), QStringLiteral("KPMINUS"),
        QStringLiteral("KPPLUS"), QStringLiteral("KPENTER"),
        QStringLiteral("KP1"), QStringLiteral("KP2"), QStringLiteral("KP3"),
        QStringLiteral("KP4"), QStringLiteral("KP5"), QStringLiteral("KP6"),
        QStringLiteral("KP7"), QStringLiteral("KP8"), QStringLiteral("KP9"),
        QStringLiteral("KP0"), QStringLiteral("KPDOT"),
    };
}

} // namespace

KeyboardWidget::KeyboardWidget(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
    updateColorPreview();
    updateKeyColorButton();
}

void KeyboardWidget::setDaemonCaller(DaemonCall caller)
{
    m_caller = std::move(caller);
}

void KeyboardWidget::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // ---- Keyboard status ----
    auto *statusGroup = new QGroupBox(QStringLiteral("键盘状态"), this);
    auto *statusLayout = new QGridLayout(statusGroup);
    statusLayout->setHorizontalSpacing(12);
    statusLayout->setVerticalSpacing(6);
    statusLayout->addWidget(new QLabel(QStringLiteral("连接状态："), statusGroup), 0, 0);
    m_connectionLabel = new QLabel(QStringLiteral("未知"), statusGroup);
    statusLayout->addWidget(m_connectionLabel, 0, 1);
    statusLayout->addWidget(new QLabel(QStringLiteral("当前亮度："), statusGroup), 0, 2);
    m_brightnessLabel = new QLabel(QStringLiteral("—"), statusGroup);
    statusLayout->addWidget(m_brightnessLabel, 0, 3);
    auto *deviceNote = new QLabel(
        QStringLiteral("SteelSeries KLC 每键 RGB（USB 1038:1122），仅使用安全静态色。"), statusGroup);
    deviceNote->setWordWrap(true);
    deviceNote->setStyleSheet(QStringLiteral("color: gray;"));
    statusLayout->addWidget(deviceNote, 1, 0, 1, 4);
    statusLayout->setColumnStretch(1, 1);
    statusLayout->setColumnStretch(3, 1);
    root->addWidget(statusGroup);

    // ---- Whole-keyboard color ----
    auto *allGroup = new QGroupBox(QStringLiteral("整键盘颜色"), this);
    auto *allLayout = new QGridLayout(allGroup);
    allLayout->setHorizontalSpacing(8);
    allLayout->setVerticalSpacing(8);

    allLayout->addWidget(new QLabel(QStringLiteral("当前颜色："), allGroup), 0, 0);
    m_colorPreview = new QPushButton(allGroup);
    m_colorPreview->setFixedSize(92, 28);
    m_colorPreview->setCursor(Qt::PointingHandCursor);
    m_colorPreview->setToolTip(QStringLiteral("点击选择颜色"));
    allLayout->addWidget(m_colorPreview, 0, 1);
    auto *pickColorBtn = new QPushButton(QStringLiteral("选择颜色…"), allGroup);
    allLayout->addWidget(pickColorBtn, 0, 2);
    allLayout->setColumnStretch(3, 1);
    connect(m_colorPreview, &QPushButton::clicked, this, &KeyboardWidget::pickColor);
    connect(pickColorBtn, &QPushButton::clicked, this, &KeyboardWidget::pickColor);

    allLayout->addWidget(new QLabel(QStringLiteral("预设色："), allGroup), 1, 0);
    auto *swatchRow = new QHBoxLayout;
    swatchRow->setSpacing(6);
    const QVector<QPair<QString, QString>> swatches = {
        {QStringLiteral("白"), QStringLiteral("#ffffff")},
        {QStringLiteral("红"), QStringLiteral("#ff0000")},
        {QStringLiteral("绿"), QStringLiteral("#00ff00")},
        {QStringLiteral("蓝"), QStringLiteral("#0000ff")},
        {QStringLiteral("青"), QStringLiteral("#00ffff")},
        {QStringLiteral("品红"), QStringLiteral("#ff00ff")},
        {QStringLiteral("暖黄"), QStringLiteral("#ffcc66")},
        {QStringLiteral("冷白"), QStringLiteral("#cfe8ff")},
    };
    for (const auto &swatch : swatches) {
        auto *btn = new QPushButton(allGroup);
        btn->setFixedSize(28, 28);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(QStringLiteral("%1 %2").arg(swatch.first, swatch.second));
        btn->setStyleSheet(QStringLiteral(
            "QPushButton{background-color:%1;border:1px solid #555;border-radius:4px;}"
            "QPushButton:hover{border:2px solid #3b82f6;}")
            .arg(swatch.second));
        const QString hex = swatch.second;
        connect(btn, &QPushButton::clicked, this, [this, hex]() { setColor(QColor(hex)); });
        swatchRow->addWidget(btn);
    }
    swatchRow->addStretch();
    allLayout->addLayout(swatchRow, 1, 1, 1, 3);

    allLayout->addWidget(new QLabel(QStringLiteral("亮度："), allGroup), 2, 0);
    auto *brightnessRow = new QHBoxLayout;
    brightnessRow->setSpacing(8);
    m_brightnessSlider = new QSlider(Qt::Horizontal, allGroup);
    m_brightnessSlider->setRange(0, 100);
    m_brightnessSlider->setValue(100);
    m_brightnessSlider->setMinimumWidth(220);
    brightnessRow->addWidget(m_brightnessSlider, 1);
    m_brightnessValueLabel = new QLabel(QStringLiteral("100%"), allGroup);
    m_brightnessValueLabel->setMinimumWidth(44);
    m_brightnessValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    brightnessRow->addWidget(m_brightnessValueLabel);
    auto *brightnessBtn = new QPushButton(QStringLiteral("应用亮度"), allGroup);
    brightnessRow->addWidget(brightnessBtn);
    allLayout->addLayout(brightnessRow, 2, 1, 1, 3);
    connect(m_brightnessSlider, &QSlider::valueChanged, this, [this](int value) {
        m_brightnessValueLabel->setText(QStringLiteral("%1%").arg(value));
    });
    connect(m_brightnessSlider, &QSlider::sliderReleased, this, &KeyboardWidget::applyBrightness);
    connect(brightnessBtn, &QPushButton::clicked, this, &KeyboardWidget::applyBrightness);

    auto *actionsRow = new QHBoxLayout;
    auto *applyAllBtn = new QPushButton(QStringLiteral("应用整键盘颜色"), allGroup);
    auto *offBtn = new QPushButton(QStringLiteral("关闭背光"), allGroup);
    actionsRow->addWidget(applyAllBtn);
    actionsRow->addWidget(offBtn);
    actionsRow->addStretch();
    allLayout->addLayout(actionsRow, 3, 0, 1, 4);
    connect(applyAllBtn, &QPushButton::clicked, this, &KeyboardWidget::applyAllColor);
    connect(offBtn, &QPushButton::clicked, this, &KeyboardWidget::keyboardOff);
    root->addWidget(allGroup);

    // ---- Single key ----
    auto *keyGroup = new QGroupBox(QStringLiteral("单键设置"), this);
    auto *keyLayout = new QGridLayout(keyGroup);
    keyLayout->setHorizontalSpacing(8);
    keyLayout->setVerticalSpacing(8);
    keyLayout->addWidget(new QLabel(QStringLiteral("按键："), keyGroup), 0, 0);
    m_keyCombo = new QComboBox(keyGroup);
    m_keyCombo->addItems(keyNames());
    m_keyCombo->setMinimumWidth(180);
    m_keyCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    keyLayout->addWidget(m_keyCombo, 0, 1);
    keyLayout->addWidget(new QLabel(QStringLiteral("颜色："), keyGroup), 0, 2);
    m_keyColorButton = new QPushButton(keyGroup);
    m_keyColorButton->setFixedSize(92, 28);
    m_keyColorButton->setCursor(Qt::PointingHandCursor);
    m_keyColorButton->setToolTip(QStringLiteral("点击选择该键颜色"));
    keyLayout->addWidget(m_keyColorButton, 0, 3);
    auto *setKeyBtn = new QPushButton(QStringLiteral("设置此键"), keyGroup);
    keyLayout->addWidget(setKeyBtn, 0, 4);
    keyLayout->setColumnStretch(1, 1);
    connect(m_keyColorButton, &QPushButton::clicked, this, &KeyboardWidget::pickKeyColor);
    connect(setKeyBtn, &QPushButton::clicked, this, &KeyboardWidget::applySingleKey);

    auto *keyHint = new QLabel(
        QStringLiteral("提示：只支持安全静态色，不支持动效；设置单键时会合并写入当前键盘配置，其余按键保持原色。"),
        keyGroup);
    keyHint->setWordWrap(true);
    keyHint->setStyleSheet(QStringLiteral("color: gray;"));
    keyLayout->addWidget(keyHint, 1, 0, 1, 5);
    root->addWidget(keyGroup);

    root->addStretch();
}

QJsonObject KeyboardWidget::callDaemon(const QString &method, const QList<QVariant> &args)
{
    if (!m_caller) {
        return QJsonObject{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), QStringLiteral("未连接 daemon")}};
    }
    return m_caller(method, args);
}

QJsonObject KeyboardWidget::perform(const QString &method, const QList<QVariant> &args,
                                    const QString &successMessage)
{
    const QJsonObject reply = callDaemon(method, args);
    if (!reply.value(QStringLiteral("ok")).toBool(false)) {
        QString error = reply.value(QStringLiteral("error")).toString();
        if (error.isEmpty()) {
            error = QStringLiteral("未知错误");
        }
        emit actionFailed(QStringLiteral("键盘操作失败"), error);
    } else {
        emit actionSucceeded(successMessage);
        emit refreshRequested();
    }
    return reply;
}

void KeyboardWidget::setKeyboardStatus(bool connected, int brightness, bool known)
{
    if (!known) {
        m_connectionLabel->setText(QStringLiteral("未知"));
        m_connectionLabel->setStyleSheet(QString());
        m_brightnessLabel->setText(QStringLiteral("—"));
        return;
    }

    m_connectionLabel->setText(connected ? QStringLiteral("已连接") : QStringLiteral("未连接"));
    m_connectionLabel->setStyleSheet(connected
                                         ? QStringLiteral("color:#16a34a;font-weight:600;")
                                         : QStringLiteral("color:#dc2626;font-weight:600;"));

    if (brightness >= 0) {
        m_brightnessLabel->setText(QStringLiteral("%1%").arg(brightness));
        if (!m_brightnessSlider->isSliderDown() && m_brightnessSlider->value() != brightness) {
            QSignalBlocker blocker(m_brightnessSlider);
            m_brightnessSlider->setValue(qBound(0, brightness, 100));
            m_brightnessValueLabel->setText(QStringLiteral("%1%").arg(m_brightnessSlider->value()));
        }
    } else {
        m_brightnessLabel->setText(QStringLiteral("—"));
    }
}

void KeyboardWidget::setColor(const QColor &color)
{
    if (!color.isValid()) {
        return;
    }
    m_color = color;
    updateColorPreview();
}

void KeyboardWidget::updateColorPreview()
{
    const QString hex = colorHex(m_color);
    m_colorPreview->setText(hex);
    m_colorPreview->setStyleSheet(
        QStringLiteral("QPushButton{background-color:%1;color:%2;border:1px solid #555;"
                       "border-radius:4px;font-weight:600;}")
            .arg(hex, contrastText(m_color)));
    m_colorPreview->setToolTip(QStringLiteral("当前颜色 %1，点击选择颜色").arg(hex));
}

void KeyboardWidget::pickColor()
{
    const QColor color = QColorDialog::getColor(m_color, this, QStringLiteral("选择键盘颜色"));
    if (color.isValid()) {
        setColor(color);
    }
}

void KeyboardWidget::applyAllColor()
{
    const QString hex = colorHex(m_color);
    perform(QStringLiteral("SetKeyboardAll"), {QVariant(hex)},
            QStringLiteral("已应用整键盘颜色 %1").arg(hex));
}

void KeyboardWidget::keyboardOff()
{
    perform(QStringLiteral("KeyboardOff"), {}, QStringLiteral("已关闭键盘背光"));
}

void KeyboardWidget::applyBrightness()
{
    const int value = m_brightnessSlider->value();
    perform(QStringLiteral("SetKeyboardBrightness"), {QVariant(value)},
            QStringLiteral("键盘亮度已设为 %1%").arg(value));
}

void KeyboardWidget::pickKeyColor()
{
    const QColor color = QColorDialog::getColor(m_keyColor, this, QStringLiteral("选择单键颜色"));
    if (color.isValid()) {
        m_keyColor = color;
        updateKeyColorButton();
    }
}

void KeyboardWidget::updateKeyColorButton()
{
    const QString hex = colorHex(m_keyColor);
    m_keyColorButton->setText(hex);
    m_keyColorButton->setStyleSheet(
        QStringLiteral("QPushButton{background-color:%1;color:%2;border:1px solid #555;"
                       "border-radius:4px;font-weight:600;}")
            .arg(hex, contrastText(m_keyColor)));
    m_keyColorButton->setToolTip(QStringLiteral("单键颜色 %1，点击选择颜色").arg(hex));
}

void KeyboardWidget::applySingleKey()
{
    const QString key = m_keyCombo->currentText();
    if (key.isEmpty()) {
        emit actionFailed(QStringLiteral("键盘操作失败"), QStringLiteral("请先选择按键"));
        return;
    }
    const QString color = colorHex(m_keyColor);
    const QJsonObject map{{key, color}};
    const QString json = QString::fromUtf8(QJsonDocument(map).toJson(QJsonDocument::Compact));
    perform(QStringLiteral("SetKeyboardMap"), {QVariant(json), QVariant(true)},
            QStringLiteral("已设置按键 %1 为 %2").arg(key, color));
}
