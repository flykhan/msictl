// SPDX-License-Identifier: MIT
//
// Built-in static keyboard lighting presets for the MSI GS65 SteelSeries KLC
// keyboard (USB 1038:1122).
//
// Preset data is derived from Askannz/msi-perkeyrgb (MIT License), specifically
// protocol_data/presets/2.json, the GS65 vendor preset capture.  That capture
// contains 0x0e per-key region feature reports (524 bytes each), 0x0b dynamic
// effect packets and 0x1c metadata.  msictl must never send 0x0b packets, so
// each preset is reduced to a static per-key snapshot:
//
//   * 0x0e layout: 4-byte header [0x0e, 0x00, region, 0x00] followed by 42
//     slots of 12 bytes:
//       [base R,G,B][reactive R,G,B][duration LE16][effect id][mode][reserved][MSI keycode]
//     mode == 1 means an inline static base colour (used by "plain");
//     mode == 0 links the key to an effect id defined by a 0x0b packet.
//   * 0x0b packets were inspected offline only: their start colour lives at
//     offset 0x84 (6 bytes; each channel is two nibble-swapped bytes, decoded as
//     ((b0 & 0xF0) >> 4) | ((b1 & 0x0F) << 4)).  All captured 0x0e base colours
//     except "plain" are black, so the 0x0b start colour is used as the static
//     equivalent for those presets.  When a key references an effect id with no
//     usable 0x0b packet (aqua effect 0), the preset's dominant colour is used.
//   * "roulette" 0x0b slots start black; their static colours are derived from
//     the first non-zero transition delta, normalised to max channel 255.
//   * MSI keycodes are mapped through keyboard_keymap.h to canonical evdev
//     names.  Keycodes not present in the GS65 map are dropped, and keys not
//     covered by the captured 0x0e regions stay off (black) when applied.
//
// The tables below are compact colour groups; each group lists space-separated
// canonical key names from KeyboardController::supportedKeyNames().

#include "core/keyboard_presets.h"

#include <iterator>

