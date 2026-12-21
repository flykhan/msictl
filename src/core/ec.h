#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>

namespace msictl {

// Direct Embedded Controller RAM access through ec_sys (or /dev/ec fallback).
// Requires root and ec_sys loaded with write_support=1 for writes.
// The file descriptor is kept open because opening ec_sys can be expensive.
class EcDevice {
public:
    EcDevice();

    bool isAvailable() const;
    bool isWritable() const;
    QString devicePath() const { return m_path; }
    QString lastError() const { return m_lastError; }

    bool readByte(quint8 address, quint8 *value);
    bool writeByte(quint8 address, quint8 value);
    bool readBlock(quint8 address, int length, QByteArray *data);
    bool writeBlock(quint8 address, const QByteArray &data);

private:
    bool ensureOpen(bool writeMode);
    void closeFile();

    QString m_path;
    QString m_lastError;
    QFile m_file;
    bool m_open = false;
    bool m_writable = false;
};

} // namespace msictl
