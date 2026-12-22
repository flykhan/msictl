#include "mainwindow.h"

#include "curvewidget.h"
#include "keyboardwidget.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

namespace {

constexpr const char *kDBusService = "org.msictl.Control";
constexpr const char *kDBusPath = "/org/msictl/Control";
constexpr const char *kDBusInterface = "org.msictl.Control";
constexpr int kCallTimeoutMs = 3000;

QJsonObject parseDaemonReply(const QDBusMessage &reply, const QString &method)
{
    if (reply.type() == QDBusMessage::ErrorMessage) {
        QString detail = reply.errorMessage();
        if (detail.isEmpty()) {
            detail = QStringLiteral("D-Bus 调用 %1 失败").arg(method);
        }
        return QJsonObject{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), detail}};
    }
    if (reply.type() != QDBusMessage::ReplyMessage) {
        return QJsonObject{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"),
                            QStringLiteral("D-Bus 调用 %1 未收到回复").arg(method)}};
    }
    const QList<QVariant> replyArgs = reply.arguments();
    if (replyArgs.isEmpty()) {
        return QJsonObject{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"),
                            QStringLiteral("D-Bus 方法 %1 未返回数据").arg(method)}};
    }
    const QString payload = replyArgs.first().toString();
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return QJsonObject{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"),
                            QStringLiteral("daemon 返回无效 JSON：%1")
                                .arg(parseError.errorString())}};
    }
    QJsonObject obj = doc.object();
    if (!obj.contains(QStringLiteral("ok"))) {
        obj.insert(QStringLiteral("ok"), false);
        if (!obj.contains(QStringLiteral("error"))) {
            obj.insert(QStringLiteral("error"), QStringLiteral("daemon 响应缺少 ok 字段"));
        }
    }
    if (!obj.value(QStringLiteral("ok")).toBool(false)) {
        if (obj.value(QStringLiteral("error")).toString().isEmpty()) {
            obj.insert(QStringLiteral("error"), QStringLiteral("未知错误"));
        }
    }
    return obj;
}

QString stringField(const QJsonObject &obj, std::initializer_list<const char *> keys,
                    const QString &fallback = {})
{
    for (const char *key : keys) {
        const QJsonValue value = obj.value(QLatin1String(key));
        if (value.isString()) {
            return value.toString();
        }
        if (value.isDouble()) {
            return QString::number(value.toInt());
        }
    }
    return fallback;
}

int intField(const QJsonObject &obj, std::initializer_list<const char *> keys, int fallback = -1)
{
    for (const char *key : keys) {
        const QJsonValue value = obj.value(QLatin1String(key));
        if (value.isDouble()) {
            return value.toInt();
        }
        if (value.isBool()) {
            return value.toBool() ? 1 : 0;
        }
        if (value.isString()) {
            bool ok = false;
            const int parsed = value.toString().toInt(&ok);
            if (ok) {
                return parsed;
            }
        }
    }
    return fallback;
}

bool boolField(const QJsonObject &obj, std::initializer_list<const char *> keys,
               bool fallback = false)
{
    for (const char *key : keys) {
        const QJsonValue value = obj.value(QLatin1String(key));
        if (value.isBool()) {
            return value.toBool();
        }
        if (value.isDouble()) {
            return value.toInt() != 0;
        }
        if (value.isString()) {
            const QString s = value.toString().trimmed().toLower();
            if (s == QStringLiteral("true") || s == QStringLiteral("1")
                || s == QStringLiteral("on")) {
                return true;
            }
            if (s == QStringLiteral("false") || s == QStringLiteral("0")
                || s == QStringLiteral("off")) {
                return false;
            }
        }
    }
    return fallback;
}

QVector<int> jsonToIntVector(const QJsonArray &array)
{
    QVector<int> out;
    out.reserve(array.size());
    for (const QJsonValue &value : array) {
        out.append(value.toInt());
    }
    return out;
}

QJsonArray intVectorToJson(const QVector<int> &values)
{
    QJsonArray array;
    for (int value : values) {
        array.append(value);
    }
    return array;
}

QString fanModeDisplay(const QString &mode)
{
    if (mode == QStringLiteral("auto")) {
        return QStringLiteral("自动 (auto)");
    }
    if (mode == QStringLiteral("silent")) {
        return QStringLiteral("静音 (silent)");
    }
    if (mode == QStringLiteral("advanced")) {
        return QStringLiteral("高级 (advanced)");
    }
    if (mode.isEmpty() || mode == QStringLiteral("unknown")) {
        return QStringLiteral("未知");
    }
    return mode;
}

QString shiftModeDisplay(const QString &mode)
{
    if (mode == QStringLiteral("eco")) {
        return QStringLiteral("节能 (eco)");
    }
    if (mode == QStringLiteral("comfort")) {
        return QStringLiteral("舒适 (comfort)");
    }
    if (mode == QStringLiteral("sport")) {
        return QStringLiteral("运动 (sport)");
    }
    if (mode == QStringLiteral("turbo")) {
        return QStringLiteral("加速 (turbo)");
    }
    if (mode == QStringLiteral("unspecified") || mode.isEmpty()) {
        return QStringLiteral("未指定");
    }
    if (mode == QStringLiteral("unknown")) {
        return QStringLiteral("未知");
    }
    return mode;
}

QString fanModeFromRaw(int raw)
{
    switch (raw) {
    case 0x0C:
    case 0x0D:
        return QStringLiteral("auto");
    case 0x1D:
        return QStringLiteral("silent");
    case 0x8D:
        return QStringLiteral("advanced");
    default:
        return {};
    }
}

QString shiftModeFromRaw(int raw)
{
    switch (raw) {
    case 0xC2:
        return QStringLiteral("eco");
    case 0xC1:
        return QStringLiteral("comfort");
    case 0xC0:
        return QStringLiteral("sport");
    case 0xC4:
        return QStringLiteral("turbo");
    default:
        return {};
    }
}

QString formatTempRpm(int temp, int rpm)
{
    if (temp < 0 && rpm < 0) {
        return QStringLiteral("—");
    }
    const QString t = temp >= 0 ? QStringLiteral("%1 °C").arg(temp) : QStringLiteral("—");
    const QString r = rpm >= 0 ? QStringLiteral("%1 RPM").arg(rpm) : QStringLiteral("—");
    return QStringLiteral("%1 / %2").arg(t, r);
}

