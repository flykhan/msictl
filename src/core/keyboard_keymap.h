// Auto-generated from Askannz/msi-perkeyrgb GS65 keymap and Linux
// input-event-codes.h (X11 keycode = evdev keycode + 8).
// MIT License - see keyboard.cpp attribution header.
#pragma once

#include <QtGlobal>
#include <array>

namespace msictl::kbd_data {

struct KeyEntry {
    const char *name;
    quint8 msiKeycode;
};

// Canonical evdev-style uppercase names (KEY_ prefix stripped) -> MSI keycode.
inline constexpr std::array<KeyEntry, 104> kKeyMap = {{
    {"0", 39},
    {"1", 30},
    {"102ND", 100},
    {"2", 31},
    {"3", 32},
    {"4", 33},
    {"5", 34},
    {"6", 35},
    {"7", 36},
    {"8", 37},
    {"9", 38},
    {"A", 4},
    {"APOSTROPHE", 52},
    {"B", 5},
    {"BACKSLASH", 49},
    {"BACKSPACE", 42},
    {"C", 6},
    {"CAPSLOCK", 57},
    {"COMMA", 54},
    {"D", 7},
    {"DELETE", 76},
    {"DOT", 55},
    {"DOWN", 81},
    {"E", 8},
    {"END", 77},
    {"ENTER", 40},
    {"EQUAL", 46},
    {"ESC", 41},
    {"F", 9},
    {"F1", 58},
    {"F10", 67},
    {"F11", 68},
    {"F12", 69},
    {"F2", 59},
    {"F3", 60},
    {"F4", 61},
    {"F5", 62},
    {"F6", 63},
    {"F7", 64},
    {"F8", 65},
    {"F9", 66},
    {"FN", 240},
    {"G", 10},
    {"GRAVE", 53},
    {"H", 11},
    {"HOME", 74},
    {"I", 12},
    {"INSERT", 73},
    {"J", 13},
    {"K", 14},
    {"KP0", 98},
    {"KP1", 89},
    {"KP2", 90},
    {"KP3", 91},
    {"KP4", 92},
    {"KP5", 93},
    {"KP6", 94},
    {"KP7", 95},
    {"KP8", 96},
    {"KP9", 97},
    {"KPASTERISK", 85},
    {"KPDOT", 99},
    {"KPENTER", 88},
    {"KPMINUS", 86},
    {"KPPLUS", 87},
    {"KPSLASH", 84},
    {"L", 15},
    {"LEFT", 80},
    {"LEFTALT", 226},
    {"LEFTBRACE", 47},
    {"LEFTCTRL", 224},
    {"LEFTMETA", 227},
    {"LEFTSHIFT", 225},
    {"M", 16},
    {"MINUS", 45},
    {"N", 17},
    {"NUMLOCK", 83},
    {"O", 18},
    {"P", 19},
    {"PAGEDOWN", 78},
    {"PAGEUP", 75},
    {"PAUSE", 72},
    {"Q", 20},
    {"R", 21},
    {"RIGHT", 79},
    {"RIGHTALT", 230},
    {"RIGHTBRACE", 48},
    {"RIGHTCTRL", 228},
    {"RIGHTSHIFT", 229},
    {"S", 22},
    {"SCROLLLOCK", 71},
    {"SEMICOLON", 51},
    {"SLASH", 56},
    {"SPACE", 44},
    {"SYSRQ", 70},
    {"T", 23},
    {"TAB", 43},
    {"U", 24},
    {"UP", 82},
    {"V", 25},
    {"W", 26},
    {"X", 27},
    {"Y", 28},
    {"Z", 29}
}};

struct RegionEntry {
    const char *name;
    quint8 id;
    std::array<quint8, 42> keycodes;
};

// Slot order matches msi-perkeyrgb REGION_KEYCODES; 0 marks an empty slot.
inline constexpr std::array<RegionEntry, 4> kRegions = {{
    {
        "alphanum", 0x2a,
        {
            4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17,
            18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
            32, 33, 34, 35, 36, 37, 38, 39, 58, 59, 60, 61, 62, 63
        },
    },
    {
        "enter", 0x0b,
        {
            40, 49, 50, 100, 135, 136, 137, 138, 139, 144, 145, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
        },
    },
    {
        "modifiers", 0x18,
        {
            41, 42, 43, 44, 45, 46, 47, 48, 51, 52, 53, 54, 55, 56,
            57, 101, 224, 225, 226, 227, 228, 229, 230, 240, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
        },
    },
    {
        "numpad", 0x24,
        {
            64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77,
            78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91,
            92, 93, 94, 95, 96, 97, 98, 99, 0, 0, 0, 0, 0, 0
        },
    },
}};

} // namespace msictl::kbd_data
