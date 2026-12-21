#include "core/keyboard.h"

#include <QByteArray>
#include <QColor>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

#include <cstdio>

namespace {

int g_failures = 0;

} // namespace

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            ++g_failures;                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
        }                                                                              \
    } while (0)

static bool isZeroRange(const QByteArray &data, int start, int length)
{
    for (int i = 0; i < length; ++i) {
        if (data.at(start + i) != '\0') {
            return false;
        }
    }
    return true;
}

static void testRefreshPacket()
{
    const QByteArray refresh = msictl::KeyboardController::buildRefreshPacket();
    CHECK(refresh.size() == 64);
    CHECK(static_cast<unsigned char>(refresh.at(0)) == 0x09);
    CHECK(isZeroRange(refresh, 1, 63));
}

static void testAlphanumPacket()
{
    QMap<quint8, QColor> colors;
    colors.insert(4, QColor(0x11, 0x22, 0x33)); // A
    colors.insert(39, QColor(0x00, 0xff, 0x80)); // 0

    const QByteArray packet = msictl::KeyboardController::buildKeyColorsPacket(0x2a, colors);
    CHECK(packet.size() == 524);
    CHECK(static_cast<unsigned char>(packet.at(0)) == 0x0e);
    CHECK(static_cast<unsigned char>(packet.at(1)) == 0x00);
    CHECK(static_cast<unsigned char>(packet.at(2)) == 0x2a);
    CHECK(static_cast<unsigned char>(packet.at(3)) == 0x00);

    // Slot 0 = MSI keycode 4 (A): [r,g,b, 0,0,0,0,0,0, 1,0, keycode]
    const int slot0 = 4;
    CHECK(static_cast<unsigned char>(packet.at(slot0 + 0)) == 0x11);
    CHECK(static_cast<unsigned char>(packet.at(slot0 + 1)) == 0x22);
    CHECK(static_cast<unsigned char>(packet.at(slot0 + 2)) == 0x33);
    CHECK(isZeroRange(packet, slot0 + 3, 6));
    CHECK(static_cast<unsigned char>(packet.at(slot0 + 9)) == 0x01);
    CHECK(static_cast<unsigned char>(packet.at(slot0 + 10)) == 0x00);
    CHECK(static_cast<unsigned char>(packet.at(slot0 + 11)) == 0x04);

    // Slot 1 = MSI keycode 5 (B) is unspecified -> empty slot (all zero).
    CHECK(isZeroRange(packet, 4 + 1 * 12, 12));

    // Slot 35 = MSI keycode 39 (0).
    const int slot35 = 4 + 35 * 12;
    CHECK(static_cast<unsigned char>(packet.at(slot35 + 0)) == 0x00);
    CHECK(static_cast<unsigned char>(packet.at(slot35 + 1)) == 0xff);
    CHECK(static_cast<unsigned char>(packet.at(slot35 + 2)) == 0x80);
    CHECK(isZeroRange(packet, slot35 + 3, 6));
    CHECK(static_cast<unsigned char>(packet.at(slot35 + 9)) == 0x01);
    CHECK(static_cast<unsigned char>(packet.at(slot35 + 10)) == 0x00);
    CHECK(static_cast<unsigned char>(packet.at(slot35 + 11)) == 39);

    // 16-byte tail: 14 zero bytes + 0x08 0x39.
    CHECK(isZeroRange(packet, 508, 14));
    CHECK(static_cast<unsigned char>(packet.at(522)) == 0x08);
    CHECK(static_cast<unsigned char>(packet.at(523)) == 0x39);
}

static void testEnterPacketEmptySlots()
{
    QMap<quint8, QColor> colors;
    colors.insert(40, QColor(0xaa, 0xbb, 0xcc)); // ENTER

    const QByteArray packet = msictl::KeyboardController::buildKeyColorsPacket(0x0b, colors);
    CHECK(packet.size() == 524);
    CHECK(static_cast<unsigned char>(packet.at(0)) == 0x0e);
    CHECK(static_cast<unsigned char>(packet.at(2)) == 0x0b);

    CHECK(static_cast<unsigned char>(packet.at(4 + 0)) == 0xaa);
    CHECK(static_cast<unsigned char>(packet.at(4 + 1)) == 0xbb);
    CHECK(static_cast<unsigned char>(packet.at(4 + 2)) == 0xcc);
    CHECK(static_cast<unsigned char>(packet.at(4 + 9)) == 0x01);
    CHECK(static_cast<unsigned char>(packet.at(4 + 11)) == 40);

    // Slots 1..41 are unspecified / keycode 0 -> all zero.
    for (int slot = 1; slot < 42; ++slot) {
        CHECK(isZeroRange(packet, 4 + slot * 12, 12));
    }
    CHECK(isZeroRange(packet, 508, 14));
    CHECK(static_cast<unsigned char>(packet.at(522)) == 0x08);
    CHECK(static_cast<unsigned char>(packet.at(523)) == 0x39);
}

