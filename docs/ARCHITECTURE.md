# msictl architecture and implementation contract

Hardware target: MSI GS65 Stealth Thin 8RF (MS-16Q2), EC firmware 16Q2EMS1.107,
SteelSeries KLC per-key RGB keyboard (USB 1038:1122).

## Components

- `msictl_core` (static library, Qt6::Core + hidapi):
  - `src/core/types.{h,cpp}`: shared data types, JSON serialization, built-in presets.
  - `src/core/ec.{h,cpp}`: direct EC RAM access through `/sys/kernel/debug/ec/ec0/io`
    (fallback `/dev/ec`). Reads work with ec_sys; writes need `write_support=1`.
  - `src/core/fan_controller.{h,cpp}`: fan mode, cooler boost, shift mode, temps/RPM,
    fan curve read/write/validation, safety checks.
  - `src/core/keyboard.{h,cpp}`: SteelSeries KLC protocol (0x0e feature + 0x09 refresh),
    GS65 keymap, brightness scaling, state tracking.
- `msictl-daemon` (root, systemd system service, Qt6::DBus):
  owns hardware access, exposes `org.msictl.Control` on the system bus, stores
  profiles under `/etc/msictl/profiles`, runs a temperature watchdog.
- `msictl` CLI: unprivileged client calling the daemon over the system bus.
- `msictl-gui`: unprivileged Qt6 Widgets client calling the same D-Bus methods.

## D-Bus interface `org.msictl.Control`

Service: `org.msictl.Control`
Object path: `/org/msictl/Control`
Interface: `org.msictl.Control`

Every method returns a JSON string. On success the object contains `"ok": true`;
on failure `"ok": false, "error": "message"`.

- `QString Status()` — full status (firmware, cpu/gpu temp+rpm, fan/shift mode,
  cooler boost, curves, keyboard state, safety thresholds).
- `QString GetFanCurve()` — `{"ok":true,"cpu":{"temps":[...],"speeds":[...]},"gpu":{...}}`
- `QString SetFanCurve(QString cpuJson, QString gpuJson, bool applyAdvanced)`
- `QString SetFanMode(QString mode)` — `auto` | `silent` | `advanced`
- `QString SetCoolerBoost(bool on)`
- `QString SetShiftMode(QString mode)` — `eco` | `comfort` | `sport` | `turbo`
- `QString SetFanSpeedPercent(int percent)` — flat curve, switches to advanced.
- `QString SetKeyboardAll(QString color)` — `#RRGGBB` or `off`
- `QString SetKeyboardMap(QString json, bool merge)` — JSON object
  `{"A":"#ff0000","W":"#00ff00"}`
- `QString SetKeyboardBrightness(int percent)` — 0..100
- `QString KeyboardOff()`
- `QString ListProfiles()`
- `QString SaveProfile(QString name)`
- `QString LoadProfile(QString name)`
- `QString DeleteProfile(QString name)`

## Fan EC layout (MS-16Q2)

- CPU temp `0x68`, GPU temp `0x80`
- CPU fan tach `0xCC` (2 bytes big-endian, rpm = 480000 / raw), GPU `0xCA`
- CPU curve temps `0x6A..0x6F` (6 bytes), speeds `0x72..0x78` (7 bytes)
- GPU curve temps `0x82..0x87` (6 bytes), speeds `0x8A..0x90` (7 bytes)
- fan mode `0xF4`: auto `0x0D`, silent `0x1D`, advanced `0x8D`
  (firmware `.107` boots with raw `0x0C`; treat `0x0C` as auto on read)
- cooler boost `0x98` bit 7
- shift mode `0xF2`: eco `0xC2`, comfort `0xC1`, sport `0xC0`, turbo `0xC4`
  (`0x80` means unspecified)
- `msi-ec` sysfs path: `/sys/devices/platform/msi-ec`

## Keyboard protocol

- 4 regions: alphanum `0x2A`, enter `0x0B`, modifiers `0x18`, numpad `0x24`
- Feature report `0x0E`, 524 bytes: 4-byte header, 42 key slots x 12 bytes,
  16-byte tail `00*14 08 39`.
- Each slot: `[r,g,b, 0,0,0,0,0,0,1,0, keycode]` for an active key, or 12 zero bytes.
- Output refresh report `0x09`, 64 bytes (`09` + 63 zero bytes).
- Never send `0x0B` effect packets (can lock the RGB controller).

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```