QJsonObject unwrapStatus(const QJsonObject &reply)
{
    if (reply.value(QStringLiteral("status")).isObject()) {
        return reply.value(QStringLiteral("status")).toObject();
    }
    return reply;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("MSIctl 控制中心"));
    setMinimumSize(960, 720);
    resize(1120, 820);

    buildUi();
    setupTray();

    m_statusTimer = new QTimer(this);
    m_statusTimer->setInterval(1000);
    connect(m_statusTimer, &QTimer::timeout, this, &MainWindow::refreshStatus);
    m_statusTimer->start();

    QTimer::singleShot(0, this, &MainWindow::refreshStatus);
    if (!m_tray) {
        // The tray host may not be ready during early session startup.
        QTimer::singleShot(1000, this, [this]() {
            if (!m_tray && QSystemTrayIcon::isSystemTrayAvailable()) {
                setupTray();
                if (m_tray) {
                    refreshStatus();
                }
            }
        });
    }
}

MainWindow::~MainWindow()
{
    if (m_tray) {
        m_tray->hide();
    }
}

void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(8);

    layout->addWidget(buildTopBar());

    m_tabs = new QTabWidget(central);

    auto *fanScroll = new QScrollArea(m_tabs);
    fanScroll->setWidgetResizable(true);
    fanScroll->setFrameShape(QFrame::NoFrame);
    fanScroll->setWidget(buildFanPage());
    m_tabs->addTab(fanScroll, QStringLiteral("风扇"));

    m_keyboardWidget = new KeyboardWidget(m_tabs);
    m_keyboardWidget->setDaemonCaller(
        [this](const QString &method, const QList<QVariant> &args,
               std::function<void(const QJsonObject &)> done) {
            callDaemonAsync(method, args, std::move(done));
        });
    connect(m_keyboardWidget, &KeyboardWidget::actionFailed, this,
            [this](const QString &title, const QString &message) {
                showActionError(title, message);
            });
    connect(m_keyboardWidget, &KeyboardWidget::actionSucceeded, this,
            [this](const QString &message) {
                statusBar()->showMessage(message, 4000);
            });
    connect(m_keyboardWidget, &KeyboardWidget::refreshRequested, this,
            &MainWindow::refreshStatus);
    m_tabs->addTab(m_keyboardWidget, QStringLiteral("键盘"));

    layout->addWidget(m_tabs, 1);
    setCentralWidget(central);
    statusBar()->showMessage(QStringLiteral("就绪"));
}

QWidget *MainWindow::buildTopBar()
{
    auto *bar = new QFrame(this);
    bar->setFrameShape(QFrame::StyledPanel);
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(10, 6, 10, 6);
    row->setSpacing(10);

    m_daemonStatusLabel = new QLabel(QStringLiteral("正在连接 daemon…"), bar);
    m_daemonStatusLabel->setMinimumWidth(150);
    m_daemonStatusLabel->setStyleSheet(QStringLiteral("color:#6b7280;font-weight:600;"));
    row->addWidget(m_daemonStatusLabel);

    m_daemonDetailLabel = new QLabel(bar);
    m_daemonDetailLabel->setStyleSheet(QStringLiteral("color:gray;"));
    row->addWidget(m_daemonDetailLabel, 1);

    auto *refreshBtn = new QPushButton(QStringLiteral("刷新"), bar);
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::refreshStatus);
    row->addWidget(refreshBtn);

    return bar;
}