static void testAllRegions()
{
    const quint8 regions[] = {0x2a, 0x0b, 0x18, 0x24};
    const quint8 keycodes[] = {4, 40, 41, 64}; // one key per region

    for (int i = 0; i < 4; ++i) {
        QMap<quint8, QColor> colors;
        colors.insert(keycodes[i], QColor(1, 2, 3));
        const QByteArray packet =
            msictl::KeyboardController::buildKeyColorsPacket(regions[i], colors);
        CHECK(packet.size() == 524);
        CHECK(static_cast<unsigned char>(packet.at(0)) == 0x0e);
        CHECK(static_cast<unsigned char>(packet.at(1)) == 0x00);
        CHECK(static_cast<unsigned char>(packet.at(2)) == regions[i]);
        CHECK(static_cast<unsigned char>(packet.at(3)) == 0x00);
        CHECK(static_cast<unsigned char>(packet.at(4 + 0)) == 0x01);
        CHECK(static_cast<unsigned char>(packet.at(4 + 1)) == 0x02);
        CHECK(static_cast<unsigned char>(packet.at(4 + 2)) == 0x03);
        CHECK(static_cast<unsigned char>(packet.at(4 + 9)) == 0x01);
        CHECK(static_cast<unsigned char>(packet.at(4 + 11)) == keycodes[i]);
        CHECK(isZeroRange(packet, 508, 14));
        CHECK(static_cast<unsigned char>(packet.at(522)) == 0x08);
        CHECK(static_cast<unsigned char>(packet.at(523)) == 0x39);
    }
}

static void testKeyNames()
{
    using KC = msictl::KeyboardController;

    const QStringList names = KC::supportedKeyNames();
    CHECK(names.size() == 104);
    CHECK(names.contains(QStringLiteral("A")));
    CHECK(names.contains(QStringLiteral("ESC")));
    CHECK(names.contains(QStringLiteral("F1")));
    CHECK(names.contains(QStringLiteral("F12")));
    CHECK(names.contains(QStringLiteral("SPACE")));
    CHECK(names.contains(QStringLiteral("FN")));
    CHECK(names.contains(QStringLiteral("LEFTMETA")));
    CHECK(names.contains(QStringLiteral("PAUSE")));
    CHECK(names.contains(QStringLiteral("102ND")));
    CHECK(names.contains(QStringLiteral("KPENTER")));
    CHECK(!names.contains(QStringLiteral("NOT_A_KEY")));

    CHECK(KC::normalizeKeyName(QStringLiteral("a")) == QStringLiteral("A"));
    CHECK(KC::normalizeKeyName(QStringLiteral(" esc ")) == QStringLiteral("ESC"));
    CHECK(KC::normalizeKeyName(QStringLiteral("Left Shift")) == QStringLiteral("LEFTSHIFT"));
    CHECK(KC::normalizeKeyName(QStringLiteral("return")) == QStringLiteral("ENTER"));
    CHECK(KC::normalizeKeyName(QStringLiteral("win")) == QStringLiteral("LEFTMETA"));
    CHECK(KC::normalizeKeyName(QStringLiteral("SUPER")) == QStringLiteral("LEFTMETA"));
    CHECK(KC::normalizeKeyName(QStringLiteral("ctrl")) == QStringLiteral("LEFTCTRL"));
    CHECK(KC::normalizeKeyName(QStringLiteral("shift")) == QStringLiteral("LEFTSHIFT"));
    CHECK(KC::normalizeKeyName(QStringLiteral("alt")) == QStringLiteral("LEFTALT"));
    CHECK(KC::normalizeKeyName(QStringLiteral("menu")) == QStringLiteral("COMPOSE"));
    CHECK(KC::normalizeKeyName(QStringLiteral("fn")) == QStringLiteral("FN"));
    CHECK(KC::normalizeKeyName(QStringLiteral("f1")) == QStringLiteral("F1"));
    CHECK(KC::normalizeKeyName(QStringLiteral("1")) == QStringLiteral("1"));

    CHECK(KC::isValidKey(QStringLiteral("A")));
    CHECK(KC::isValidKey(QStringLiteral("esc")));
    CHECK(KC::isValidKey(QStringLiteral("F1")));
    CHECK(KC::isValidKey(QStringLiteral("space")));
    CHECK(KC::isValidKey(QStringLiteral("fn")));
    CHECK(KC::isValidKey(QStringLiteral("win")));
    CHECK(KC::isValidKey(QStringLiteral("return")));
    CHECK(!KC::isValidKey(QStringLiteral("NOT_A_KEY")));
    CHECK(!KC::isValidKey(QStringLiteral("")));
}

static void testStateDefaults()
{
    using KC = msictl::KeyboardController;

    KC controller;
    CHECK(!controller.isConnected());
    CHECK(controller.brightness() == 100);
    CHECK(controller.currentMap().isEmpty());

    const QJsonObject state = controller.stateJson();
    CHECK(state.value(QStringLiteral("connected")).toBool() == false);
    CHECK(state.value(QStringLiteral("brightness")).toInt() == 100);
    CHECK(state.value(QStringLiteral("keys")).toObject().isEmpty());
}

int main()
{
    testRefreshPacket();
    testAlphanumPacket();
    testEnterPacketEmptySlots();
    testAllRegions();
    testKeyNames();
    testStateDefaults();

    if (g_failures != 0) {
        std::fprintf(stderr, "%d keyboard test check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("All keyboard core checks passed\n");
    return 0;
}
