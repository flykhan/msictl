#include "ec.h"

#include <QFileInfo>

namespace msictl {

namespace {

constexpr const char *kEcSysIOPath = "/sys/kernel/debug/ec/ec0/io";
constexpr const char *kEcDevPath = "/dev/ec";
constexpr const char *kWriteSupportPath = "/sys/module/ec_sys/parameters/write_support";
constexpr int kEcSize = 256;

QString resolveEcPath()
{
    if (QFileInfo::exists(QString::fromLatin1(kEcSysIOPath)))
        return QString::fromLatin1(kEcSysIOPath);
    if (QFileInfo::exists(QString::fromLatin1(kEcDevPath)))
        return QString::fromLatin1(kEcDevPath);
    return QString::fromLatin1(kEcSysIOPath);
}

QString writeHint()
{
    return QStringLiteral("需要 root 权限，并加载 ec_sys 模块且启用写入："
                          "modprobe ec_sys write_support=1 "
                          "（/sys/module/ec_sys/parameters/write_support 应为 Y）");
}

QString hexAddr(quint8 address)
{
    return QStringLiteral("0x%1").arg(static_cast<int>(address), 2, 16, QLatin1Char('0'));
}

} // namespace

EcDevice::EcDevice()
    : m_path(resolveEcPath())
{
}

void EcDevice::closeFile()
{
    if (m_open) {
        m_file.close();
    }
    m_open = false;
    m_writable = false;
}

bool EcDevice::isAvailable() const
{
    const QString path = m_path.isEmpty() ? resolveEcPath() : m_path;
    return QFileInfo::exists(path);
}

bool EcDevice::isWritable() const
{
    const QString path = m_path.isEmpty() ? resolveEcPath() : m_path;
    if (!QFileInfo::exists(path))
        return false;

    if (path == QString::fromLatin1(kEcDevPath))
        return QFileInfo(path).isWritable();

    QFile support(QString::fromLatin1(kWriteSupportPath));
    if (!support.open(QIODevice::ReadOnly))
        return false;
    const QString value = QString::fromLatin1(support.readAll()).trimmed();
    if (value != QStringLiteral("Y") && value != QStringLiteral("y") && value != QStringLiteral("1"))
        return false;

    return QFileInfo(path).isWritable();
}

bool EcDevice::ensureOpen(bool writeMode)
{
    if (m_path.isEmpty() || !QFileInfo::exists(m_path))
        m_path = resolveEcPath();

    if (!QFileInfo::exists(m_path)) {
        m_lastError = QStringLiteral("EC 设备不存在：%1。请加载 ec_sys 模块（modprobe ec_sys write_support=1）并以 root 运行。")
                          .arg(m_path);
        return false;
    }

    if (m_open && (!writeMode || m_writable))
        return true;

    // Reopen when we need write access but only hold a read-only descriptor.
    closeFile();
    m_file.setFileName(m_path);
    // ec_sys reads are slow per call and QFile's buffering would re-read a large
    // chunk after every seek; use unbuffered I/O so each read is exactly the
    // requested number of bytes.
    const QIODevice::OpenMode mode =
        (writeMode ? QIODevice::ReadWrite : QIODevice::ReadOnly) | QIODevice::Unbuffered;
    if (!m_file.open(mode)) {
        m_lastError = writeMode
                          ? QStringLiteral("无法以写模式打开 EC 设备 %1：%2。%3")
                                .arg(m_path, m_file.errorString(), writeHint())
                          : QStringLiteral("无法打开 EC 设备 %1：%2。读取 EC 需要 root 权限，并加载 ec_sys 模块。")
                                .arg(m_path, m_file.errorString());
        return false;
    }
    m_open = true;
    m_writable = writeMode;
    return true;
}

bool EcDevice::readByte(quint8 address, quint8 *value)
{
    if (!value) {
        m_lastError = QStringLiteral("readByte 调用失败：value 指针为空");
        return false;
    }
    m_lastError.clear();
    if (!ensureOpen(false))
        return false;

    if (!m_file.seek(static_cast<qint64>(address))) {
        m_lastError = QStringLiteral("EC 寻址 %1 失败：%2").arg(hexAddr(address), m_file.errorString());
        return false;
    }
    const QByteArray data = m_file.read(1);
    if (data.size() != 1) {
        m_lastError = QStringLiteral("读取 EC 地址 %1 失败：%2")
                          .arg(hexAddr(address),
                               m_file.errorString().isEmpty() ? QStringLiteral("数据不足")
                                                              : m_file.errorString());
        return false;
    }
    *value = static_cast<quint8>(data.at(0));
    return true;
}

bool EcDevice::writeByte(quint8 address, quint8 value)
{
    m_lastError.clear();
    if (!isWritable()) {
        m_lastError = QStringLiteral("EC 写入不可用（%1）：%2").arg(m_path, writeHint());
        return false;
    }
    if (!ensureOpen(true))
        return false;

    if (!m_file.seek(static_cast<qint64>(address))) {
        m_lastError = QStringLiteral("EC 寻址 %1 失败：%2").arg(hexAddr(address), m_file.errorString());
        return false;
    }
    const char byte = static_cast<char>(value);
    if (m_file.write(&byte, 1) != 1) {
        m_lastError = QStringLiteral("写入 EC 地址 %1 失败：%2。%3")
                          .arg(hexAddr(address), m_file.errorString(), writeHint());
        return false;
    }
    m_file.flush();
    return true;
}

bool EcDevice::readBlock(quint8 address, int length, QByteArray *data)
{
    if (!data) {
        m_lastError = QStringLiteral("readBlock 调用失败：data 指针为空");
        return false;
    }
    m_lastError.clear();
    if (length <= 0) {
        m_lastError = QStringLiteral("readBlock 调用失败：长度 %1 必须大于 0").arg(length);
        return false;
    }
    if (static_cast<int>(address) + length > kEcSize) {
        m_lastError = QStringLiteral("EC 读取越界：地址 %1 + 长度 %2 超出 256 字节 RAM 范围")
                          .arg(hexAddr(address))
                          .arg(length);
        return false;
    }
    if (!ensureOpen(false))
        return false;

    if (!m_file.seek(static_cast<qint64>(address))) {
        m_lastError = QStringLiteral("EC 寻址 %1 失败：%2").arg(hexAddr(address), m_file.errorString());
        return false;
    }

    QByteArray result;
    result.reserve(length);
    while (result.size() < length) {
        const QByteArray chunk = m_file.read(length - result.size());
        if (chunk.isEmpty())
            break;
        result.append(chunk);
    }
    if (result.size() != length) {
        m_lastError = QStringLiteral("读取 EC 块 %1（%2 字节）失败：仅得到 %3 字节。%4")
                          .arg(hexAddr(address))
                          .arg(length)
                          .arg(result.size())
                          .arg(m_file.errorString());
        return false;
    }
    *data = result;
    return true;
}

bool EcDevice::writeBlock(quint8 address, const QByteArray &data)
{
    m_lastError.clear();
    if (data.isEmpty()) {
        m_lastError = QStringLiteral("writeBlock 调用失败：数据为空");
        return false;
    }
    if (static_cast<int>(address) + data.size() > kEcSize) {
        m_lastError = QStringLiteral("EC 写入越界：地址 %1 + 长度 %2 超出 256 字节 RAM 范围")
                          .arg(hexAddr(address))
                          .arg(data.size());
        return false;
    }
    if (!isWritable()) {
        m_lastError = QStringLiteral("EC 写入不可用（%1）：%2").arg(m_path, writeHint());
        return false;
    }
    if (!ensureOpen(true))
        return false;

    if (!m_file.seek(static_cast<qint64>(address))) {
        m_lastError = QStringLiteral("EC 寻址 %1 失败：%2").arg(hexAddr(address), m_file.errorString());
        return false;
    }

    qint64 written = 0;
    while (written < data.size()) {
        const qint64 n = m_file.write(data.constData() + written, data.size() - written);
        if (n <= 0) {
            m_lastError = QStringLiteral("写入 EC 块 %1（%2 字节）失败：%3。%4")
                              .arg(hexAddr(address))
                              .arg(data.size())
                              .arg(m_file.errorString(), writeHint());
            return false;
        }
        written += n;
    }
    m_file.flush();
    return true;
}

} // namespace msictl