QWidget *MainWindow::buildFanPage()
{
    auto *page = new QWidget;
    auto *root = new QVBoxLayout(page);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(10);

    // ---- Status panel ----
    auto *statusGroup = new QGroupBox(QStringLiteral("风扇状态"), page);
    auto *sg = new QGridLayout(statusGroup);
    sg->setHorizontalSpacing(18);
    sg->setVerticalSpacing(6);

    auto makeValueLabel = [&](QLabel *&target) {
        target = new QLabel(QStringLiteral("—"), statusGroup);
        target->setTextInteractionFlags(Qt::TextSelectableByMouse);
        QFont f = target->font();
        f.setBold(true);
        target->setFont(f);
    };
    makeValueLabel(m_firmwareLabel);
    makeValueLabel(m_cpuStatusLabel);
    makeValueLabel(m_gpuStatusLabel);
    makeValueLabel(m_fanModeLabel);
    makeValueLabel(m_shiftModeLabel);
    makeValueLabel(m_coolerLabel);

    sg->addWidget(new QLabel(QStringLiteral("固件："), statusGroup), 0, 0);
    sg->addWidget(m_firmwareLabel, 0, 1);
    sg->addWidget(new QLabel(QStringLiteral("当前风扇模式："), statusGroup), 0, 2);
    sg->addWidget(m_fanModeLabel, 0, 3);
    sg->addWidget(new QLabel(QStringLiteral("Shift 模式："), statusGroup), 0, 4);
    sg->addWidget(m_shiftModeLabel, 0, 5);

    sg->addWidget(new QLabel(QStringLiteral("CPU 温度 / 转速："), statusGroup), 1, 0);
    sg->addWidget(m_cpuStatusLabel, 1, 1);
    sg->addWidget(new QLabel(QStringLiteral("GPU 温度 / 转速："), statusGroup), 1, 2);
    sg->addWidget(m_gpuStatusLabel, 1, 3);
    sg->addWidget(new QLabel(QStringLiteral("Cooler Boost："), statusGroup), 1, 4);
    sg->addWidget(m_coolerLabel, 1, 5);

    sg->setColumnStretch(1, 1);
    sg->setColumnStretch(3, 1);
    sg->setColumnStretch(5, 1);
    root->addWidget(statusGroup);

    // ---- Fan controls ----
    auto *controlsGroup = new QGroupBox(QStringLiteral("风扇控制"), page);
    auto *cgl = new QGridLayout(controlsGroup);
    cgl->setHorizontalSpacing(8);
    cgl->setVerticalSpacing(8);

    cgl->addWidget(new QLabel(QStringLiteral("风扇模式："), controlsGroup), 0, 0);
    auto *modeRow = new QHBoxLayout;
    modeRow->setSpacing(6);
    m_modeGroup = new QButtonGroup(this);
    m_modeGroup->setExclusive(true);
    m_modeAutoBtn = new QPushButton(QStringLiteral("自动"), controlsGroup);
    m_modeSilentBtn = new QPushButton(QStringLiteral("静音"), controlsGroup);
    m_modeAdvancedBtn = new QPushButton(QStringLiteral("高级"), controlsGroup);
    for (QPushButton *btn : {m_modeAutoBtn, m_modeSilentBtn, m_modeAdvancedBtn}) {
        btn->setCheckable(true);
        btn->setMinimumWidth(72);
        m_modeGroup->addButton(btn);
        modeRow->addWidget(btn);
    }
    modeRow->addStretch();
    cgl->addLayout(modeRow, 0, 1);
    connect(m_modeAutoBtn, &QPushButton::clicked, this,
            [this]() { applyFanMode(QStringLiteral("auto")); });
    connect(m_modeSilentBtn, &QPushButton::clicked, this,
            [this]() { applyFanMode(QStringLiteral("silent")); });
    connect(m_modeAdvancedBtn, &QPushButton::clicked, this,
            [this]() { applyFanMode(QStringLiteral("advanced")); });

    m_coolerCheck = new QCheckBox(QStringLiteral("Cooler Boost"), controlsGroup);
    m_coolerCheck->setToolTip(QStringLiteral("开启/关闭强力散热（Cooler Boost）"));
    connect(m_coolerCheck, &QCheckBox::clicked, this, &MainWindow::applyCoolerBoost);
    cgl->addWidget(m_coolerCheck, 0, 2);

    m_restoreAutoBtn = new QPushButton(QStringLiteral("恢复自动"), controlsGroup);
    m_restoreAutoBtn->setToolTip(QStringLiteral("切回自动风扇模式并关闭 Cooler Boost"));
    connect(m_restoreAutoBtn, &QPushButton::clicked, this, &MainWindow::restoreAuto);
    cgl->addWidget(m_restoreAutoBtn, 0, 3);

    cgl->addWidget(new QLabel(QStringLiteral("Shift 模式："), controlsGroup), 1, 0);
    m_shiftCombo = new QComboBox(controlsGroup);
    m_shiftCombo->addItem(QStringLiteral("节能 (eco)"), QStringLiteral("eco"));
    m_shiftCombo->addItem(QStringLiteral("舒适 (comfort)"), QStringLiteral("comfort"));
    m_shiftCombo->addItem(QStringLiteral("运动 (sport)"), QStringLiteral("sport"));
    m_shiftCombo->addItem(QStringLiteral("加速 (turbo)"), QStringLiteral("turbo"));
    connect(m_shiftCombo, qOverload<int>(&QComboBox::activated), this,
            &MainWindow::applyShiftMode);
    cgl->addWidget(m_shiftCombo, 1, 1);

    auto *shiftHint = new QLabel(QStringLiteral("Shift 模式由 EC 控制性能档位，选择后立即生效。"),
                                 controlsGroup);
    shiftHint->setStyleSheet(QStringLiteral("color:gray;"));
    cgl->addWidget(shiftHint, 1, 2, 1, 2);
    cgl->setColumnStretch(1, 1);
    root->addWidget(controlsGroup);

    // ---- Fan curve editor ----
    auto *curveGroup = new QGroupBox(QStringLiteral("风扇曲线"), page);
    auto *curveLayout = new QVBoxLayout(curveGroup);
    curveLayout->setSpacing(8);

    auto *curveRow = new QHBoxLayout;
    curveRow->setSpacing(12);
    m_curveWidget = new CurveWidget(curveGroup);
    m_curveWidget->setMinimumSize(340, 230);
    curveRow->addWidget(m_curveWidget, 1);
    connect(m_curveWidget, &CurveWidget::curvesChanged, this, &MainWindow::onCurveDragged);

    auto *editor = new QWidget(curveGroup);
    auto *edLayout = new QVBoxLayout(editor);
    edLayout->setContentsMargins(0, 0, 0, 0);
    edLayout->setSpacing(6);

    auto *presetRow = new QHBoxLayout;
    presetRow->setSpacing(6);
    presetRow->addWidget(new QLabel(QStringLiteral("预设："), editor));
    m_presetCombo = new QComboBox(editor);
    m_presetCombo->addItem(QStringLiteral("静音 (silent)"), QStringLiteral("silent"));
    m_presetCombo->addItem(QStringLiteral("均衡 (balanced)"), QStringLiteral("balanced"));
    m_presetCombo->addItem(QStringLiteral("性能 (performance)"), QStringLiteral("performance"));
    m_presetCombo->addItem(QStringLiteral("最大 (max)"), QStringLiteral("max"));
    m_presetCombo->setCurrentIndex(1);
    presetRow->addWidget(m_presetCombo, 1);
    auto *presetBtn = new QPushButton(QStringLiteral("应用预设"), editor);
    presetBtn->setToolTip(QStringLiteral("按预设转速替换两路速度点（保留当前温度点）并切到 Advanced"));
    connect(presetBtn, &QPushButton::clicked, this, &MainWindow::applyPreset);
    presetRow->addWidget(presetBtn);
    edLayout->addLayout(presetRow);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(4);
    grid->setVerticalSpacing(4);
    auto makeSpin = [&](int min, int max, int value) {
        auto *spin = new QSpinBox(editor);
        spin->setRange(min, max);
        spin->setValue(value);
        spin->setAlignment(Qt::AlignCenter);
        spin->setFixedWidth(56);
        connect(spin, qOverload<int>(&QSpinBox::valueChanged), this,
                [this](int) { onSpinChanged(); });
        return spin;
    };
    auto makeRowLabel = [&](const QString &text) {
        auto *label = new QLabel(text, editor);
        label->setMinimumWidth(84);
        return label;
    };

    grid->addWidget(makeRowLabel(QStringLiteral("CPU 温度 °C")), 0, 0);
    for (int i = 0; i < 6; ++i) {
        m_cpuTempSpins[static_cast<size_t>(i)] = makeSpin(30, 100, 45 + i * 10);
        grid->addWidget(m_cpuTempSpins[static_cast<size_t>(i)], 0, i + 1);
    }
    grid->addWidget(makeRowLabel(QStringLiteral("CPU 转速 %")), 1, 0);
    for (int i = 0; i < 7; ++i) {
        m_cpuSpeedSpins[static_cast<size_t>(i)] = makeSpin(0, 100, 35);
        grid->addWidget(m_cpuSpeedSpins[static_cast<size_t>(i)], 1, i + 1);
    }
    grid->addWidget(makeRowLabel(QStringLiteral("GPU 温度 °C")), 2, 0);
    for (int i = 0; i < 6; ++i) {
        m_gpuTempSpins[static_cast<size_t>(i)] = makeSpin(30, 100, 45 + i * 10);
        grid->addWidget(m_gpuTempSpins[static_cast<size_t>(i)], 2, i + 1);
    }
    grid->addWidget(makeRowLabel(QStringLiteral("GPU 转速 %")), 3, 0);
    for (int i = 0; i < 7; ++i) {
        m_gpuSpeedSpins[static_cast<size_t>(i)] = makeSpin(0, 100, 0);
        grid->addWidget(m_gpuSpeedSpins[static_cast<size_t>(i)], 3, i + 1);
    }
    grid->setColumnStretch(8, 1);
    edLayout->addLayout(grid);
    edLayout->addStretch();
    curveRow->addWidget(editor);
    curveLayout->addLayout(curveRow);

    auto *safety = new QLabel(
        QStringLiteral("⚠ 写入风扇曲线有风险：温度点必须严格递增，转速请保持合理梯度；"
                       "daemon 自带温度看门狗，但仍请谨慎操作。可直接拖动曲线上的圆点调整转速。"),
        curveGroup);
    safety->setWordWrap(true);
    safety->setStyleSheet(QStringLiteral("color:#d97706;"));
    curveLayout->addWidget(safety);

    auto *btnRow = new QHBoxLayout;
    btnRow->setSpacing(6);
    auto *readBtn = new QPushButton(QStringLiteral("读取曲线"), curveGroup);
    auto *applyAdvBtn = new QPushButton(QStringLiteral("应用并切到 Advanced"), curveGroup);
    auto *applyKeepBtn = new QPushButton(QStringLiteral("应用但不切模式"), curveGroup);
    connect(readBtn, &QPushButton::clicked, this, [this]() { readCurve(false); });
    connect(applyAdvBtn, &QPushButton::clicked, this, [this]() { applyCurve(true); });
    connect(applyKeepBtn, &QPushButton::clicked, this, [this]() { applyCurve(false); });
    btnRow->addWidget(readBtn);
    btnRow->addWidget(applyAdvBtn);
    btnRow->addWidget(applyKeepBtn);
    btnRow->addStretch();
    btnRow->addWidget(new QLabel(QStringLiteral("定速 %："), curveGroup));
    m_flatSpeedSpin = new QSpinBox(curveGroup);
    m_flatSpeedSpin->setRange(0, 100);
    m_flatSpeedSpin->setValue(50);
    m_flatSpeedSpin->setFixedWidth(64);
    btnRow->addWidget(m_flatSpeedSpin);
    auto *flatBtn = new QPushButton(QStringLiteral("定速应用"), curveGroup);
    flatBtn->setToolTip(QStringLiteral("以固定转速生成平直曲线并切到 Advanced"));
    connect(flatBtn, &QPushButton::clicked, this, &MainWindow::applyFlatSpeed);
    btnRow->addWidget(flatBtn);
    curveLayout->addLayout(btnRow);

    root->addWidget(curveGroup);
    root->addStretch();

    setCurveEditor({45, 55, 65, 75, 85, 95}, {35, 40, 50, 60, 70, 80, 90},
                   {45, 55, 65, 75, 85, 95}, {0, 30, 40, 50, 60, 70, 80});

    return page;
}

