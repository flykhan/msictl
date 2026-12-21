#include "fan_controller.h"

#include "ec.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

namespace msictl {

namespace {

// MS-16Q2 EC register layout.
constexpr quint8 kRegCpuTemp = 0x68;
constexpr quint8 kRegGpuTemp = 0x80;
constexpr quint8 kRegCpuFanTach = 0xCC; // big-endian 16-bit
constexpr quint8 kRegGpuFanTach = 0xCA; // big-endian 16-bit
constexpr quint8 kRegCpuCurveTemps = 0x6A;
constexpr quint8 kRegCpuCurveSpeeds = 0x72;
constexpr quint8 kRegGpuCurveTemps = 0x82;
constexpr quint8 kRegGpuCurveSpeeds = 0x8A;
constexpr quint8 kRegFanMode = 0xF4;
constexpr quint8 kRegShiftMode = 0xF2;
constexpr quint8 kRegCoolerBoost = 0x98;
constexpr quint8 kRegFirmware = 0xA0;
constexpr int kFirmwareLength = 12;

constexpr quint8 kFanModeAuto = 0x0D;
constexpr quint8 kFanModeAutoLegacy = 0x0C;
constexpr quint8 kFanModeSilent = 0x1D;
constexpr quint8 kFanModeAdvanced = 0x8D;

constexpr quint8 kShiftEco = 0xC2;
constexpr quint8 kShiftComfort = 0xC1;
constexpr quint8 kShiftSport = 0xC0;
constexpr quint8 kShiftTurbo = 0xC4;
constexpr quint8 kShiftUnspecified = 0x80;

constexpr int kCurveTempCount = 6;
constexpr int kCurveSpeedCount = 7;
constexpr int kFanRpmNumerator = 480000;
constexpr int kCoolerBoostBit = 0x80;

const QString kMsiEcBase = QStringLiteral("/sys/devices/platform/msi-ec");

QString msiEcFile(const QString &name)
{
    return kMsiEcBase + QLatin1Char('/') + name;
}

bool readIntFile(const QString &path, int *out)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray raw = file.readAll().trimmed();
    if (raw.isEmpty())
        return false;
    bool ok = false;
    const int value = raw.toInt(&ok);
    if (!ok)
        return false;
    *out = value;
    return true;
}

bool readFirstInt(const QStringList &names, int *out, int minValue, int maxValue)
{
    for (const QString &name : names) {
        int value = 0;
        if (readIntFile(msiEcFile(name), &value) && value >= minValue && value <= maxValue) {
            *out = value;
            return true;
        }
    }
    return false;
}

bool checkEcWritable(EcDevice &ec, QString *message)
{
    if (!ec.isAvailable()) {
        if (message)
            *message = QStringLiteral("EC 设备不可用：无法打开 %1。需要 root 权限并加载 ec_sys 模块"
                                      "（modprobe ec_sys write_support=1）。")
                           .arg(ec.devicePath());
        return false;
    }
    if (!ec.isWritable()) {
        if (message)
            *message = QStringLiteral("EC 不可写：需要 root 权限，且 ec_sys 模块必须启用写入 "
                                      "write_support=1（/sys/module/ec_sys/parameters/write_support=Y）。");
        return false;
    }
    return true;
}

FanMode decodeFanMode(quint8 raw)
{
    switch (raw) {
    case kFanModeAuto:
    case kFanModeAutoLegacy:
        return FanMode::Auto;
    case kFanModeSilent:
        return FanMode::Silent;
    case kFanModeAdvanced:
        return FanMode::Advanced;
    default:
        return FanMode::Unknown;
    }
}

ShiftMode decodeShiftMode(quint8 raw)
{
    switch (raw) {
    case kShiftUnspecified:
        return ShiftMode::Unspecified;
    case kShiftSport:
        return ShiftMode::Sport;
    case kShiftComfort:
        return ShiftMode::Comfort;
    case kShiftEco:
        return ShiftMode::Eco;
    case kShiftTurbo:
        return ShiftMode::Turbo;
    default:
        return ShiftMode::Unknown;
    }
}

} // namespace

