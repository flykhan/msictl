// Pure in-memory tests for the built-in keyboard lighting presets.
// Deliberately does not touch HID hardware or initialize a keyboard controller.

#include "core/keyboard.h"
#include "core/keyboard_presets.h"

#include <QColor>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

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

static void testBuiltinPresets()
{
    using namespace msictl;

    const QVector<KeyboardPreset> &presets = builtinKeyboardPresets();
    CHECK(presets.size() >= 9);

    // The first nine presets must be the nine GS65 factory presets in order.
    const QStringList expected = {
        QStringLiteral("default"),
        QStringLiteral("aqua"),
        QStringLiteral("chakra"),
        QStringLiteral("disco"),
        QStringLiteral("freeway"),
        QStringLiteral("drain"),
        QStringLiteral("plain"),
        QStringLiteral("rainbow-split"),
        QStringLiteral("roulette"),
    };
    CHECK(presets.size() >= expected.size());
    for (int i = 0; i < expected.size() && i < presets.size(); ++i) {
        CHECK(presets.at(i).name == expected.at(i));
    }

    // Names are unique, titles are readable/non-empty, and all keys/colors are valid.
    QMap<QString, int> seen;
    for (const KeyboardPreset &preset : presets) {
        CHECK(!preset.name.isEmpty());
        CHECK(!preset.title.isEmpty());
        CHECK(preset.title != preset.name);
        CHECK(preset.title.at(0).isUpper());
        CHECK(!seen.contains(preset.name));
        seen.insert(preset.name, 1);

        CHECK(!preset.keys.isEmpty());
        for (auto it = preset.keys.cbegin(); it != preset.keys.cend(); ++it) {
            CHECK(KeyboardController::isValidKey(it.key()));
            CHECK(KeyboardController::normalizeKeyName(it.key()) == it.key());
            CHECK(it.value().isValid());
        }
    }

    for (const QString &name : expected) {
        CHECK(seen.contains(name));
        CHECK(findKeyboardPreset(name) != nullptr);
    }

    // Every original preset has a non-empty static map with at least one lit key.
    for (const KeyboardPreset &preset : presets) {
        bool hasNonBlack = false;
        for (const QColor &color : preset.keys) {
            if (color.red() != 0 || color.green() != 0 || color.blue() != 0) {
                hasNonBlack = true;
                break;
            }
        }
        CHECK(hasNonBlack);
    }
}

static void testFindKeyboardPreset()
{
    using namespace msictl;

    const KeyboardPreset *aqua = findKeyboardPreset(QStringLiteral("aqua"));
    CHECK(aqua != nullptr);
    if (aqua) {
        CHECK(aqua->name == QStringLiteral("aqua"));
        CHECK(aqua->title == QStringLiteral("Aqua"));
        CHECK(aqua == findKeyboardPreset(QStringLiteral("AQUA")));
        CHECK(aqua == findKeyboardPreset(QStringLiteral("Aqua")));
        CHECK(aqua == findKeyboardPreset(QStringLiteral(" aqua ")));
    }

    const KeyboardPreset *rainbow = findKeyboardPreset(QStringLiteral("RAINBOW-SPLIT"));
    CHECK(rainbow != nullptr);
    if (rainbow) {
        CHECK(rainbow->name == QStringLiteral("rainbow-split"));
        CHECK(rainbow->title == QStringLiteral("Rainbow Split"));
        CHECK(rainbow == findKeyboardPreset(QStringLiteral("Rainbow Split")));
    }

    CHECK(findKeyboardPreset(QStringLiteral("does-not-exist")) == nullptr);
    CHECK(findKeyboardPreset(QString()) == nullptr);
}

int main()
{
    testBuiltinPresets();
    testFindKeyboardPreset();

    const auto &presets = msictl::builtinKeyboardPresets();
    std::printf("keyboard presets: %lld built-in, %d failures\n",
                static_cast<long long>(presets.size()), g_failures);
    if (g_failures == 0) {
        for (const auto &preset : presets) {
            std::printf("  %-14s %-14s %lld keys\n",
                        preset.name.toLatin1().constData(),
                        preset.title.toLatin1().constData(),
                        static_cast<long long>(preset.keys.size()));
        }
    }
    return g_failures == 0 ? 0 : 1;
}
