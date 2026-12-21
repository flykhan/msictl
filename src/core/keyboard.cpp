// SPDX-License-Identifier: MIT
//
// SteelSeries KLC per-key RGB keyboard controller for MSI GS65 (USB 1038:1122).
//
// Protocol and GS65 keymap data are derived from Askannz/msi-perkeyrgb:
//   https://github.com/Askannz/msi-perkeyrgb
//
// MIT License
//
// Copyright (c) 2018 Askannz
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "core/keyboard.h"
#include "core/keyboard_keymap.h"

#include <QJsonValue>
#include <QString>
#include <QtGlobal>

#include <hidapi.h>

#include <chrono>
#include <thread>

namespace msictl {

namespace {

constexpr int kFeatureReportSize = 524;
constexpr int kRefreshReportSize = 64;
constexpr int kNumSlots = 42;
constexpr int kSlotSize = 12;
constexpr int kSendDelayMs = 10;

bool setFailure(QString &lastError, QString *error, const QString &message)
{
    lastError = message;
    if (error) {
        *error = message;
    }
    return false;
}

bool setSuccess(QString &lastError, QString *error)
{
    lastError.clear();
    if (error) {
        error->clear();
    }
    return true;
}

const kbd_data::KeyEntry *findKeyByName(const QString &normalizedName)
{
    for (const auto &entry : kbd_data::kKeyMap) {
        if (normalizedName == QLatin1String(entry.name)) {
            return &entry;
        }
    }
    return nullptr;
}

const kbd_data::KeyEntry *findKeyByMsiCode(quint8 msiKeycode)
{
    for (const auto &entry : kbd_data::kKeyMap) {
        if (entry.msiKeycode == msiKeycode) {
            return &entry;
        }
    }
    return nullptr;
}

const kbd_data::RegionEntry *findRegion(quint8 regionId)
{
    for (const auto &region : kbd_data::kRegions) {
        if (region.id == regionId) {
            return &region;
        }
    }
    return nullptr;
}

QColor scaleColor(const QColor &color, int percent)
{
    if (percent >= 100) {
        return color;
    }
    const auto scale = [percent](int channel) {
        return qBound(0, (channel * percent + 50) / 100, 255);
    };
    return QColor(scale(color.red()), scale(color.green()), scale(color.blue()));
}

QString hidErrorString(hid_device *device)
{
    const wchar_t *message = hid_error(device);
    if (!message) {
        return QString();
    }
    return QString::fromWCharArray(message);
}

// Sends all four region feature reports followed by the 0x09 refresh output
// report.  Every non-zero keycode of each region is explicitly written: keys
// absent from `state` are sent as active black slots.
bool sendState(hid_device *device,
               const QMap<quint8, QColor> &state,
               int brightness,
               QString *errorMessage)
{
    if (!device) {
        *errorMessage = QStringLiteral("SteelSeries KLC keyboard (1038:1122) is not connected");
        return false;
    }

    for (const auto &region : kbd_data::kRegions) {
        QMap<quint8, QColor> regionColors;
        for (quint8 keycode : region.keycodes) {
            if (keycode == 0) {
                continue;
            }
            const QColor color = state.value(keycode, QColor(0, 0, 0));
            regionColors.insert(keycode, scaleColor(color, brightness));
        }

        const QByteArray packet = KeyboardController::buildKeyColorsPacket(region.id, regionColors);
        const int written = hid_send_feature_report(
            device,
            reinterpret_cast<const unsigned char *>(packet.constData()),
            static_cast<size_t>(packet.size()));

        if (written < 0 || written != packet.size()) {
            QString detail = hidErrorString(device);
            if (detail.isEmpty()) {
                detail = written < 0
                    ? QStringLiteral("HIDAPI reported an error")
                    : QStringLiteral("short write");
            }
            *errorMessage = QStringLiteral(
                                "Failed to send feature report for keyboard region %1 (0x%2): %3 "
                                "(wrote %4 of %5 bytes)")
                                .arg(QString::fromLatin1(region.name))
                                .arg(region.id, 2, 16, QLatin1Char('0'))
                                .arg(detail)
                                .arg(written)
                                .arg(packet.size());
            return false;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(kSendDelayMs));
    }

    const QByteArray refresh = KeyboardController::buildRefreshPacket();
    const int written = hid_write(
        device,
        reinterpret_cast<const unsigned char *>(refresh.constData()),
        static_cast<size_t>(refresh.size()));

    if (written < 0 || written != refresh.size()) {
        QString detail = hidErrorString(device);
        if (detail.isEmpty()) {
            detail = written < 0
                ? QStringLiteral("HIDAPI reported an error")
                : QStringLiteral("short write");
        }
        *errorMessage = QStringLiteral(
                            "Failed to send keyboard refresh report: %1 (wrote %2 of %3 bytes)")
                            .arg(detail)
                            .arg(written)
                            .arg(refresh.size());
        return false;
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(kSendDelayMs));
    return true;
}

} // namespace

struct KeyboardController::Impl {
    hid_device *handle = nullptr;
    bool hidInited = false;
    QMap<quint8, QColor> state; // unscaled colors, keyed by MSI keycode
};

KeyboardController::KeyboardController()
    : m_impl(new Impl)
{
}

KeyboardController::~KeyboardController()
{
    if (m_impl) {
        if (m_impl->handle) {
            hid_close(m_impl->handle);
            m_impl->handle = nullptr;
        }
        if (m_impl->hidInited) {
            hid_exit();
            m_impl->hidInited = false;
        }
        delete m_impl;
        m_impl = nullptr;
    }
}

bool KeyboardController::isConnected() const
{
    return m_impl && m_impl->handle != nullptr;
}

bool KeyboardController::initialize(QString *error)
{
    if (!m_impl) {
        return setFailure(m_lastError, error,
                          QStringLiteral("SteelSeries KLC keyboard (1038:1122) not found"));
    }
    if (m_impl->handle) {
        return setSuccess(m_lastError, error);
    }

    if (!m_impl->hidInited) {
        if (hid_init() != 0) {
            return setFailure(m_lastError, error,
                              QStringLiteral("Failed to initialize HIDAPI (hid_init failed)"));
        }
        m_impl->hidInited = true;
    }

    hid_device_info *devices = hid_enumerate(0x1038, 0x1122);
    hid_device_info *chosen = nullptr;
    for (hid_device_info *info = devices; info; info = info->next) {
        if (!info->path) {
            continue;
        }
        if (info->interface_number == 0) {
            chosen = info;
            break;
        }
        if (!chosen) {
            chosen = info;
        }
    }

    if (!chosen) {
        if (devices) {
            hid_free_enumeration(devices);
        }
        return setFailure(m_lastError, error,
                          QStringLiteral("SteelSeries KLC keyboard (1038:1122) not found"));
    }

    const QByteArray path(chosen->path);
    hid_device *handle = hid_open_path(path.constData());
    hid_free_enumeration(devices);

    if (!handle) {
        return setFailure(
            m_lastError,
            error,
            QStringLiteral("Failed to open SteelSeries KLC keyboard (1038:1122) at %1")
                .arg(QString::fromUtf8(path.constData())));
    }

    m_impl->handle = handle;
    return setSuccess(m_lastError, error);
}

bool KeyboardController::setAll(const QColor &color, QString *error)
{
    if (!color.isValid()) {
        return setFailure(m_lastError, error, QStringLiteral("Invalid keyboard color"));
    }
    if (!isConnected()) {
        return setFailure(m_lastError, error,
                          QStringLiteral("SteelSeries KLC keyboard (1038:1122) is not connected"));
    }

    m_impl->state.clear();
    for (const auto &entry : kbd_data::kKeyMap) {
        m_impl->state.insert(entry.msiKeycode, color);
    }

    QString sendError;
    if (!sendState(m_impl->handle, m_impl->state, m_brightness, &sendError)) {
        return setFailure(m_lastError, error, sendError);
    }
    return setSuccess(m_lastError, error);
}

bool KeyboardController::setMap(const QMap<QString, QColor> &keys, bool merge, QString *error)
{
    QMap<quint8, QColor> parsed;
    for (auto it = keys.cbegin(); it != keys.cend(); ++it) {
        const QString normalized = normalizeKeyName(it.key());
        const kbd_data::KeyEntry *entry = findKeyByName(normalized);
        if (!entry) {
            return setFailure(m_lastError, error,
                              QStringLiteral("Unknown keyboard key name: %1").arg(it.key()));
        }
        if (!it.value().isValid()) {
            return setFailure(m_lastError, error,
                              QStringLiteral("Invalid color for keyboard key: %1").arg(it.key()));
        }
        parsed.insert(entry->msiKeycode, it.value());
    }

    if (!isConnected()) {
        return setFailure(m_lastError, error,
                          QStringLiteral("SteelSeries KLC keyboard (1038:1122) is not connected"));
    }

    if (!merge) {
        m_impl->state.clear();
    }
    for (auto it = parsed.cbegin(); it != parsed.cend(); ++it) {
        m_impl->state.insert(it.key(), it.value());
    }

    QString sendError;
    if (!sendState(m_impl->handle, m_impl->state, m_brightness, &sendError)) {
        return setFailure(m_lastError, error, sendError);
    }
    return setSuccess(m_lastError, error);
}

bool KeyboardController::setBrightness(int percent, QString *error)
{
    if (percent < 0 || percent > 100) {
        return setFailure(
            m_lastError,
            error,
            QStringLiteral("Keyboard brightness must be between 0 and 100 (got %1)").arg(percent));
    }
    if (!isConnected()) {
        return setFailure(m_lastError, error,
                          QStringLiteral("SteelSeries KLC keyboard (1038:1122) is not connected"));
    }

    m_brightness = percent;

    QString sendError;
    if (!sendState(m_impl->handle, m_impl->state, m_brightness, &sendError)) {
        return setFailure(m_lastError, error, sendError);
    }
    return setSuccess(m_lastError, error);
}

bool KeyboardController::off(QString *error)
{
    if (!isConnected()) {
        return setFailure(m_lastError, error,
                          QStringLiteral("SteelSeries KLC keyboard (1038:1122) is not connected"));
    }

    m_impl->state.clear();

    QString sendError;
    if (!sendState(m_impl->handle, m_impl->state, m_brightness, &sendError)) {
        return setFailure(m_lastError, error, sendError);
    }
    return setSuccess(m_lastError, error);
}

QMap<QString, QColor> KeyboardController::currentMap() const
{
    QMap<QString, QColor> result;
    if (!m_impl) {
        return result;
    }
    for (auto it = m_impl->state.cbegin(); it != m_impl->state.cend(); ++it) {
        const kbd_data::KeyEntry *entry = findKeyByMsiCode(it.key());
        if (entry) {
            result.insert(QString::fromLatin1(entry->name), it.value());
        }
    }
    return result;
}

QJsonObject KeyboardController::stateJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("connected"), isConnected());
    root.insert(QStringLiteral("brightness"), m_brightness);

    QJsonObject keys;
    if (m_impl) {
        for (auto it = m_impl->state.cbegin(); it != m_impl->state.cend(); ++it) {
            const QColor &color = it.value();
            if (color.red() == 0 && color.green() == 0 && color.blue() == 0) {
                continue;
            }
            const kbd_data::KeyEntry *entry = findKeyByMsiCode(it.key());
            if (entry) {
                keys.insert(QString::fromLatin1(entry->name), color.name(QColor::HexRgb));
            }
        }
    }
    root.insert(QStringLiteral("keys"), keys);
    return root;
}