FanController::FanController(QObject *parent)
    : QObject(parent)
{
}

bool FanController::initialize(QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        m_initialized = false;
        return false;
    };

    if (!m_ec.isAvailable())
        return fail(QStringLiteral("EC 设备不可用：无法打开 %1。需要 root 权限并加载 ec_sys 模块"
                                   "（modprobe ec_sys write_support=1）。")
                        .arg(m_ec.devicePath()));

    quint8 probe = 0;
    if (!m_ec.readByte(kRegCpuTemp, &probe))
        return fail(QStringLiteral("无法读取 EC 温度寄存器：%1").arg(m_ec.lastError()));

    m_initialized = true;
    m_lastError.clear();
    // Preload curves once so status polls do not have to touch the EC again.
    m_cpuCurveCache = readCurve(true);
    m_gpuCurveCache = readCurve(false);
    return true;
}

bool FanController::isAvailable() const
{
    return m_ec.isAvailable();
}

FanStatus FanController::status() const
{
    FanStatus st;
    st.availableFanModes = QStringList{QStringLiteral("auto"), QStringLiteral("silent"),
                                       QStringLiteral("advanced")};
    m_lastError.clear();

    EcDevice &ec = m_ec;
    if (!ec.isAvailable()) {
        m_lastError = QStringLiteral("EC 设备不可用：无法打开 %1。需要 root 权限并加载 ec_sys 模块。")
                          .arg(ec.devicePath());
        return st;
    }

    auto recordError = [&](const QString &msg) {
        if (m_lastError.isEmpty())
            m_lastError = msg;
    };

    // Firmware: prefer msi-ec sysfs fw_version, fall back to EC 0xA0..0xAB.
    const QString sysfsFw = readSysfs(QStringLiteral("fw_version"));
    if (!sysfsFw.isEmpty()) {
        st.firmware = sysfsFw;
    } else {
        QByteArray fwBytes;
        if (ec.readBlock(kRegFirmware, kFirmwareLength, &fwBytes)) {
            QString fw = QString::fromLatin1(fwBytes);
            const int nul = fw.indexOf(QChar('\0'));
            if (nul >= 0)
                fw.truncate(nul);
            st.firmware = fw.trimmed();
        } else {
            recordError(QStringLiteral("读取 EC 固件版本失败：%1").arg(ec.lastError()));
        }
    }

    auto readEcByte = [&](quint8 address, int *out) -> bool {
        quint8 value = 0;
        if (!ec.readByte(address, &value)) {
            recordError(QStringLiteral("读取 EC 地址 0x%1 失败：%2")
                            .arg(static_cast<int>(address), 2, 16, QLatin1Char('0'))
                            .arg(ec.lastError()));
            return false;
        }
        *out = value;
        return true;
    };

    auto readEcTach = [&](quint8 address, int *rpm) -> bool {
        quint8 hi = 0;
        quint8 lo = 0;
        if (!ec.readByte(address, &hi) || !ec.readByte(static_cast<quint8>(address + 1), &lo)) {
            recordError(QStringLiteral("读取 EC 风扇转速 0x%1 失败：%2")
                            .arg(static_cast<int>(address), 2, 16, QLatin1Char('0'))
                            .arg(ec.lastError()));
            return false;
        }
        const int raw = (static_cast<int>(hi) << 8) | static_cast<int>(lo);
        *rpm = (raw == 0) ? 0 : (kFanRpmNumerator / raw);
        return true;
    };

    // CPU/GPU temperature and fan RPM: prefer msi-ec realtime sysfs values, fall back to EC.
    int value = 0;
    if (readFirstInt({QStringLiteral("cpu/realtime_temperature"), QStringLiteral("cpu_temp"),
                      QStringLiteral("cpu/temp"), QStringLiteral("cpu/realtime"),
                      QStringLiteral("cpu/realtime_temp")},
                     &value, 0, 150)) {
        st.cpuTemp = value;
    } else if (readEcByte(kRegCpuTemp, &value)) {
        st.cpuTemp = value;
    }

    value = 0;
    if (readFirstInt({QStringLiteral("gpu/realtime_temperature"), QStringLiteral("gpu_temp"),
                      QStringLiteral("gpu/temp"), QStringLiteral("gpu/realtime"),
                      QStringLiteral("gpu/realtime_temp")},
                     &value, 0, 150)) {
        st.gpuTemp = value;
    } else if (readEcByte(kRegGpuTemp, &value)) {
        st.gpuTemp = value;
    }

    value = 0;
    if (readFirstInt({QStringLiteral("cpu/realtime_fan_speed"),
                      QStringLiteral("cpu_fan_rpm"), QStringLiteral("cpu/fan_rpm"),
                      QStringLiteral("cpu/rpm"), QStringLiteral("cpu/fan_speed"),
                      QStringLiteral("cpu_fan_speed")},
                     &value, 0, 30000)) {
        st.cpuRpm = value;
    } else if (readEcTach(kRegCpuFanTach, &value)) {
        st.cpuRpm = value;
    }

    value = 0;
    if (readFirstInt({QStringLiteral("gpu/realtime_fan_speed"),
                      QStringLiteral("gpu_fan_rpm"), QStringLiteral("gpu/fan_rpm"),
                      QStringLiteral("gpu/rpm"), QStringLiteral("gpu/fan_speed"),
                      QStringLiteral("gpu_fan_speed")},
                     &value, 0, 30000)) {
        st.gpuRpm = value;
    } else if (readEcTach(kRegGpuFanTach, &value)) {
        st.gpuRpm = value;
    }

    // Fan mode.
    if (readEcByte(kRegFanMode, &value)) {
        st.fanModeRaw = value;
        st.fanMode = decodeFanMode(static_cast<quint8>(value));
    }

    // Shift mode.
    if (readEcByte(kRegShiftMode, &value)) {
        st.shiftModeRaw = value;
        st.shiftMode = decodeShiftMode(static_cast<quint8>(value));
    }

    // Cooler boost: 0x98 bit 7.
    if (readEcByte(kRegCoolerBoost, &value))
        st.coolerBoost = (value & kCoolerBoostBit) != 0;

    // Fan curves: use the cache populated at init / after writes; only touch the
    // EC here if a curve has never been read successfully.
    if (m_cpuCurveValid) {
        st.cpuCurve = m_cpuCurveCache;
    } else {
        st.cpuCurve = readCurve(true);
        if (m_lastError.isEmpty() && !m_cpuCurveValid)
            recordError(QStringLiteral("读取 CPU 风扇曲线失败"));
    }
    if (m_gpuCurveValid) {
        st.gpuCurve = m_gpuCurveCache;
    } else {
        st.gpuCurve = readCurve(false);
        if (m_lastError.isEmpty() && !m_gpuCurveValid)
            recordError(QStringLiteral("读取 GPU 风扇曲线失败"));
    }

    return st;
}

