#include "keyboardwidget.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPair>
#include <QPushButton>
#include <QRegularExpression>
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

QString profileDisplayName(const QString &profile)
{
    if (profile.isEmpty()) {
        return QStringLiteral("—");
    }
    if (profile == QStringLiteral("custom")) {
        return QStringLiteral("自定义（未保存）");
    }
    return profile;
}

QStringList jsonStringList(const QJsonValue &value)
{
    QStringList out;
    if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (const QJsonValue &entry : array) {
            if (entry.isString()) {
                out.append(entry.toString());
            }
        }
    }
    return out;
}

bool isValidProfileName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]+$"));
    return !name.isEmpty() && re.match(name).hasMatch();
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
    updateProfileButtons();
}

void KeyboardWidget::setDaemonCaller(DaemonCall caller)
{
    m_caller = std::move(caller);
    if (m_caller) {
        refreshProfiles(true);
    }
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
    statusLayout->addWidget(new QLabel(QStringLiteral("当前配置："), statusGroup), 1, 0);
    m_profileLabel = new QLabel(QStringLiteral("—"), statusGroup);
    m_profileLabel->setObjectName(QStringLiteral("profileStatusLabel"));
    statusLayout->addWidget(m_profileLabel, 1, 1, 1, 3);
    auto *deviceNote = new QLabel(
        QStringLiteral("SteelSeries KLC 每键 RGB（USB 1038:1122），仅使用安全静态色。"), statusGroup);
    deviceNote->setWordWrap(true);
    deviceNote->setStyleSheet(QStringLiteral("color: gray;"));
    statusLayout->addWidget(deviceNote, 2, 0, 1, 4);
    statusLayout->setColumnStretch(1, 1);
    statusLayout->setColumnStretch(3, 1);
    root->addWidget(statusGroup);

    // ---- Keyboard profiles ----
    auto *profileGroup = new QGroupBox(QStringLiteral("键盘配置"), this);
    auto *profileLayout = new QVBoxLayout(profileGroup);
    profileLayout->setSpacing(6);
    auto *profileRow = new QHBoxLayout;
    profileRow->setSpacing(8);
    profileRow->addWidget(new QLabel(QStringLiteral("配置："), profileGroup));
    m_profileCombo = new QComboBox(profileGroup);
    m_profileCombo->setObjectName(QStringLiteral("profileCombo"));
    m_profileCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_profileCombo->setMinimumWidth(220);
    m_profileCombo->setToolTip(
        QStringLiteral("内置配置不可覆盖；自定义配置修改后可点“保存修改”覆盖。"));
    profileRow->addWidget(m_profileCombo, 1);
    m_saveProfileBtn = new QPushButton(QStringLiteral("保存修改"), profileGroup);
    m_saveProfileBtn->setObjectName(QStringLiteral("saveProfileBtn"));
    m_saveAsProfileBtn = new QPushButton(QStringLiteral("另存为…"), profileGroup);
    m_saveAsProfileBtn->setObjectName(QStringLiteral("saveAsProfileBtn"));
    m_deleteProfileBtn = new QPushButton(QStringLiteral("删除"), profileGroup);
    m_deleteProfileBtn->setObjectName(QStringLiteral("deleteProfileBtn"));
    m_saveProfileBtn->setToolTip(
        QStringLiteral("用当前键盘颜色/亮度覆盖选中的自定义配置，内置配置会转入另存为"));
    m_saveAsProfileBtn->setToolTip(QStringLiteral("把当前键盘颜色/亮度保存为新的自定义配置"));
    m_deleteProfileBtn->setToolTip(QStringLiteral("删除选中的自定义配置（内置配置不可删除）"));
    profileRow->addWidget(m_saveProfileBtn);
    profileRow->addWidget(m_saveAsProfileBtn);
    profileRow->addWidget(m_deleteProfileBtn);
    profileLayout->addLayout(profileRow);
    auto *profileHint = new QLabel(
        QStringLiteral("内置配置不可覆盖；选中自定义配置修改后可点“保存修改”覆盖，内置配置请用“另存为…”。"),
        profileGroup);
    profileHint->setWordWrap(true);
    profileHint->setStyleSheet(QStringLiteral("color: gray;"));
    profileLayout->addWidget(profileHint);
    connect(m_profileCombo, qOverload<int>(&QComboBox::activated), this,
            &KeyboardWidget::onProfileActivated);
    connect(m_saveProfileBtn, &QPushButton::clicked, this, &KeyboardWidget::saveModifiedProfile);
    connect(m_saveAsProfileBtn, &QPushButton::clicked, this,
            [this]() { openSaveAsDialog(QString()); });
    connect(m_deleteProfileBtn, &QPushButton::clicked, this,
            &KeyboardWidget::deleteSelectedProfile);
    root->addWidget(profileGroup);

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

void KeyboardWidget::perform(const QString &method, const QList<QVariant> &args,
                             const QString &successMessage)
{
    performWithMessage(method, args,
                       [successMessage](const QJsonObject &) { return successMessage; });
}

void KeyboardWidget::performWithMessage(
    const QString &method, const QList<QVariant> &args,
    std::function<QString(const QJsonObject &)> successMessage)
{
    if (!m_caller) {
        emit actionFailed(QStringLiteral("键盘操作失败"), QStringLiteral("未连接 daemon"));
        return;
    }
    m_caller(method, args,
             [this, successMessage = std::move(successMessage)](const QJsonObject &reply) {
        if (!reply.value(QStringLiteral("ok")).toBool(false)) {
            QString error = reply.value(QStringLiteral("error")).toString();
            if (error.isEmpty()) {
                error = QStringLiteral("未知错误");
            }
            emit actionFailed(QStringLiteral("键盘操作失败"), error);
        } else {
            emit actionSucceeded(successMessage ? successMessage(reply) : QString());
            emit refreshRequested();
        }
    });
}

void KeyboardWidget::setKeyboardStatus(bool connected, int brightness, bool known)
{
    if (!known) {
        m_daemonKnown = false;
        m_profilesLoaded = false;
        m_connectionLabel->setText(QStringLiteral("未知"));
        m_connectionLabel->setStyleSheet(QString());
        m_brightnessLabel->setText(QStringLiteral("—"));
        updateProfileButtons();
        return;
    }

    m_daemonKnown = true;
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

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!m_profilesLoaded && !m_profilesPending
        && (now - m_lastProfileRefreshMs > 1000)) {
        refreshProfiles(true);
    }
    updateProfileButtons();
}