QStringList KeyboardController::supportedKeyNames()
{
    QStringList names;
    names.reserve(static_cast<qsizetype>(kbd_data::kKeyMap.size()));
    for (const auto &entry : kbd_data::kKeyMap) {
        names.append(QString::fromLatin1(entry.name));
    }
    return names;
}

bool KeyboardController::isValidKey(const QString &name)
{
    return findKeyByName(normalizeKeyName(name)) != nullptr;
}

QString KeyboardController::normalizeKeyName(const QString &name)
{
    QString cleaned;
    cleaned.reserve(name.size());
    for (const QChar ch : name) {
        if (!ch.isSpace()) {
            cleaned.append(ch.toUpper());
        }
    }

    static const QMap<QString, QString> aliases = {
        {QStringLiteral("WIN"), QStringLiteral("LEFTMETA")},
        {QStringLiteral("WINDOWS"), QStringLiteral("LEFTMETA")},
        {QStringLiteral("SUPER"), QStringLiteral("LEFTMETA")},
        {QStringLiteral("CTRL"), QStringLiteral("LEFTCTRL")},
        {QStringLiteral("CONTROL"), QStringLiteral("LEFTCTRL")},
        {QStringLiteral("SHIFT"), QStringLiteral("LEFTSHIFT")},
        {QStringLiteral("ALT"), QStringLiteral("LEFTALT")},
        {QStringLiteral("ESC"), QStringLiteral("ESC")},
        {QStringLiteral("ESCAPE"), QStringLiteral("ESC")},
        {QStringLiteral("RETURN"), QStringLiteral("ENTER")},
        {QStringLiteral("MENU"), QStringLiteral("COMPOSE")},
        {QStringLiteral("FN"), QStringLiteral("FN")},
    };

    const auto it = aliases.constFind(cleaned);
    if (it != aliases.constEnd()) {
        return it.value();
    }
    return cleaned;
}