void MainWindow::setupTray()
{
    if (m_tray || !QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    m_tray = new QSystemTrayIcon(makeTrayIcon(), this);
    m_tray->setToolTip(QStringLiteral("MSIctl 控制中心"));

    auto *menu = new QMenu(this);
    auto *showAction = menu->addAction(QStringLiteral("显示窗口"));
    connect(showAction, &QAction::triggered, this, &MainWindow::showWindow);
    menu->addSeparator();

    m_trayAutoAction = menu->addAction(QStringLiteral("自动风扇模式"));
    connect(m_trayAutoAction, &QAction::triggered, this,
            [this]() { applyFanMode(QStringLiteral("auto")); });

    m_trayCoolerAction = menu->addAction(QStringLiteral("Cooler Boost"));
    m_trayCoolerAction->setCheckable(true);
    connect(m_trayCoolerAction, &QAction::triggered, this, &MainWindow::applyCoolerBoost);

    m_trayKbOffAction = menu->addAction(QStringLiteral("关闭键盘背光"));
    connect(m_trayKbOffAction, &QAction::triggered, this, [this]() {
        callDaemonAsync(QStringLiteral("KeyboardOff"), {}, [this](const QJsonObject &reply) {
            if (!replyOk(reply)) {
                showActionError(QStringLiteral("关闭键盘背光失败"), replyError(reply));
                return;
            }
            statusBar()->showMessage(QStringLiteral("键盘背光已关闭"), 3000);
            refreshStatus();
        });
    });

    menu->addSeparator();
    auto *quitAction = menu->addAction(QStringLiteral("退出"));
    connect(quitAction, &QAction::triggered, this, &MainWindow::quitApplication);

    m_tray->setContextMenu(menu);
    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger
                    || reason == QSystemTrayIcon::DoubleClick) {
                    showWindow();
                }
            });
    m_tray->show();
}

QIcon MainWindow::makeTrayIcon() const
{
    return applicationIcon();
}

QIcon MainWindow::applicationIcon()
{
    QIcon icon;
    static const char *const kSizes[] = {"16", "24", "32", "48", "64", "128", "256", "512"};
    for (const char *size : kSizes) {
        const QString path = QStringLiteral(":/icons/msictl-%1.png").arg(QLatin1String(size));
        if (QFile::exists(path)) {
            icon.addFile(path);
        }
    }
    if (!icon.isNull()) {
        return icon;
    }

    // Fallback when the Qt resource is not compiled in.
    auto render = [](int size) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF circle(1.0, 1.0, size - 2.0, size - 2.0);
        p.setPen(QPen(QColor(0x38, 0xbd, 0xf8), qMax(1.5, size / 32.0)));
        p.setBrush(QColor(0x11, 0x18, 0x27));
        p.drawEllipse(circle);
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(qRound(size * 0.56));
        p.setFont(f);
        p.setPen(QColor(0x38, 0xbd, 0xf8));
        p.drawText(QRectF(0.0, 0.0, size, size), Qt::AlignCenter, QStringLiteral("M"));
        return pixmap;
    };

    icon.addPixmap(render(22));
    icon.addPixmap(render(32));
    icon.addPixmap(render(64));
    return icon;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!m_quitRequested && m_tray && m_tray->isVisible()) {
        event->ignore();
        hide();
        if (!m_trayHintShown) {
            m_trayHintShown = true;
            m_tray->showMessage(
                QStringLiteral("msictl-gui"),
                QStringLiteral("窗口已隐藏到系统托盘，点击托盘图标可重新打开。"),
                QSystemTrayIcon::Information, 3000);
        }
        return;
    }
    event->accept();
}

void MainWindow::showWindow()
{
    showFromHotkey();
}

void MainWindow::showFromHotkey()
{
    if (isMinimized()) {
        setWindowState(windowState() & ~Qt::WindowMinimized);
    }
    showNormal();
    raise();
    activateWindow();
    if (QWindow *handle = windowHandle()) {
        handle->requestActivate();
    }
}

void MainWindow::quitApplication()
{
    m_quitRequested = true;
    if (m_tray) {
        m_tray->hide();
    }
    QApplication::quit();
}

