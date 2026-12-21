# Changelog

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
