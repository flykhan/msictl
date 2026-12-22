#
# spec file for package msictl
#
# Copyright (c) 2026 flykhan
#
# All modifications and additions to the file contributed by third parties
# remain the property of their copyright owners, unless otherwise agreed
# upon. The license for this file, and modifications and additions to the
# file, is the same license as for the pristine package itself (unless the
# license for the pristine package is not an Open Source License, in which
# case the license is the MIT License). An "Open Source License" is a
# license that conforms to the Open Source Definition (Version 1.9)
# published by the Open Source Initiative.

Name:           msictl
Version:        0.2.1
Release:        0
Summary:        Fan and keyboard RGB control tool for MSI GS65
License:        MIT
Group:          System/Base
URL:            https://github.com/flykhan/msictl
Source0:        %{name}-%{version}.tar.gz
BuildArch:      x86_64
%define         debug_package %{nil}

# Build dependencies (package names verified against openSUSE Tumbleweed).
BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  pkgconf-pkg-config
BuildRequires:  qt6-base-devel
BuildRequires:  libhidapi-devel
BuildRequires:  systemd-rpm-macros

# Runtime dependencies (Qt6 base runtime and hidapi).
Requires:       libQt6Core6
Requires:       libQt6Gui6
Requires:       libQt6Widgets6
Requires:       libQt6DBus6
Requires:       libhidapi-hidraw0
Requires:       dbus-1
Requires:       systemd

# The community msi-ec DKMS driver is not shipped in this package.
Suggests:       msi-ec-dkms

%description
msictl is a C++20/Qt6 tool for controlling fans and per-key SteelSeries KLC
RGB keyboard backlighting on the MSI GS65 Stealth Thin 8RF (MS-16Q2).

It provides:
  * msictl       - command line interface
  * msictl-gui   - Qt6 Widgets graphical interface
  * msictl-daemon - root system service exposing D-Bus org.msictl.Control

Features include fan mode/boost/shift control, reading and writing fan
curves, temperature safety watchdog, and keyboard color/brightness control.

IMPORTANT: This package does NOT include the external community msi-ec
DKMS driver, which is required for MSI GS65 EC support (the in-kernel
msi-ec driver does not support firmware 16Q2EMS1.107). Install it
separately from:
  https://github.com/MControlSuite/msi-ec
For example, build and install the DKMS module from that repository and
verify that /sys/devices/platform/msi-ec/fw_version is available after
loading the msi_ec module.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -DCMAKE_BUILD_TYPE=Release
%cmake_build

%check
%ctest

%install
%cmake_install

# systemd unit: use the distribution binary path /usr/bin instead of /usr/local/bin.
install -Dm644 packaging/msictl-daemon.service %{buildroot}%{_unitdir}/msictl-daemon.service
sed -i 's|^ExecStart=.*|ExecStart=/usr/bin/msictl-daemon|' %{buildroot}%{_unitdir}/msictl-daemon.service

# D-Bus policy, udev rule, kernel module configuration.
install -Dm644 packaging/org.msictl.Control.conf %{buildroot}%{_datadir}/dbus-1/system.d/org.msictl.Control.conf
install -Dm644 packaging/99-msictl.rules %{buildroot}%{_udevrulesdir}/99-msictl.rules
install -Dm644 packaging/ec_sys.conf %{buildroot}%{_prefix}/lib/modprobe.d/ec_sys.conf
install -Dm644 packaging/ec_sys-modules.conf %{buildroot}%{_prefix}/lib/modules-load.d/ec_sys.conf

# Runtime configuration and profile directory.
install -Dm644 packaging/config.json %{buildroot}%{_sysconfdir}/msictl/config.json
install -d %{buildroot}%{_sysconfdir}/msictl/profiles
install -d %{buildroot}%{_sysconfdir}/msictl/keyboard-profiles

%post
%systemd_post msictl-daemon.service
if command -v udevadm >/dev/null 2>&1; then
    udevadm control --reload-rules >/dev/null 2>&1 || true
    udevadm trigger --subsystem-match=hidraw >/dev/null 2>&1 || true
fi
if command -v dbus-send >/dev/null 2>&1; then
    dbus-send --system --type=method_call --dest=org.freedesktop.DBus \
        / org.freedesktop.DBus.ReloadConfig >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t %{_datadir}/icons/hicolor >/dev/null 2>&1 || true
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q %{_datadir}/applications >/dev/null 2>&1 || true
fi
exit 0

%preun
%systemd_preun msictl-daemon.service
exit 0

%postun
%systemd_postun_with_restart msictl-daemon.service
if command -v udevadm >/dev/null 2>&1; then
    udevadm control --reload-rules >/dev/null 2>&1 || true
    udevadm trigger --subsystem-match=hidraw >/dev/null 2>&1 || true
fi
if command -v dbus-send >/dev/null 2>&1; then
    dbus-send --system --type=method_call --dest=org.freedesktop.DBus \
        / org.freedesktop.DBus.ReloadConfig >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t %{_datadir}/icons/hicolor >/dev/null 2>&1 || true
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q %{_datadir}/applications >/dev/null 2>&1 || true
fi
exit 0

%files
%license LICENSE
%doc README.md
%{_bindir}/msictl
%{_bindir}/msictl-gui
%{_bindir}/msictl-daemon
%{_mandir}/man1/msictl.1*
%{_mandir}/man1/msictl-gui.1*
%{_mandir}/man8/msictl-daemon.8*
%{_unitdir}/msictl-daemon.service
%{_datadir}/dbus-1/system.d/org.msictl.Control.conf
%{_datadir}/dbus-1/services/org.msictl.Gui.service
%{_datadir}/applications/msictl-gui.desktop
%{_datadir}/icons/hicolor/scalable/apps/msictl.svg
%{_datadir}/icons/hicolor/*/apps/msictl.png
%{_udevrulesdir}/99-msictl.rules
%{_prefix}/lib/modprobe.d/ec_sys.conf
%{_prefix}/lib/modules-load.d/ec_sys.conf
%dir %{_sysconfdir}/msictl
%config(noreplace) %{_sysconfdir}/msictl/config.json
%dir %{_sysconfdir}/msictl/profiles
%dir %{_sysconfdir}/msictl/keyboard-profiles

%changelog
* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.2.1-0
- Keyboard profile drop-down in GUI; edit/overwrite custom profiles, save-as
  for built-ins, delete selected custom profile
- ListKeyboardProfiles reports builtin/saved name arrays

* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.2.0-0
- Fn hotkey integration (Fn+F7 shows GUI, Fn+Home cycles keyboard profiles)
- Built-in vendor-equivalent static keyboard presets, custom profile saving
- Original logo, desktop entry, icons and session D-Bus activation
- Bilingual Chinese/English man pages and CLI/GUI help

* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.1.0-0
- Initial openSUSE package for msictl 0.1.0