bool FanController::setFanMode(FanMode mode, QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    };

    quint8 raw = 0;
    switch (mode) {
    case FanMode::Auto:
        raw = kFanModeAuto;
        break;
    case FanMode::Silent:
        raw = kFanModeSilent;
        break;
    case FanMode::Advanced:
        raw = kFanModeAdvanced;
        break;
    case FanMode::Unknown:
        return fail(QStringLiteral("不支持的风扇模式：未知模式"));
    }

    EcDevice &ec = m_ec;
    QString msg;
    if (!checkEcWritable(ec, &msg))
        return fail(msg);

    if (!ec.writeByte(kRegFanMode, raw))
        return fail(QStringLiteral("设置风扇模式失败：%1").arg(ec.lastError()));

    quint8 readback = 0;
    if (!ec.readByte(kRegFanMode, &readback))
        return fail(QStringLiteral("回读风扇模式失败：%1").arg(ec.lastError()));

    const bool verified = (mode == FanMode::Auto)
                              ? (readback == kFanModeAuto || readback == kFanModeAutoLegacy)
                              : (readback == raw);
    if (!verified)
        return fail(QStringLiteral("风扇模式回读校验失败：写入 0x%1，实际读到 0x%2")
                        .arg(static_cast<int>(raw), 2, 16, QLatin1Char('0'))
                        .arg(static_cast<int>(readback), 2, 16, QLatin1Char('0')));

    m_lastError.clear();
    return true;
}