QJsonObject MainWindow::callDaemon(const QString &method, const QList<QVariant> &args)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    QDBusInterface iface(QString::fromLatin1(kDBusService), QString::fromLatin1(kDBusPath),
                         QString::fromLatin1(kDBusInterface), bus);
    if (!iface.isValid()) {
        QString detail = bus.lastError().message();
        if (detail.isEmpty()) {
            detail = QStringLiteral("无法创建 D-Bus 接口代理");
        }
        return QJsonObject{{QStringLiteral("ok"), false},
                           {QStringLiteral("error"), detail}};
    }
    iface.setTimeout(kCallTimeoutMs);
    const QDBusMessage reply = iface.callWithArgumentList(QDBus::Block, method, args);
    return parseDaemonReply(reply, method);
}

void MainWindow::callDaemonAsync(const QString &method, const QList<QVariant> &args,
                                 DaemonCallback onDone)
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(kDBusService), QString::fromLatin1(kDBusPath),
        QString::fromLatin1(kDBusInterface), method);
    message.setArguments(args);
    const QDBusPendingCall pending = QDBusConnection::systemBus().asyncCall(message, kCallTimeoutMs);
    auto *watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [method, onDone = std::move(onDone)](QDBusPendingCallWatcher *callWatcher) {
                const QJsonObject reply = parseDaemonReply(callWatcher->reply(), method);
                callWatcher->deleteLater();
                if (onDone) {
                    onDone(reply);
                }
            });
}

bool MainWindow::replyOk(const QJsonObject &reply)
{
    return reply.value(QStringLiteral("ok")).toBool(false);
}

QString MainWindow::replyError(const QJsonObject &reply)
{
    const QString error = reply.value(QStringLiteral("error")).toString();
    return error.isEmpty() ? QStringLiteral("未知错误") : error;
}

void MainWindow::showActionError(const QString &title, const QString &message)
{
    QMessageBox::warning(this, title, message);
}

void MainWindow::refreshStatus()
{
    if (m_statusPending) {
        return;
    }
    m_statusPending = true;

    // Never block the UI thread on status polling; use an asynchronous call.
    const QDBusMessage message = QDBusMessage::createMethodCall(
        QString::fromLatin1(kDBusService), QString::fromLatin1(kDBusPath),
        QString::fromLatin1(kDBusInterface), QStringLiteral("Status"));
    const QDBusPendingCall pending = QDBusConnection::systemBus().asyncCall(message, kCallTimeoutMs);
    auto *watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher *callWatcher) {
                m_statusPending = false;
                const QJsonObject reply =
                    parseDaemonReply(callWatcher->reply(), QStringLiteral("Status"));
                callWatcher->deleteLater();

                const bool wasOnline = m_online;
                if (!replyOk(reply)) {
                    setDaemonOnline(false, replyError(reply));
                    return;
                }
                setDaemonOnline(true, QStringLiteral("系统总线已连接 · 更新于 %1")
                                          .arg(QTime::currentTime().toString(
                                              QStringLiteral("HH:mm:ss"))));
                updateFanStatus(reply);
                updateKeyboardStatus(reply);
                if (!wasOnline) {
                    readCurve(true);
                }
            });
}

void MainWindow::setDaemonOnline(bool online, const QString &detail)
{
    m_online = online;
    if (online) {
        m_daemonStatusLabel->setText(QStringLiteral("daemon 已连接"));
        m_daemonStatusLabel->setStyleSheet(QStringLiteral("color:#16a34a;font-weight:600;"));
        m_daemonDetailLabel->setText(detail);
        m_daemonDetailLabel->setToolTip(QString());
        return;
    }

    m_daemonStatusLabel->setText(QStringLiteral("daemon 未运行"));
    m_daemonStatusLabel->setStyleSheet(QStringLiteral("color:#dc2626;font-weight:600;"));
    m_daemonDetailLabel->setText(QStringLiteral("请确认 msictl-daemon 系统服务正在运行"));
    m_daemonDetailLabel->setToolTip(detail);

    for (QLabel *label : {m_firmwareLabel, m_cpuStatusLabel, m_gpuStatusLabel,
                          m_fanModeLabel, m_shiftModeLabel, m_coolerLabel}) {
        if (label) {
            label->setText(QStringLiteral("—"));
        }
    }
    if (m_modeGroup) {
        const bool wasExclusive = m_modeGroup->exclusive();
        m_modeGroup->setExclusive(false);
        for (QAbstractButton *button : m_modeGroup->buttons()) {
            button->setChecked(false);
        }
        m_modeGroup->setExclusive(wasExclusive);
    }
    if (m_coolerCheck) {
        QSignalBlocker blocker(m_coolerCheck);
        m_coolerCheck->setChecked(false);
    }
    if (m_shiftCombo) {
        QSignalBlocker blocker(m_shiftCombo);
        m_shiftCombo->setCurrentIndex(-1);
    }
    if (m_keyboardWidget) {
        m_keyboardWidget->setKeyboardStatus(false, -1, false);
        m_keyboardWidget->setKeyboardProfile(QString());
    }
    updateTrayState(false);
}

