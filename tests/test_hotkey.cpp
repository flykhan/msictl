// Pure in-memory tests for HotkeyListener scancode mapping and lifecycle.
// Deliberately does not call start() so it never touches /dev/input.

#include "core/hotkey_listener.h"

#include <QString>

#include <cstdio>

namespace {

int g_failures = 0;

void checkImpl(bool condition, const char *expr, const char *file, int line)
{
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
    }
}

} // namespace

#define CHECK(cond) checkImpl((cond), #cond, __FILE__, __LINE__)

static void testScancodeMapping()
{
    using HL = msictl::HotkeyListener;

    CHECK(HL::actionForScancode(0x8a) == QStringLiteral("fn_f7"));
    CHECK(HL::actionForScancode(0x96) == QStringLiteral("fn_home"));
    CHECK(HL::actionForScancode(0x8e) == QStringLiteral("fn_pgup_pgdn"));

    // Fn key repeat, zero, and other unmapped scancodes are ignored.
    CHECK(HL::actionForScancode(0x75).isEmpty());
    CHECK(HL::actionForScancode(0).isEmpty());
    CHECK(HL::actionForScancode(0xff).isEmpty());
}

static void testLifecycle()
{
    msictl::HotkeyListener listener;
    CHECK(!listener.isRunning());

    // stop() and destruction must be safe without a prior start().
    listener.stop();
    listener.stop();
    CHECK(!listener.isRunning());

    {
        msictl::HotkeyListener scoped;
        CHECK(!scoped.isRunning());
    }

    {
        msictl::HotkeyListener scoped;
        scoped.stop();
        CHECK(!scoped.isRunning());
    }
    CHECK(!listener.isRunning());
}

int main()
{
    testScancodeMapping();
    testLifecycle();

    if (g_failures != 0) {
        std::fprintf(stderr, "%d hotkey test check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("All hotkey core checks passed\n");
    return 0;
}