bool FanController::setCoolerBoost(bool on, QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    };

    EcDevice &ec = m_ec;
    QString msg;
    if (!checkEcWritable(ec, &msg))
        return fail(msg);

    quint8 current = 0;
    if (!ec.readByte(kRegCoolerBoost, &current))
        return fail(QStringLiteral("读取 Cooler Boost 状态失败：%1").arg(ec.lastError()));

    const quint8 updated = on ? static_cast<quint8>(current | kCoolerBoostBit)
                              : static_cast<quint8>(current & ~kCoolerBoostBit);
    if (!ec.writeByte(kRegCoolerBoost, updated))
        return fail(QStringLiteral("设置 Cooler Boost 失败：%1").arg(ec.lastError()));

    quint8 readback = 0;
    if (!ec.readByte(kRegCoolerBoost, &readback))
        return fail(QStringLiteral("回读 Cooler Boost 状态失败：%1").arg(ec.lastError()));

    const bool actualOn = (readback & kCoolerBoostBit) != 0;
    if (actualOn != on)
        return fail(QStringLiteral("Cooler Boost 回读校验失败：写入 %1，实际读到 %2")
                        .arg(on ? QStringLiteral("开") : QStringLiteral("关"),
                             actualOn ? QStringLiteral("开") : QStringLiteral("关")));

    m_lastError.clear();
    return true;
}

bool FanController::setShiftMode(ShiftMode mode, QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    };

    quint8 raw = 0;
    switch (mode) {
    case ShiftMode::Eco:
        raw = kShiftEco;
        break;
    case ShiftMode::Comfort:
        raw = kShiftComfort;
        break;
    case ShiftMode::Sport:
        raw = kShiftSport;
        break;
    case ShiftMode::Turbo:
        raw = kShiftTurbo;
        break;
    case ShiftMode::Unspecified:
    case ShiftMode::Unknown:
        return fail(QStringLiteral("不支持的 Shift 模式：仅支持 eco、comfort、sport、turbo"));
    }

    EcDevice &ec = m_ec;
    QString msg;
    if (!checkEcWritable(ec, &msg))
        return fail(msg);

    if (!ec.writeByte(kRegShiftMode, raw))
        return fail(QStringLiteral("设置 Shift 模式失败：%1").arg(ec.lastError()));

    quint8 readback = 0;
    if (!ec.readByte(kRegShiftMode, &readback))
        return fail(QStringLiteral("回读 Shift 模式失败：%1").arg(ec.lastError()));

    if (readback != raw)
        return fail(QStringLiteral("Shift 模式回读校验失败：写入 0x%1，实际读到 0x%2")
                        .arg(static_cast<int>(raw), 2, 16, QLatin1Char('0'))
                        .arg(static_cast<int>(readback), 2, 16, QLatin1Char('0')));

    m_lastError.clear();
    return true;
}

FanCurve FanController::readCurve(bool isCpu) const
{
    EcDevice &ec = m_ec;
    if (!ec.isAvailable()) {
        m_lastError = QStringLiteral("EC 设备不可用：无法打开 %1。").arg(ec.devicePath());
        return FanCurve{};
    }

    const quint8 tempAddress = isCpu ? kRegCpuCurveTemps : kRegGpuCurveTemps;
    const quint8 speedAddress = isCpu ? kRegCpuCurveSpeeds : kRegGpuCurveSpeeds;
    const QString which = isCpu ? QStringLiteral("CPU") : QStringLiteral("GPU");

    QByteArray temps;
    QByteArray speeds;
    if (!ec.readBlock(tempAddress, kCurveTempCount, &temps)
        || !ec.readBlock(speedAddress, kCurveSpeedCount, &speeds)) {
        m_lastError = QStringLiteral("读取 %1 风扇曲线失败：%2").arg(which, ec.lastError());
        return FanCurve{};
    }

    FanCurve curve;
    curve.temps.reserve(temps.size());
    curve.speeds.reserve(speeds.size());
    for (char c : temps)
        curve.temps.append(static_cast<int>(static_cast<quint8>(c)));
    for (char c : speeds)
        curve.speeds.append(static_cast<int>(static_cast<quint8>(c)));

    if (isCpu) {
        m_cpuCurveCache = curve;
        m_cpuCurveValid = true;
    } else {
        m_gpuCurveCache = curve;
        m_gpuCurveValid = true;
    }
    m_lastError.clear();
    return curve;
}