void MainWindow::updateFanStatus(const QJsonObject &reply)
{
    const QJsonObject status = unwrapStatus(reply);

    const QString firmware = stringField(status, {"firmware", "ec_firmware", "ecFirmware"},
                                         QStringLiteral("—"));
    // FanStatus::toJson() nests readings as "cpu":{"temp":..,"rpm":..} and
    // "gpu":{...}; flat keys are accepted as a fallback for compatibility.
    int cpuTemp = -1;
    int cpuRpm = -1;
    int gpuTemp = -1;
    int gpuRpm = -1;
    if (status.value(QStringLiteral("cpu")).isObject()) {
        const QJsonObject cpu = status.value(QStringLiteral("cpu")).toObject();
        cpuTemp = intField(cpu, {"temp", "temperature"}, -1);
        cpuRpm = intField(cpu, {"rpm", "fan_rpm"}, -1);
    }
    if (status.value(QStringLiteral("gpu")).isObject()) {
        const QJsonObject gpu = status.value(QStringLiteral("gpu")).toObject();
        gpuTemp = intField(gpu, {"temp", "temperature"}, -1);
        gpuRpm = intField(gpu, {"rpm", "fan_rpm"}, -1);
    }
    if (cpuTemp < 0) {
        cpuTemp = intField(status, {"cpu_temp", "cpuTemp", "cpu_temperature"}, -1);
    }
    if (gpuTemp < 0) {
        gpuTemp = intField(status, {"gpu_temp", "gpuTemp", "gpu_temperature"}, -1);
    }
    if (cpuRpm < 0) {
        cpuRpm = intField(status, {"cpu_rpm", "cpuRpm", "cpu_fan_rpm"}, -1);
    }
    if (gpuRpm < 0) {
        gpuRpm = intField(status, {"gpu_rpm", "gpuRpm", "gpu_fan_rpm"}, -1);
    }

    QString fanMode = stringField(status, {"fan_mode", "fanMode"}).toLower();
    if (fanMode.isEmpty()) {
        fanMode = fanModeFromRaw(intField(status, {"fan_mode_raw", "fanModeRaw"}, -1));
    }
    QString shiftMode = stringField(status, {"shift_mode", "shiftMode"}).toLower();
    if (shiftMode.isEmpty()) {
        shiftMode = shiftModeFromRaw(intField(status, {"shift_mode_raw", "shiftModeRaw"}, -1));
    }
    const bool coolerBoost = boolField(status, {"cooler_boost", "coolerBoost"}, false);

    auto setTextIfChanged = [](QLabel *label, const QString &text) {
        if (label && label->text() != text) {
            label->setText(text);
        }
    };
    setTextIfChanged(m_firmwareLabel, firmware.isEmpty() ? QStringLiteral("—") : firmware);
    setTextIfChanged(m_cpuStatusLabel, formatTempRpm(cpuTemp, cpuRpm));
    setTextIfChanged(m_gpuStatusLabel, formatTempRpm(gpuTemp, gpuRpm));
    setTextIfChanged(m_fanModeLabel, fanModeDisplay(fanMode));
    setTextIfChanged(m_shiftModeLabel, shiftModeDisplay(shiftMode));
    setTextIfChanged(m_coolerLabel, coolerBoost ? QStringLiteral("开启") : QStringLiteral("关闭"));

    const bool autoMode = fanMode == QStringLiteral("auto");
    const bool silentMode = fanMode == QStringLiteral("silent");
    const bool advancedMode = fanMode == QStringLiteral("advanced");
    if (autoMode || silentMode || advancedMode) {
        if (m_modeAutoBtn->isChecked() != autoMode)
            m_modeAutoBtn->setChecked(autoMode);
        if (m_modeSilentBtn->isChecked() != silentMode)
            m_modeSilentBtn->setChecked(silentMode);
        if (m_modeAdvancedBtn->isChecked() != advancedMode)
            m_modeAdvancedBtn->setChecked(advancedMode);
    } else if (m_modeGroup) {
        const bool wasExclusive = m_modeGroup->exclusive();
        m_modeGroup->setExclusive(false);
        for (QAbstractButton *button : m_modeGroup->buttons()) {
            button->setChecked(false);
        }
        m_modeGroup->setExclusive(wasExclusive);
    }

    if (m_coolerCheck) {
        if (m_coolerCheck->isChecked() != coolerBoost) {
            QSignalBlocker blocker(m_coolerCheck);
            m_coolerCheck->setChecked(coolerBoost);
        }
    }

    if (m_shiftCombo) {
        const int index = m_shiftCombo->findData(shiftMode);
        if (m_shiftCombo->currentIndex() != index) {
            QSignalBlocker blocker(m_shiftCombo);
            m_shiftCombo->setCurrentIndex(index);
        }
    }

    updateTrayState(coolerBoost);
}

void MainWindow::updateKeyboardStatus(const QJsonObject &reply)
{
    if (!m_keyboardWidget) {
        return;
    }

    QJsonObject root = reply;
    if (root.value(QStringLiteral("status")).isObject()) {
        root = root.value(QStringLiteral("status")).toObject();
    }
    QJsonObject kb;
    if (root.value(QStringLiteral("keyboard")).isObject()) {
        kb = root.value(QStringLiteral("keyboard")).toObject();
    } else if (reply.value(QStringLiteral("keyboard")).isObject()) {
        kb = reply.value(QStringLiteral("keyboard")).toObject();
    }

    bool known = false;
    bool connected = false;
    int brightness = -1;
    QString profile;

    if (!kb.isEmpty()) {
        if (kb.contains(QStringLiteral("connected"))
            || kb.contains(QStringLiteral("is_connected"))) {
            connected = boolField(kb, {"connected", "is_connected"}, false);
            known = true;
        }
        if (kb.contains(QStringLiteral("brightness")) || kb.contains(QStringLiteral("bright"))) {
            brightness = intField(kb, {"brightness", "bright"}, -1);
            known = true;
        }
        if (kb.contains(QStringLiteral("profile"))) {
            profile = kb.value(QStringLiteral("profile")).toString();
        }
    } else {
        if (root.contains(QStringLiteral("keyboard_connected"))
            || root.contains(QStringLiteral("kb_connected"))
            || root.contains(QStringLiteral("keyboardConnected"))) {
            connected = boolField(root, {"keyboard_connected", "kb_connected", "keyboardConnected"},
                                  false);
            known = true;
        }
        if (root.contains(QStringLiteral("keyboard_brightness"))
            || root.contains(QStringLiteral("kb_brightness"))
            || root.contains(QStringLiteral("keyboardBrightness"))) {
            brightness = intField(root, {"keyboard_brightness", "kb_brightness",
                                         "keyboardBrightness"}, -1);
            known = true;
        }
    }
    if (profile.isEmpty()
        && (root.contains(QStringLiteral("keyboard_profile"))
            || root.contains(QStringLiteral("kb_profile"))
            || root.contains(QStringLiteral("keyboardProfile")))) {
        profile = stringField(root, {"keyboard_profile", "kb_profile", "keyboardProfile"});
    }

    m_keyboardWidget->setKeyboardStatus(connected, brightness, known);
    m_keyboardWidget->setKeyboardProfile(profile);
}

void MainWindow::updateTrayState(bool coolerBoost)
{
    if (m_trayCoolerAction) {
        QSignalBlocker blocker(m_trayCoolerAction);
        m_trayCoolerAction->setChecked(coolerBoost);
    }
}

void MainWindow::applyFanMode(const QString &mode)
{
    callDaemonAsync(QStringLiteral("SetFanMode"), {QVariant(mode)},
                    [this, mode](const QJsonObject &reply) {
                        if (!replyOk(reply)) {
                            showActionError(QStringLiteral("设置风扇模式失败"), replyError(reply));
                            refreshStatus();
                            return;
                        }
                        statusBar()->showMessage(
                            QStringLiteral("风扇模式已切换为：%1").arg(fanModeDisplay(mode)), 3000);
                        refreshStatus();
                    });
}

void MainWindow::applyCoolerBoost(bool on)
{
    callDaemonAsync(QStringLiteral("SetCoolerBoost"), {QVariant(on)},
                    [this, on](const QJsonObject &reply) {
                        if (!replyOk(reply)) {
                            showActionError(QStringLiteral("设置 Cooler Boost 失败"), replyError(reply));
                            refreshStatus();
                            return;
                        }
                        statusBar()->showMessage(on ? QStringLiteral("Cooler Boost 已开启")
                                                    : QStringLiteral("Cooler Boost 已关闭"),
                                                 3000);
                        refreshStatus();
                    });
}

