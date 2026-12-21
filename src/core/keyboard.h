#pragma once

#include <QColor>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

namespace msictl {

// SteelSeries KLC per-key RGB keyboard (1038:1122) on MSI GS65.
// Uses only the safe 0x0e feature report + 0x09 output refresh protocol.
class KeyboardController {
public:
    KeyboardController();
    ~KeyboardController();

    bool isConnected() const;
    bool initialize(QString *error = nullptr);
    QString lastError() const { return m_lastError; }

    bool setAll(const QColor &color, QString *error = nullptr);
    // Key names are evdev-style uppercase names, e.g. "A", "ESC", "F1", "SPACE", "FN".
    // When merge is true, unspecified keys keep their current color.
    bool setMap(const QMap<QString, QColor> &keys, bool merge, QString *error = nullptr);
    bool setBrightness(int percent, QString *error = nullptr);
    bool off(QString *error = nullptr);

    int brightness() const { return m_brightness; }
    QMap<QString, QColor> currentMap() const;
    QJsonObject stateJson() const;

    static QStringList supportedKeyNames();
    static bool isValidKey(const QString &name);
    static QString normalizeKeyName(const QString &name);

    // Exposed for unit tests.
    static QByteArray buildKeyColorsPacket(quint8 region,
                                           const QMap<quint8, QColor> &colors);
    static QByteArray buildRefreshPacket();

private:
    struct Impl;
    Impl *m_impl = nullptr;
    QString m_lastError;
    int m_brightness = 100;
};

} // namespace msictl