bool FanController::validateCurve(const FanCurve &curve, bool isCpu, QString *error) const
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    };

    const QString which = isCpu ? QStringLiteral("CPU") : QStringLiteral("GPU");

    if (curve.temps.size() != kCurveTempCount)
        return fail(QStringLiteral("%1 风扇曲线温度点必须恰好 %2 个（当前 %3 个）")
                        .arg(which)
                        .arg(kCurveTempCount)
                        .arg(curve.temps.size()));
    for (int i = 0; i < curve.temps.size(); ++i) {
        const int t = curve.temps.at(i);
        if (t < 30 || t > 100)
            return fail(QStringLiteral("%1 风扇曲线温度点[%2]=%3 超出范围 30..100")
                            .arg(which)
                            .arg(i)
                            .arg(t));
        if (i > 0 && t <= curve.temps.at(i - 1))
            return fail(QStringLiteral("%1 风扇曲线温度点必须严格递增（温度点[%2]=%3 不大于前一个 %4）")
                            .arg(which)
                            .arg(i)
                            .arg(t)
                            .arg(curve.temps.at(i - 1)));
    }

    if (curve.speeds.size() != kCurveSpeedCount)
        return fail(QStringLiteral("%1 风扇曲线速度档位必须恰好 %2 个（当前 %3 个）")
                        .arg(which)
                        .arg(kCurveSpeedCount)
                        .arg(curve.speeds.size()));
    for (int i = 0; i < curve.speeds.size(); ++i) {
        const int s = curve.speeds.at(i);
        if (s < 0 || s > 100)
            return fail(QStringLiteral("%1 风扇曲线速度档位[%2]=%3 超出范围 0..100")
                            .arg(which)
                            .arg(i)
                            .arg(s));
    }

    if (isCpu) {
        bool allZero = true;
        for (int s : curve.speeds) {
            if (s != 0) {
                allZero = false;
                break;
            }
        }
        if (allZero)
            return fail(QStringLiteral("CPU 风扇曲线速度不能全部为 0"));
        if (curve.speeds.at(kCurveSpeedCount - 1) < 30)
            return fail(QStringLiteral("CPU 风扇曲线最高温度档速度必须 >= 30（当前 %1）")
                            .arg(curve.speeds.at(kCurveSpeedCount - 1)));
    } else {
        if (curve.speeds.at(kCurveSpeedCount - 1) < 20)
            return fail(QStringLiteral("GPU 风扇曲线最高温度档速度必须 >= 20（当前 %1）")
                            .arg(curve.speeds.at(kCurveSpeedCount - 1)));
    }

    m_lastError.clear();
    return true;
}