void KeyboardWidget::setKeyboardProfile(const QString &profile)
{
    m_currentProfile = profile.trimmed();
    updateProfileStatusLabel();

    if (m_profileLoadPending) {
        // Do not let a status poll that raced an in-flight LoadKeyboardProfile
        // yank the dropdown back to the old profile.
        return;
    }

    if (m_currentProfile.isEmpty() || m_currentProfile == QStringLiteral("custom")) {
        // Keep the user's current dropdown selection as the base profile to
        // overwrite after editing colors/brightness.
        m_lastMissingProfile.clear();
        updateProfileButtons();
        return;
    }

    const int index = findProfileIndex(m_currentProfile);
    if (index >= 0) {
        m_lastMissingProfile.clear();
        if (m_profileCombo->currentIndex() != index) {
            selectProfileIndex(index);
        } else {
            m_selectedProfile = m_currentProfile;
        }
        updateProfileButtons();
        return;
    }

    // The daemon reports a profile we do not know about yet (for example after
    // Fn+Home cycling or an external CLI load): refresh the list once, then
    // select it when the response arrives.
    m_pendingSelectProfile = m_currentProfile;
    if (!m_profilesPending && m_lastMissingProfile != m_currentProfile) {
        m_lastMissingProfile = m_currentProfile;
        refreshProfiles(true);
    }
    updateProfileButtons();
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

void KeyboardWidget::refreshProfiles(bool silent)
{
    if (!m_caller || m_profilesPending) {
        return;
    }
    m_profilesPending = true;
    m_lastProfileRefreshMs = QDateTime::currentMSecsSinceEpoch();
    m_caller(QStringLiteral("ListKeyboardProfiles"), {},
             [this, silent](const QJsonObject &reply) {
        m_profilesPending = false;
        if (!reply.value(QStringLiteral("ok")).toBool(false)) {
            if (!silent) {
                QString error = reply.value(QStringLiteral("error")).toString();
                if (error.isEmpty()) {
                    error = QStringLiteral("未知错误");
                }
                emit actionFailed(QStringLiteral("读取键盘配置列表失败"), error);
            }
            return;
        }
        applyProfileList(reply);
    });
}

void KeyboardWidget::applyProfileList(const QJsonObject &reply)
{
    QStringList all = jsonStringList(reply.value(QStringLiteral("profiles")));
    m_builtinProfiles = jsonStringList(reply.value(QStringLiteral("builtin")));
    m_savedProfiles = jsonStringList(reply.value(QStringLiteral("saved")));
    if (m_builtinProfiles.isEmpty() && m_savedProfiles.isEmpty()) {
        // Conservative fallback for an older daemon: treat every entry as
        // built-in so we never overwrite or delete a profile by accident.
        m_builtinProfiles = all;
    }
    if (all.isEmpty()) {
        for (const QString &name : m_builtinProfiles) {
            if (!all.contains(name)) {
                all.append(name);
            }
        }
        for (const QString &name : m_savedProfiles) {
            if (!all.contains(name)) {
                all.append(name);
            }
        }
    }

    QString desired = m_pendingSelectProfile;
    if (desired.isEmpty()) {
        desired = m_selectedProfile;
    }
    if (desired.isEmpty() && !m_currentProfile.isEmpty()
        && m_currentProfile != QStringLiteral("custom")) {
        desired = m_currentProfile;
    }

    {
        QSignalBlocker blocker(m_profileCombo);
        m_profileCombo->clear();
        for (const QString &name : all) {
            const bool builtin = m_builtinProfiles.contains(name);
            const QString text = builtin
                                     ? QStringLiteral("%1（内置）").arg(name)
                                     : QStringLiteral("%1（自定义）").arg(name);
            m_profileCombo->addItem(text, name);
            const int row = m_profileCombo->count() - 1;
            m_profileCombo->setItemData(
                row,
                builtin ? QStringLiteral("内置配置：不可覆盖，修改后请用“另存为…”")
                        : QStringLiteral("自定义配置：修改后可点“保存修改”覆盖"),
                Qt::ToolTipRole);
        }
        int index = findProfileIndex(desired);
        if (index < 0 && m_currentProfile != QStringLiteral("custom")) {
            index = findProfileIndex(m_currentProfile);
        }
        if (index < 0 && m_profileCombo->count() > 0) {
            index = 0;
        }
        m_profileCombo->setCurrentIndex(index);
    }
    m_selectedProfile = selectedProfile();
    m_pendingSelectProfile.clear();
    m_profilesLoaded = true;
    updateProfileStatusLabel();
    updateProfileButtons();
}

void KeyboardWidget::onProfileActivated(int index)
{
    const QString name = m_profileCombo->itemData(index).toString();
    if (name.isEmpty()) {
        return;
    }
    const QString previous = m_selectedProfile;
    m_pendingSelectProfile.clear();
    m_selectedProfile = name;
    m_profileLoadPending = true;
    updateProfileButtons();

    runProfileAction(
        QStringLiteral("LoadKeyboardProfile"), {QVariant(name)},
        QStringLiteral("加载键盘配置失败"),
        [this, name](const QJsonObject &) {
            m_profileLoadPending = false;
            m_selectedProfile = name;
            m_currentProfile = name;
            updateProfileStatusLabel();
            emit actionSucceeded(QStringLiteral("已加载键盘配置：%1").arg(name));
            refreshProfiles(true);
            emit refreshRequested();
        },
        [this, previous](const QJsonObject &) {
            m_profileLoadPending = false;
            m_selectedProfile = previous;
            const int previousIndex = findProfileIndex(previous);
            if (previousIndex >= 0) {
                QSignalBlocker blocker(m_profileCombo);
                m_profileCombo->setCurrentIndex(previousIndex);
            }
            updateProfileButtons();
            refreshProfiles(true);
        });
}

void KeyboardWidget::saveModifiedProfile()
{
    const QString selected = selectedProfile();
    if (!selected.isEmpty() && isSavedProfile(selected)) {
        const auto answer = QMessageBox::question(
            this, QStringLiteral("保存修改"),
            QStringLiteral("将用当前键盘颜色/亮度覆盖已有配置 %1？").arg(selected),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
        saveProfileTo(selected, true);
        return;
    }

    QString suggestion;
    if (!selected.isEmpty()) {
        if (isBuiltinProfile(selected)) {
            QMessageBox::information(
                this, QStringLiteral("保存修改"),
                QStringLiteral("内置配置不可覆盖。请使用“另存为…”保存当前修改。"));
        }
        suggestion = selected + QStringLiteral("-custom");
    } else if (!m_currentProfile.isEmpty()
               && m_currentProfile != QStringLiteral("custom")) {
        suggestion = m_currentProfile + QStringLiteral("-custom");
    }
    openSaveAsDialog(suggestion);
}

void KeyboardWidget::openSaveAsDialog(const QString &suggestion)
{
    bool ok = false;
    const QString input = QInputDialog::getText(
        this, QStringLiteral("另存为键盘配置"),
        QStringLiteral("配置名称（允许字母、数字、_ 和 -）："), QLineEdit::Normal,
        suggestion, &ok);
    if (!ok) {
        return;
    }
    const QString name = input.trimmed();
    if (name.isEmpty()) {
        emit actionFailed(QStringLiteral("保存键盘配置失败"), QStringLiteral("配置名称不能为空"));
        return;
    }
    if (!isValidProfileName(name)) {
        emit actionFailed(QStringLiteral("保存键盘配置失败"),
                          QStringLiteral("配置名称只能包含字母、数字、下划线和连字符"));
        return;
    }
    if (isBuiltinProfile(name)) {
        emit actionFailed(QStringLiteral("保存键盘配置失败"),
                          QStringLiteral("不能使用内置配置名：%1").arg(name));
        return;
    }
    const bool existed = isSavedProfile(name);
    if (existed) {
        const auto answer = QMessageBox::question(
            this, QStringLiteral("覆盖配置"),
            QStringLiteral("配置 %1 已存在，是否覆盖？").arg(name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }
    saveProfileTo(name, existed);
}

void KeyboardWidget::saveProfileTo(const QString &name, bool overwriting)
{
    runProfileAction(
        QStringLiteral("SaveKeyboardProfile"), {QVariant(name)},
        QStringLiteral("保存键盘配置失败"),
        [this, name, overwriting](const QJsonObject &reply) {
            const QString returned = reply.value(QStringLiteral("profile")).toString();
            const QString effective = returned.isEmpty() ? name : returned;
            m_selectedProfile = effective;
            m_currentProfile = effective;
            m_pendingSelectProfile = effective;
            updateProfileStatusLabel();
            emit actionSucceeded(
                overwriting ? QStringLiteral("已更新键盘配置：%1").arg(effective)
                            : QStringLiteral("已保存键盘配置：%1").arg(effective));
            refreshProfiles(true);
            emit refreshRequested();
        },
        [this](const QJsonObject &) { refreshProfiles(true); });
}

void KeyboardWidget::deleteSelectedProfile()
{
    const QString name = selectedProfile();
    if (name.isEmpty() || !isSavedProfile(name)) {
        emit actionFailed(QStringLiteral("删除键盘配置失败"),
                          QStringLiteral("只能删除自定义保存的键盘配置（内置配置不可删除）"));
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除键盘配置"),
        QStringLiteral("确定要删除自定义键盘配置 %1？").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    runProfileAction(
        QStringLiteral("DeleteKeyboardProfile"), {QVariant(name)},
        QStringLiteral("删除键盘配置失败"),
        [this, name](const QJsonObject &) {
            if (m_selectedProfile == name) {
                m_selectedProfile.clear();
            }
            m_pendingSelectProfile.clear();
            if (m_currentProfile == name) {
                m_currentProfile = QStringLiteral("custom");
            }
            updateProfileStatusLabel();
            emit actionSucceeded(QStringLiteral("已删除键盘配置：%1").arg(name));
            refreshProfiles(true);
            emit refreshRequested();
        },
        [this](const QJsonObject &) { refreshProfiles(true); });
}

void KeyboardWidget::runProfileAction(
    const QString &method, const QList<QVariant> &args, const QString &errorTitle,
    std::function<void(const QJsonObject &)> onSuccess,
    std::function<void(const QJsonObject &)> onFailure)
{
    if (!m_caller) {
        emit actionFailed(errorTitle, QStringLiteral("未连接 daemon"));
        if (onFailure) {
            onFailure(QJsonObject{});
        }
        return;
    }
    m_caller(method, args,
             [this, errorTitle, onSuccess = std::move(onSuccess),
              onFailure = std::move(onFailure)](const QJsonObject &reply) {
        if (!reply.value(QStringLiteral("ok")).toBool(false)) {
            QString error = reply.value(QStringLiteral("error")).toString();
            if (error.isEmpty()) {
                error = QStringLiteral("未知错误");
            }
            emit actionFailed(errorTitle, error);
            if (onFailure) {
                onFailure(reply);
            }
            return;
        }
        if (onSuccess) {
            onSuccess(reply);
        }
    });
}

QString KeyboardWidget::selectedProfile() const
{
    if (!m_profileCombo || m_profileCombo->currentIndex() < 0) {
        return {};
    }
    return m_profileCombo->currentData().toString();
}

int KeyboardWidget::findProfileIndex(const QString &name) const
{
    if (!m_profileCombo || name.isEmpty()) {
        return -1;
    }
    return m_profileCombo->findData(name);
}

void KeyboardWidget::selectProfileIndex(int index)
{
    if (!m_profileCombo || index < 0 || index >= m_profileCombo->count()) {
        return;
    }
    {
        QSignalBlocker blocker(m_profileCombo);
        m_profileCombo->setCurrentIndex(index);
    }
    m_selectedProfile = m_profileCombo->itemData(index).toString();
}

bool KeyboardWidget::isBuiltinProfile(const QString &name) const
{
    return m_builtinProfiles.contains(name);
}

bool KeyboardWidget::isSavedProfile(const QString &name) const
{
    return m_savedProfiles.contains(name);
}

void KeyboardWidget::updateProfileButtons()
{
    const bool online = m_daemonKnown;
    if (m_profileCombo) {
        m_profileCombo->setEnabled(online && m_profileCombo->count() > 0);
    }
    if (m_saveProfileBtn) {
        m_saveProfileBtn->setEnabled(online);
    }
    if (m_saveAsProfileBtn) {
        m_saveAsProfileBtn->setEnabled(online);
    }
    if (m_deleteProfileBtn) {
        const QString selected = selectedProfile();
        m_deleteProfileBtn->setEnabled(online && !selected.isEmpty()
                                       && isSavedProfile(selected));
    }
}

void KeyboardWidget::updateProfileStatusLabel()
{
    if (!m_profileLabel) {
        return;
    }
    m_profileLabel->setText(profileDisplayName(m_currentProfile));
    if (m_currentProfile.isEmpty()) {
        m_profileLabel->setToolTip(QString());
    } else if (m_currentProfile == QStringLiteral("custom")) {
        const QString base = m_selectedProfile.isEmpty() ? QStringLiteral("无") : m_selectedProfile;
        m_profileLabel->setToolTip(
            QStringLiteral("daemon 当前键盘状态为自定义（未保存）；下拉选中的基础配置：%1").arg(base));
    } else {
        m_profileLabel->setToolTip(
            QStringLiteral("daemon 当前键盘配置：%1").arg(m_currentProfile));
    }
}