QByteArray KeyboardController::buildKeyColorsPacket(quint8 region,
                                                    const QMap<quint8, QColor> &colors)
{
    QByteArray packet(kFeatureReportSize, '\0');

    packet[0] = static_cast<char>(0x0e);
    packet[1] = static_cast<char>(0x00);
    packet[2] = static_cast<char>(region);
    packet[3] = static_cast<char>(0x00);

    const kbd_data::RegionEntry *regionInfo = findRegion(region);
    if (regionInfo) {
        for (int slot = 0; slot < kNumSlots; ++slot) {
            const quint8 keycode = regionInfo->keycodes[static_cast<size_t>(slot)];
            if (keycode == 0) {
                continue; // empty slot remains 12 zero bytes
            }
            const auto it = colors.constFind(keycode);
            if (it == colors.constEnd()) {
                continue; // unspecified key remains an empty slot
            }

            const QColor &color = it.value();
            const int offset = 4 + slot * kSlotSize;
            packet[offset + 0] = static_cast<char>(qBound(0, color.red(), 255));
            packet[offset + 1] = static_cast<char>(qBound(0, color.green(), 255));
            packet[offset + 2] = static_cast<char>(qBound(0, color.blue(), 255));
            // bytes 3..8 remain zero
            packet[offset + 9] = static_cast<char>(0x01);
            packet[offset + 10] = static_cast<char>(0x00);
            packet[offset + 11] = static_cast<char>(keycode);
        }
    }

    // 16-byte tail: 14 zero bytes followed by 0x08 0x39 (matches msi-perkeyrgb).
    packet[kFeatureReportSize - 2] = static_cast<char>(0x08);
    packet[kFeatureReportSize - 1] = static_cast<char>(0x39);
    return packet;
}

QByteArray KeyboardController::buildRefreshPacket()
{
    QByteArray packet(kRefreshReportSize, '\0');
    packet[0] = static_cast<char>(0x09);
    return packet;
}

} // namespace msictl