bool FanController::writeCurve(bool isCpu, const FanCurve &curve, QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    };

    QString msg;
    if (!validateCurve(curve, isCpu, &msg))
        return fail(msg);

    EcDevice &ec = m_ec;
    if (!checkEcWritable(ec, &msg))
        return fail(msg);

    const QString which = isCpu ? QStringLiteral("CPU") : QStringLiteral("GPU");
    const quint8 tempAddress = isCpu ? kRegCpuCurveTemps : kRegGpuCurveTemps;
    const quint8 speedAddress = isCpu ? kRegCpuCurveSpeeds : kRegGpuCurveSpeeds;

    // The EC has a 2-byte gap between the 6 temperature bytes and the 7 speed bytes,
    // so the 13 curve values are written as two blocks at their respective addresses.
    QByteArray temps(kCurveTempCount, '\0');
    for (int i = 0; i < kCurveTempCount; ++i)
        temps[i] = static_cast<char>(static_cast<quint8>(curve.temps.at(i)));
    QByteArray speeds(kCurveSpeedCount, '\0');
    for (int i = 0; i < kCurveSpeedCount; ++i)
        speeds[i] = static_cast<char>(static_cast<quint8>(curve.speeds.at(i)));

    if (!ec.writeBlock(tempAddress, temps))
        return fail(QStringLiteral("写入 %1 风扇曲线温度点失败：%2").arg(which, ec.lastError()));
    if (!ec.writeBlock(speedAddress, speeds))
        return fail(QStringLiteral("写入 %1 风扇曲线速度档位失败：%2").arg(which, ec.lastError()));

    if (isCpu) {
        m_cpuCurveCache = curve;
        m_cpuCurveValid = true;
    } else {
        m_gpuCurveCache = curve;
        m_gpuCurveValid = true;
    }
    m_lastError.clear();
    return true;
}

bool FanController::applyCurves(const FanCurve &cpu, const FanCurve &gpu, bool applyAdvanced,
                                QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    };

    QString msg;
    if (!validateCurve(cpu, true, &msg))
        return fail(msg);
    if (!validateCurve(gpu, false, &msg))
        return fail(msg);

    // Check writability once before touching hardware so a permission problem
    // cannot leave only one curve half-applied.
    EcDevice &ec = m_ec;
    if (!checkEcWritable(ec, &msg))
        return fail(msg);

    if (!writeCurve(true, cpu, &msg))
        return fail(msg);
    if (!writeCurve(false, gpu, &msg))
        return fail(msg);

    if (applyAdvanced && !setFanMode(FanMode::Advanced, &msg))
        return fail(msg);

    m_lastError.clear();
    return true;
}

bool FanController::applyFlatSpeed(int percent, QString *error)
{
    if (error)
        error->clear();

    auto fail = [&](const QString &msg) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    };

    if (percent < 0 || percent > 100)
        return fail(QStringLiteral("风扇速度百分比必须在 0..100 之间（当前 %1）").arg(percent));

    FanCurve cpu = readCurve(true);
    if (cpu.temps.size() != kCurveTempCount)
        return fail(m_lastError.isEmpty() ? QStringLiteral("读取 CPU 风扇曲线失败") : m_lastError);

    FanCurve gpu = readCurve(false);
    if (gpu.temps.size() != kCurveTempCount)
        return fail(m_lastError.isEmpty() ? QStringLiteral("读取 GPU 风扇曲线失败") : m_lastError);

    const int speed = qBound(0, percent, 100);
    cpu.speeds = QVector<int>(kCurveSpeedCount, speed);
    gpu.speeds = QVector<int>(kCurveSpeedCount, speed);

    return applyCurves(cpu, gpu, true, error);
}

bool FanController::forceCoolerBoost(bool on, QString *error)
{
    return setCoolerBoost(on, error);
}

bool FanController::writeSysfs(const QString &name, const QString &value, QString *error)
{
    if (error)
        error->clear();

    const QString path = msiEcFile(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        const QString msg = QStringLiteral("无法写入 msi-ec sysfs %1：%2").arg(path, file.errorString());
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    }
    const QByteArray bytes = value.toLatin1();
    if (file.write(bytes) != bytes.size()) {
        const QString msg = QStringLiteral("写入 msi-ec sysfs %1 失败：%2")
                                .arg(path, file.errorString());
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    }
    m_lastError.clear();
    return true;
}

QString FanController::readSysfs(const QString &name) const
{
    QFile file(msiEcFile(name));
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromLatin1(file.readAll()).trimmed();
}

bool FanController::ensureCurveWritable(QString *error)
{
    if (error)
        error->clear();

    EcDevice &ec = m_ec;
    QString msg;
    if (!checkEcWritable(ec, &msg)) {
        m_lastError = msg;
        if (error)
            *error = msg;
        return false;
    }
    m_lastError.clear();
    return true;
}

} // namespace msictl