void MainWindow::applyShiftMode(int index)
{
    const QString mode = m_shiftCombo->itemData(index).toString();
    if (mode.isEmpty()) {
        return;
    }
    const QString label = m_shiftCombo->itemText(index);
    callDaemonAsync(QStringLiteral("SetShiftMode"), {QVariant(mode)},
                    [this, label](const QJsonObject &reply) {
                        if (!replyOk(reply)) {
                            showActionError(QStringLiteral("设置 Shift 模式失败"), replyError(reply));
                            refreshStatus();
                            return;
                        }
                        statusBar()->showMessage(
                            QStringLiteral("Shift 模式已切换为：%1").arg(label), 3000);
                        refreshStatus();
                    });
}

void MainWindow::restoreAuto()
{
    callDaemonAsync(QStringLiteral("SetFanMode"), {QVariant(QStringLiteral("auto"))},
                    [this](const QJsonObject &modeReply) {
                        if (!replyOk(modeReply)) {
                            showActionError(QStringLiteral("恢复自动失败"), replyError(modeReply));
                            refreshStatus();
                            return;
                        }
                        callDaemonAsync(QStringLiteral("SetCoolerBoost"), {QVariant(false)},
                                        [this](const QJsonObject &boostReply) {
                                            if (!replyOk(boostReply)) {
                                                showActionError(
                                                    QStringLiteral("恢复自动失败"),
                                                    QStringLiteral("风扇模式已切回自动，但关闭 "
                                                                   "Cooler Boost 失败：%1")
                                                        .arg(replyError(boostReply)));
                                                refreshStatus();
                                                return;
                                            }
                                            statusBar()->showMessage(
                                                QStringLiteral("已恢复自动风扇模式并关闭 Cooler Boost"),
                                                4000);
                                            refreshStatus();
                                        });
                    });
}

void MainWindow::readCurve(bool silent)
{
    callDaemonAsync(QStringLiteral("GetFanCurve"), {},
                    [this, silent](const QJsonObject &reply) {
                        if (!replyOk(reply)) {
                            if (!silent) {
                                showActionError(QStringLiteral("读取曲线失败"), replyError(reply));
                            }
                            return;
                        }

                        const QJsonObject cpu = reply.value(QStringLiteral("cpu")).toObject();
                        const QJsonObject gpu = reply.value(QStringLiteral("gpu")).toObject();
                        const QVector<int> cpuTemps =
                            jsonToIntVector(cpu.value(QStringLiteral("temps")).toArray());
                        const QVector<int> cpuSpeeds =
                            jsonToIntVector(cpu.value(QStringLiteral("speeds")).toArray());
                        const QVector<int> gpuTemps =
                            jsonToIntVector(gpu.value(QStringLiteral("temps")).toArray());
                        const QVector<int> gpuSpeeds =
                            jsonToIntVector(gpu.value(QStringLiteral("speeds")).toArray());

                        if (cpuTemps.size() != 6 || cpuSpeeds.size() != 7 || gpuTemps.size() != 6
                            || gpuSpeeds.size() != 7) {
                            if (!silent) {
                                showActionError(QStringLiteral("读取曲线失败"),
                                                QStringLiteral("daemon 返回的风扇曲线格式无效"));
                            }
                            return;
                        }

                        setCurveEditor(cpuTemps, cpuSpeeds, gpuTemps, gpuSpeeds);
                        if (!silent) {
                            statusBar()->showMessage(QStringLiteral("已读取当前风扇曲线"), 3000);
                        }
                    });
}

void MainWindow::applyCurve(bool advanced)
{
    QVector<int> cpuTemps;
    QVector<int> cpuSpeeds;
    QVector<int> gpuTemps;
    QVector<int> gpuSpeeds;
    QString error;
    if (!collectCurve(cpuTemps, cpuSpeeds, gpuTemps, gpuSpeeds, &error)) {
        showActionError(QStringLiteral("曲线无效"), error);
        return;
    }

    const QJsonObject cpu{{QStringLiteral("temps"), intVectorToJson(cpuTemps)},
                          {QStringLiteral("speeds"), intVectorToJson(cpuSpeeds)}};
    const QJsonObject gpu{{QStringLiteral("temps"), intVectorToJson(gpuTemps)},
                          {QStringLiteral("speeds"), intVectorToJson(gpuSpeeds)}};
    const QString cpuJson = QString::fromUtf8(QJsonDocument(cpu).toJson(QJsonDocument::Compact));
    const QString gpuJson = QString::fromUtf8(QJsonDocument(gpu).toJson(QJsonDocument::Compact));

    callDaemonAsync(QStringLiteral("SetFanCurve"),
                    {QVariant(cpuJson), QVariant(gpuJson), QVariant(advanced)},
                    [this, advanced](const QJsonObject &reply) {
                        if (!replyOk(reply)) {
                            showActionError(QStringLiteral("应用曲线失败"), replyError(reply));
                            return;
                        }
                        statusBar()->showMessage(
                            advanced ? QStringLiteral("曲线已应用并切换到 Advanced")
                                     : QStringLiteral("曲线已应用（未切换风扇模式）"),
                            4000);
                        refreshStatus();
                    });
}

