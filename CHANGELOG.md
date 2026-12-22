# Changelog

## [0.2.1] - 2026-12-22

### Added

- Keyboard profile drop-down in the GUI Keyboard tab (built-in presets and
  custom profiles; selecting an entry loads it immediately).
- Existing custom keyboard profiles can be edited and overwritten: after
  changing colours/brightness/per-key colours, “保存修改 / Save changes”
  updates the selected custom profile; built-in presets remain read-only and
  can be stored as a custom copy via “另存为… / Save as…”.
- Delete button now deletes the selected custom profile (built-in presets are
  not deletable). `ListKeyboardProfiles()` also reports `builtin` and `saved`
  name arrays so the GUI can distinguish editable profiles.

### Changed

- Replaced the previous/next/save/delete button row with a profile drop-down
  plus save-changes, save-as and delete actions; Fn+Home cycling still updates
  the drop-down and status label.
- README, man pages and packaging metadata updated to 0.2.1.

## [0.2.0] - 2026-12-22

### Added

- Fn hotkey integration: `msictl-daemon` listens directly on the AT keyboard
  (`AT Translated Set 2 keyboard`, `/dev/input/event*`) for
  `EV_MSC`/`MSC_SCAN` events with 300 ms debounce.
  - Fn+F7 (scancode `0x8a`) defaults to `show_gui`, bringing up or launching
    the single-instance `msictl-gui` (session D-Bus `org.msictl.Gui`, object
    `/org/msictl/Gui`, method `Show()`), with session D-Bus activation via
    `/usr/share/dbus-1/services/org.msictl.Gui.service` and a `runuser`
    fallback.
  - Fn+Home (scancode `0x96`) defaults to `next_keyboard_profile`, cycling the
    keyboard colour profile.
  - Fn+PgUp / Fn+PgDn (both scancode `0x8e`) default to `none` and keep the
    keyboard firmware's hardware backlight adjustment; both directions emit
    the same unmapped scancode and the OS cannot distinguish direction or read
    the hardware brightness level.
  - Configurable in `/etc/msictl/config.json` under `hotkeys` (`fn_f7`,
    `fn_home`, `fn_pgup_pgdn`) with actions `show_gui`,
    `next_keyboard_profile`, `prev_keyboard_profile`, and `none` (`hardware`
    is treated as `none`).
- Keyboard colour profiles and static presets:
  - Built-in static presets extracted from the GS65 factory `0x0e` base frames
    (`default`, `aqua`, `chakra`, `disco`, `freeway`, `drain`, `plain`,
    `rainbow-split`, `roulette`; see `src/core/keyboard_presets.cpp` for the
    authoritative names and order). Dynamic `0x0b` effect packets remain
    intentionally unsupported.
  - Custom profiles saved to `/etc/msictl/keyboard-profiles/<name>.json`
    with `brightness` and per-key colours.
  - CLI: `msictl kbd profile list|save <name>|load <name>|delete <name>|next|prev`
    and `msictl hotkey fn-f7|fn-home|fn-pgup-pgdn`. `msictl status` shows the
    active keyboard profile.
  - Daemon D-Bus methods: `ListKeyboardProfiles()`,
    `SaveKeyboardProfile(name)`, `LoadKeyboardProfile(name)`,
    `DeleteKeyboardProfile(name)`, `CycleKeyboardProfile(delta)`, and
    `TriggerHotkey(action)`; the `Status()` keyboard object now includes
    `profile`.
  - GUI: active profile display, previous/next profile, save profile…, and
    delete profile controls.
- New original logo (cyan-blue fan and keycap theme, not an MSI trademark) in
  `resources/icons/msictl.svg` and 16–512 PNG sizes, installed to
  `/usr/share/icons/hicolor/...`; desktop entry
  `/usr/share/applications/msictl-gui.desktop`; session D-Bus activation file
  `/usr/share/dbus-1/services/org.msictl.Gui.service`.
- Man pages `msictl(1)`, `msictl-gui(1)`, and `msictl-daemon(8)` are now
  bilingual Chinese/English and updated to version 0.2.0.

### Changed

- Version bumped to 0.2.0.
- GUI window and tray use the new logo and the GUI runs as a single instance
  on the session D-Bus.

## [0.1.0] - 2026-12-22

### Added

- `msictl-daemon`: root systemd service exposing `org.msictl.Control` on the
  system D-Bus, with EC fan control, SteelSeries KLC per-key RGB control,
  profile storage, and a temperature watchdog that forces Cooler Boost on
  over-temperature or stalled fans and restores the previous state after
  cooldown.
- `msictl`: CLI with `status`, `monitor`, `fan mode/boost/curve/speed`,
  `shift`, `kbd color/brightness/off/apply/map`, and profile management.
- `msictl-gui`: Qt6 Widgets control panel with fan status/curve editor and
  keyboard colour/brightness/per-key controls, plus a StatusNotifierItem tray
  icon on Wayland compositors with a tray host.
- Man pages: `msictl(1)`, `msictl-gui(1)`, `msictl-daemon(8)`.
- Packaging metadata and binary packages for Arch Linux, Debian/Ubuntu,
  Fedora, and openSUSE.
- Companion `msi-ec-dkms` 0.19 packages for all four distributions, bundling
  the GPL-2.0-or-later community `msi-ec` driver source with DKMS scripts so
  it is built automatically for the running kernel.
- GPG-signed release assets: detached `.asc` signatures, `SHA256SUMS.asc`,
  Arch pacman `.sig` files, embedded RPM signatures, and the public signing
  key (`packaging/msictl-signing-key.asc`).

### Hardware support

- MSI GS65 Stealth Thin 8RF (MS-16Q2), EC firmware `16Q2EMS1.107`.
- Fan control requires the community `msi-ec` DKMS driver (Arch AUR:
  `msi-ec-dkms-git`; other distributions: build from
  <https://github.com/MControlSuite/msi-ec>) and `ec_sys` loaded with
  `write_support=1`.
- Keyboard RGB uses the safe `0x0e` feature report + `0x09` refresh protocol
  for the SteelSeries KLC keyboard (`1038:1122`). Dynamic `0x0b` effect
  packets are intentionally not sent.

### Performance

- Persistent unbuffered EC file descriptor, cached fan curves, and daemon
  status caching reduce `Status()` from ~2.7 s to ~2 ms.
- GUI status polling and actions use asynchronous D-Bus calls.