namespace msictl {
namespace {

struct ColorGroup {
    QRgb rgb;         // 0xAARRGGBB, opaque
    const char *keys; // space-separated canonical evdev key names; nullptr terminates
};

struct PresetDef {
    const char *name;
    const char *title;
    const ColorGroup *groups;
};

// 0x0e frames only mark keys as effect id 0 (no inline base colour).
// The matching 0x0b slot 0 starts at #FFAA00; the 68 keys covered by the
// captured 0x0e regions (no 0x13 region in this preset) use that colour.
constexpr ColorGroup kDefaultGroups[] = {
    // #FFAA00 (68 keys, effect 0)
    {0xFFFFAA00u,
     "0 1 102ND 2 3 4 5 6 7 8 9 A APOSTROPHE B BACKSLASH BACKSPACE C CAPSLOCK COMMA D DOT E ENTER "
     "EQUAL ESC F F1 F2 F3 F4 F5 F6 FN G GRAVE H I J K L LEFTALT LEFTBRACE LEFTCTRL LEFTMETA "
     "LEFTSHIFT M MINUS N O P Q R RIGHTALT RIGHTBRACE RIGHTCTRL RIGHTSHIFT S SEMICOLON SLASH SPACE "
     "T TAB U V W X Y Z"},
    {0, nullptr},
};

// 0x0e frames are effect-only, so the 0x0b effect start colour #009DFF is
// used.  Effect slots 1..5 all start at the same aqua colour; the three
// keys assigned effect 0 (which has no 0x0b packet) use the same theme
// colour as a fallback.
constexpr ColorGroup kAquaGroups[] = {
    // #009DFF (87 keys, effects 1..5 + fallback)
    {0xFF009DFFu,
     "0 1 102ND 2 3 4 5 6 7 8 9 A APOSTROPHE B BACKSLASH BACKSPACE C CAPSLOCK COMMA D DELETE DOT "
     "DOWN E END ENTER EQUAL ESC F F1 F10 F11 F12 F2 F3 F4 F5 F6 F7 F8 F9 FN G GRAVE H HOME I "
     "INSERT J K L LEFT LEFTALT LEFTBRACE LEFTCTRL LEFTMETA LEFTSHIFT M MINUS N O P PAGEDOWN "
     "PAGEUP PAUSE Q R RIGHT RIGHTALT RIGHTBRACE RIGHTCTRL RIGHTSHIFT S SCROLLLOCK SEMICOLON SLASH "
     "SPACE SYSRQ T TAB U UP V W X Y Z"},
    {0, nullptr},
};

// 0x0e frames are effect-only; both 0x0b effect slots (0 and 1) start at
// #FF0000, so the static snapshot is uniformly red.
constexpr ColorGroup kChakraGroups[] = {
    // #FF0000 (87 keys, effects 0,1)
    {0xFFFF0000u,
     "0 1 102ND 2 3 4 5 6 7 8 9 A APOSTROPHE B BACKSLASH BACKSPACE C CAPSLOCK COMMA D DELETE DOT "
     "DOWN E END ENTER EQUAL ESC F F1 F10 F11 F12 F2 F3 F4 F5 F6 F7 F8 F9 FN G GRAVE H HOME I "
     "INSERT J K L LEFT LEFTALT LEFTBRACE LEFTCTRL LEFTMETA LEFTSHIFT M MINUS N O P PAGEDOWN "
     "PAGEUP PAUSE Q R RIGHT RIGHTALT RIGHTBRACE RIGHTCTRL RIGHTSHIFT S SCROLLLOCK SEMICOLON SLASH "
     "SPACE SYSRQ T TAB U UP V W X Y Z"},
    {0, nullptr},
};

// 0x0e frames are effect-only; the sole 0x0b effect slot (0) starts at
// #FF0000, so the static snapshot is uniformly red.
constexpr ColorGroup kDiscoGroups[] = {
    // #FF0000 (87 keys, effect 0)
    {0xFFFF0000u,
     "0 1 102ND 2 3 4 5 6 7 8 9 A APOSTROPHE B BACKSLASH BACKSPACE C CAPSLOCK COMMA D DELETE DOT "
     "DOWN E END ENTER EQUAL ESC F F1 F10 F11 F12 F2 F3 F4 F5 F6 F7 F8 F9 FN G GRAVE H HOME I "
     "INSERT J K L LEFT LEFTALT LEFTBRACE LEFTCTRL LEFTMETA LEFTSHIFT M MINUS N O P PAGEDOWN "
     "PAGEUP PAUSE Q R RIGHT RIGHTALT RIGHTBRACE RIGHTCTRL RIGHTSHIFT S SCROLLLOCK SEMICOLON SLASH "
     "SPACE SYSRQ T TAB U UP V W X Y Z"},
    {0, nullptr},
};

// 0x0e frames are effect-only; each key's effect id selects the starting
// colour of the matching 0x0b slot (a 6-colour freeway stripe palette).
constexpr ColorGroup kFreewayGroups[] = {
    // #FF0000 (18 keys, effect 0)
    {0xFFFF0000u,
     "DELETE ESC F1 F10 F11 F12 F2 F3 F4 F5 F6 F7 F8 F9 INSERT PAUSE SCROLLLOCK SYSRQ"},
    // #FFAA00 (15 keys, effect 1)
    {0xFFFFAA00u,
     "0 1 2 3 4 5 6 7 8 9 BACKSPACE EQUAL GRAVE HOME MINUS"},
    // #FFFF00 (15 keys, effect 2)
    {0xFFFFFF00u,
     "BACKSLASH E I LEFTBRACE O P PAGEUP Q R RIGHTBRACE T TAB U W Y"},
    // #00FF00 (14 keys, effect 3)
    {0xFF00FF00u,
     "A APOSTROPHE CAPSLOCK D ENTER F G H J K L PAGEDOWN S SEMICOLON"},
    // #00FFFF (14 keys, effect 4)
    {0xFF00FFFFu,
     "B C COMMA DOT END LEFTSHIFT M N RIGHTSHIFT SLASH UP V X Z"},
    // #B700FF (11 keys, effect 5)
    {0xFFB700FFu,
     "102ND DOWN FN LEFT LEFTALT LEFTCTRL LEFTMETA RIGHT RIGHTALT RIGHTCTRL SPACE"},
    {0, nullptr},
};

// 0x0e frames are effect-only; the 0x0b effect slot 0 starts at #FF0000
// (two 0x0b packets share slot 0; both start red, later one wins).
constexpr ColorGroup kDrainGroups[] = {
    // #FF0000 (87 keys, effect 0)
    {0xFFFF0000u,
     "0 1 102ND 2 3 4 5 6 7 8 9 A APOSTROPHE B BACKSLASH BACKSPACE C CAPSLOCK COMMA D DELETE DOT "
     "DOWN E END ENTER EQUAL ESC F F1 F10 F11 F12 F2 F3 F4 F5 F6 F7 F8 F9 FN G GRAVE H HOME I "
     "INSERT J K L LEFT LEFTALT LEFTBRACE LEFTCTRL LEFTMETA LEFTSHIFT M MINUS N O P PAGEDOWN "
     "PAGEUP PAUSE Q R RIGHT RIGHTALT RIGHTBRACE RIGHTCTRL RIGHTSHIFT S SCROLLLOCK SEMICOLON SLASH "
     "SPACE SYSRQ T TAB U UP V W X Y Z"},
    {0, nullptr},
};

// The only preset with real inline 0x0e base colours: 84 keys are mode 1
// with #FFAA00.  Three keys (SCROLLLOCK/PAUSE/INSERT) are mode 0/effect 0;
// they are filled with #FFAA00 so the plain preset stays uniform.
constexpr ColorGroup kPlainGroups[] = {
    // #FFAA00 (87 keys, inline base colour)
    {0xFFFFAA00u,
     "0 1 102ND 2 3 4 5 6 7 8 9 A APOSTROPHE B BACKSLASH BACKSPACE C CAPSLOCK COMMA D DELETE DOT "
     "DOWN E END ENTER EQUAL ESC F F1 F10 F11 F12 F2 F3 F4 F5 F6 F7 F8 F9 FN G GRAVE H HOME I "
     "INSERT J K L LEFT LEFTALT LEFTBRACE LEFTCTRL LEFTMETA LEFTSHIFT M MINUS N O P PAGEDOWN "
     "PAGEUP PAUSE Q R RIGHT RIGHTALT RIGHTBRACE RIGHTCTRL RIGHTSHIFT S SCROLLLOCK SEMICOLON SLASH "
     "SPACE SYSRQ T TAB U UP V W X Y Z"},
    {0, nullptr},
};

// 0x0e frames are effect-only; each key's effect id (0..8) selects the
// start colour of the matching 0x0b slot, grouped here by colour.
// effect ids: red=0/6, green=1, magenta=2/5, blue=3, cyan=4,
// orange=7, yellow=8 (slot 9 is defined but unused).
constexpr ColorGroup kRainbowSplitGroups[] = {
    // #FF0000 (15 keys, effects 0,6)
    {0xFFFF0000u,
     "8 9 COMMA DOT F7 F8 FN I INSERT K L O PAUSE RIGHTALT SCROLLLOCK"},
    // #00FF00 (12 keys, effect 1)
    {0xFF00FF00u,
     "1 A CAPSLOCK ESC GRAVE LEFTALT LEFTCTRL LEFTMETA LEFTSHIFT Q TAB Z"},
    // #FF00FF (11 keys, effects 2,5)
    {0xFFFF00FFu,
     "102ND 6 7 F5 F6 H J M N U Y"},
    // #0000FF (11 keys, effect 3)
    {0xFF0000FFu,
     "4 5 B F F3 F4 G R SPACE T V"},
    // #00FFFF (10 keys, effect 4)
    {0xFF00FFFFu,
     "2 3 C D E F1 F2 S W X"},
    // #FFAA00 (16 keys, effect 7)
    {0xFFFFAA00u,
     "0 APOSTROPHE DOWN END F10 F9 LEFT LEFTBRACE MINUS P RIGHT RIGHTCTRL RIGHTSHIFT SEMICOLON "
     "SLASH UP"},
    // #FFFF00 (12 keys, effect 8)
    {0xFFFFFF00u,
     "BACKSLASH BACKSPACE DELETE ENTER EQUAL F11 F12 HOME PAGEDOWN PAGEUP RIGHTBRACE SYSRQ"},
    {0, nullptr},
};

// 0x0e frames are effect-only.  The roulette 0x0b slots have a black start
// colour, so each slot's static colour is derived from its first non-zero
// transition delta, normalised to full brightness:
// effect 0 -> #FF0000, effect 1 -> #FF6400, effect 2 -> #9500FF,
// effect 3 -> #0000FF (slot 4 is defined but unused).
constexpr ColorGroup kRouletteGroups[] = {
    // #FF0000 (36 keys, effect 0)
    {0xFFFF0000u,
     "0 2 3 4 5 6 7 8 9 BACKSPACE E EQUAL F1 F10 F11 F12 F2 F3 F4 F5 F6 F7 F8 F9 I LEFTBRACE MINUS "
     "O P R RIGHTBRACE SYSRQ T U W Y"},
    // #FF6400 (9 keys, effect 1)
    {0xFFFF6400u,
     "1 A CAPSLOCK ESC GRAVE LEFTCTRL LEFTSHIFT Q TAB"},
    // #9500FF (9 keys, effect 2)
    {0xFF9500FFu,
     "BACKSLASH DELETE END ENTER HOME PAGEDOWN PAGEUP RIGHT UP"},
    // #0000FF (33 keys, effect 3)
    {0xFF0000FFu,
     "102ND APOSTROPHE B C COMMA D DOT DOWN F FN G H INSERT J K L LEFT LEFTALT LEFTMETA M N PAUSE "
     "RIGHTALT RIGHTCTRL RIGHTSHIFT S SCROLLLOCK SEMICOLON SLASH SPACE V X Z"},
    {0, nullptr},
};

constexpr PresetDef kPresetDefs[] = {
    {"default", "Default", kDefaultGroups},
    {"aqua", "Aqua", kAquaGroups},
    {"chakra", "Chakra", kChakraGroups},
    {"disco", "Disco", kDiscoGroups},
    {"freeway", "Freeway", kFreewayGroups},
    {"drain", "Drain", kDrainGroups},
    {"plain", "Plain", kPlainGroups},
    {"rainbow-split", "Rainbow Split", kRainbowSplitGroups},
    {"roulette", "Roulette", kRouletteGroups},
};

QMap<QString, QColor> buildKeyMap(const ColorGroup *groups)
{
    QMap<QString, QColor> keys;
    for (const ColorGroup *group = groups; group->keys; ++group) {
        const QColor color = QColor::fromRgb(group->rgb);
        const char *p = group->keys;
        while (*p) {
            while (*p == ' ') {
                ++p;
            }
            const char *start = p;
            while (*p && *p != ' ') {
                ++p;
            }
            if (p > start) {
                keys.insert(QString::fromLatin1(start, static_cast<int>(p - start)), color);
            }
        }
    }
    return keys;
}

} // namespace

const QVector<KeyboardPreset> &builtinKeyboardPresets()
{
    static const QVector<KeyboardPreset> presets = [] {
        QVector<KeyboardPreset> out;
        out.reserve(static_cast<qsizetype>(std::size(kPresetDefs)));
        for (const PresetDef &def : kPresetDefs) {
            KeyboardPreset preset;
            preset.name = QString::fromLatin1(def.name);
            preset.title = QString::fromLatin1(def.title);
            preset.keys = buildKeyMap(def.groups);
            out.append(preset);
        }
        return out;
    }();
    return presets;
}

const KeyboardPreset *findKeyboardPreset(const QString &name)
{
    QString needle = name.trimmed().toLower();
    needle.replace(QLatin1Char(' '), QLatin1Char('-'));
    for (const KeyboardPreset &preset : builtinKeyboardPresets()) {
        if (preset.name == needle) {
            return &preset;
        }
    }
    return nullptr;
}

} // namespace msictl