void MainWindow::applyPreset()
{
    const QString preset = m_presetCombo->currentData().toString();
    QVector<int> cpuTemps;
    QVector<int> cpuSpeeds;
    QVector<int> gpuTemps;
    QVector<int> gpuSpeeds;

    // Must match FanCurve::preset() in core/types.cpp exactly.
    if (preset == QStringLiteral("silent")) {
        cpuTemps = {40, 50, 60, 70, 80, 90};
        gpuTemps = {40, 50, 60, 70, 80, 90};
        cpuSpeeds = {25, 25, 30, 40, 55, 75, 90};
        gpuSpeeds = {0, 0, 0, 20, 35, 50, 65};
    } else if (preset == QStringLiteral("balanced")) {
        cpuTemps = {45, 55, 65, 75, 85, 95};
        gpuTemps = {45, 55, 65, 75, 85, 95};
        cpuSpeeds = {30, 35, 45, 60, 75, 90, 100};
        gpuSpeeds = {0, 15, 30, 45, 60, 80, 100};
    } else if (preset == QStringLiteral("performance")) {
        cpuTemps = {40, 50, 60, 70, 80, 90};
        gpuTemps = {40, 50, 60, 70, 80, 90};
        cpuSpeeds = {40, 45, 55, 70, 85, 95, 100};
        gpuSpeeds = {20, 30, 45, 60, 75, 90, 100};
    } else {
        cpuTemps = {40, 50, 60, 70, 80, 90};
        gpuTemps = {40, 50, 60, 70, 80, 90};
        cpuSpeeds = {100, 100, 100, 100, 100, 100, 100};
        gpuSpeeds = {100, 100, 100, 100, 100, 100, 100};
    }

    setCurveEditor(cpuTemps, cpuSpeeds, gpuTemps, gpuSpeeds);

    const QJsonObject cpu{{QStringLiteral("temps"), intVectorToJson(cpuTemps)},
                          {QStringLiteral("speeds"), intVectorToJson(cpuSpeeds)}};
    const QJsonObject gpu{{QStringLiteral("temps"), intVectorToJson(gpuTemps)},
                          {QStringLiteral("speeds"), intVectorToJson(gpuSpeeds)}};
    const QString cpuJson = QString::fromUtf8(QJsonDocument(cpu).toJson(QJsonDocument::Compact));
    const QString gpuJson = QString::fromUtf8(QJsonDocument(gpu).toJson(QJsonDocument::Compact));

    const QString presetLabel = m_presetCombo->currentText();
    callDaemonAsync(QStringLiteral("SetFanCurve"),
                    {QVariant(cpuJson), QVariant(gpuJson), QVariant(true)},
                    [this, presetLabel](const QJsonObject &reply) {
                        if (!replyOk(reply)) {
                            showActionError(QStringLiteral("应用预设失败"), replyError(reply));
                            return;
                        }
                        statusBar()->showMessage(
                            QStringLiteral("已应用预设：%1（已切换到 Advanced）").arg(presetLabel),
                            4000);
                        refreshStatus();
                    });
}

void MainWindow::applyFlatSpeed()
{
    const int percent = m_flatSpeedSpin->value();
    callDaemonAsync(QStringLiteral("SetFanSpeedPercent"), {QVariant(percent)},
                    [this, percent](const QJsonObject &reply) {
                        if (!replyOk(reply)) {
                            showActionError(QStringLiteral("定速应用失败"), replyError(reply));
                            return;
                        }
                        statusBar()->showMessage(
                            QStringLiteral("已应用定速 %1%（已切换到 Advanced）").arg(percent),
                            4000);
                        refreshStatus();
                    });
}

bool MainWindow::collectCurve(QVector<int> &cpuTemps, QVector<int> &cpuSpeeds,
                              QVector<int> &gpuTemps, QVector<int> &gpuSpeeds,
                              QString *error) const
{
    cpuTemps.clear();
    cpuSpeeds.clear();
    gpuTemps.clear();
    gpuSpeeds.clear();
    for (int i = 0; i < 6; ++i) {
        cpuTemps.append(m_cpuTempSpins[static_cast<size_t>(i)]->value());
        gpuTemps.append(m_gpuTempSpins[static_cast<size_t>(i)]->value());
    }
    for (int i = 0; i < 7; ++i) {
        cpuSpeeds.append(m_cpuSpeedSpins[static_cast<size_t>(i)]->value());
        gpuSpeeds.append(m_gpuSpeedSpins[static_cast<size_t>(i)]->value());
    }

    auto increasing = [](const QVector<int> &temps) {
        for (int i = 1; i < temps.size(); ++i) {
            if (temps.at(i) <= temps.at(i - 1)) {
                return false;
            }
        }
        return true;
    };
    if (!increasing(cpuTemps)) {
        if (error) {
            *error = QStringLiteral("CPU 温度点必须严格递增（30–100 °C）");
        }
        return false;
    }
    if (!increasing(gpuTemps)) {
        if (error) {
            *error = QStringLiteral("GPU 温度点必须严格递增（30–100 °C）");
        }
        return false;
    }
    return true;
}

void MainWindow::setCurveEditor(const QVector<int> &cpuTemps, const QVector<int> &cpuSpeeds,
                                const QVector<int> &gpuTemps, const QVector<int> &gpuSpeeds)
{
    if (cpuTemps.size() != 6 || cpuSpeeds.size() != 7 || gpuTemps.size() != 6
        || gpuSpeeds.size() != 7) {
        return;
    }
    m_updatingCurve = true;
    for (int i = 0; i < 6; ++i) {
        m_cpuTempSpins[static_cast<size_t>(i)]->setValue(qBound(30, cpuTemps.at(i), 100));
        m_gpuTempSpins[static_cast<size_t>(i)]->setValue(qBound(30, gpuTemps.at(i), 100));
    }
    for (int i = 0; i < 7; ++i) {
        m_cpuSpeedSpins[static_cast<size_t>(i)]->setValue(qBound(0, cpuSpeeds.at(i), 100));
        m_gpuSpeedSpins[static_cast<size_t>(i)]->setValue(qBound(0, gpuSpeeds.at(i), 100));
    }
    m_curveWidget->setCurves(cpuTemps, cpuSpeeds, gpuTemps, gpuSpeeds);
    m_updatingCurve = false;
}

void MainWindow::onSpinChanged()
{
    if (m_updatingCurve) {
        return;
    }
    QVector<int> cpuTemps;
    QVector<int> cpuSpeeds;
    QVector<int> gpuTemps;
    QVector<int> gpuSpeeds;
    if (!collectCurve(cpuTemps, cpuSpeeds, gpuTemps, gpuSpeeds)) {
        return;
    }
    m_curveWidget->setCurves(cpuTemps, cpuSpeeds, gpuTemps, gpuSpeeds);
}

void MainWindow::onCurveDragged(const QVector<int> &cpuTemps, const QVector<int> &cpuSpeeds,
                                const QVector<int> &gpuTemps, const QVector<int> &gpuSpeeds)
{
    m_updatingCurve = true;
    for (int i = 0; i < 6; ++i) {
        if (i < cpuTemps.size()) {
            m_cpuTempSpins[static_cast<size_t>(i)]->setValue(qBound(30, cpuTemps.at(i), 100));
        }
        if (i < gpuTemps.size()) {
            m_gpuTempSpins[static_cast<size_t>(i)]->setValue(qBound(30, gpuTemps.at(i), 100));
        }
    }
    for (int i = 0; i < 7; ++i) {
        if (i < cpuSpeeds.size()) {
            m_cpuSpeedSpins[static_cast<size_t>(i)]->setValue(qBound(0, cpuSpeeds.at(i), 100));
        }
        if (i < gpuSpeeds.size()) {
            m_gpuSpeedSpins[static_cast<size_t>(i)]->setValue(qBound(0, gpuSpeeds.at(i), 100));
        }
    }
    m_updatingCurve = false;
}
