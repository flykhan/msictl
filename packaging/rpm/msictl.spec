Name:           msictl
Version:        0.2.1
Release:        1%{?dist}
Summary:        Fan and keyboard RGB control for MSI GS65 (MS-16Q2)
License:        MIT
URL:            https://github.com/flykhan/msictl
Source0:        %{name}-%{version}.tar.gz
BuildArch:      x86_64

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  pkgconf-pkg-config
BuildRequires:  qt6-qtbase-devel
BuildRequires:  hidapi-devel
BuildRequires:  systemd-rpm-macros

Requires:       qt6-qtbase
Requires:       qt6-qtbase-gui
Requires:       hidapi
Requires:       dbus
Requires:       systemd

# Fan control needs the out-of-tree community msi-ec DKMS driver, which is
# distributed separately (https://github.com/MControlSuite/msi-ec) and is not
# part of this package.
Recommends:     dkms
Suggests:       msi-ec-dkms

%description
msictl is a control suite for MSI GS65 Stealth Thin 8RF (MS-16Q2) laptops:

- msictl: command-line interface for fan mode, Cooler Boost, Shift mode,
  fan curves, fixed fan speed, temperature safety watchdog, profiles and
  SteelSeries per-key RGB keyboard control.
- msictl-gui: Qt6 Widgets graphical frontend with tray icon.
- msictl-daemon: root systemd service exposing org.msictl.Control on the
  system D-Bus.

Fan control requires the external community msi-ec DKMS driver
(https://github.com/MControlSuite/msi-ec) to be installed separately; it is
NOT bundled in this package. The driver must be built and loaded for the
running kernel, after which /sys/devices/platform/msi-ec should exist.
Keyboard RGB control uses hidraw/hidapi and the udev rule shipped with this
package. Users in the wheel group may talk to the daemon over D-Bus.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -DCMAKE_BUILD_TYPE=Release
%cmake_build

%check
%ctest

%install
%cmake_install

install -Dpm0644 packaging/msictl-daemon.service \
    %{buildroot}%{_unitdir}/msictl-daemon.service
sed -i 's|^ExecStart=.*|ExecStart=/usr/bin/msictl-daemon|' \
    %{buildroot}%{_unitdir}/msictl-daemon.service

install -Dpm0644 packaging/org.msictl.Control.conf \
    %{buildroot}%{_datadir}/dbus-1/system.d/org.msictl.Control.conf
install -Dpm0644 packaging/99-msictl.rules \
    %{buildroot}%{_udevrulesdir}/99-msictl.rules
install -Dpm0644 packaging/ec_sys.conf \
    %{buildroot}%{_prefix}/lib/modprobe.d/ec_sys.conf
install -Dpm0644 packaging/ec_sys-modules.conf \
    %{buildroot}%{_prefix}/lib/modules-load.d/ec_sys.conf
install -Dpm0644 packaging/config.json \
    %{buildroot}%{_sysconfdir}/msictl/config.json
install -d %{buildroot}%{_sysconfdir}/msictl/profiles
install -d %{buildroot}%{_sysconfdir}/msictl/keyboard-profiles

%post
%systemd_post msictl-daemon.service
# Reload udev rules and D-Bus policy.  Every step is best-effort so that
# scriptlets succeed in containers/chroots where systemd or udev is not
# running as PID 1.
if [ -x /usr/bin/udevadm ]; then
    /usr/bin/udevadm control --reload-rules >/dev/null 2>&1 || :
fi
if [ -d /run/systemd/system ] && command -v systemctl >/dev/null 2>&1; then
    systemctl try-reload-or-restart dbus.service >/dev/null 2>&1 || :
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t %{_datadir}/icons/hicolor >/dev/null 2>&1 || :
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database -q %{_datadir}/applications >/dev/null 2>&1 || :
fi

%preun
%systemd_preun msictl-daemon.service
if [ -x /usr/bin/udevadm ]; then
    /usr/bin/udevadm control --reload-rules >/dev/null 2>&1 || :
fi
if [ -d /run/systemd/system ] && command -v systemctl >/dev/null 2>&1; then
    systemctl try-reload-or-restart dbus.service >/dev/null 2>&1 || :
fi

%postun
%systemd_postun_with_restart msictl-daemon.service

%files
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
%license LICENSE
%doc README.md

%changelog
* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.2.1-1
- Keyboard profile drop-down in GUI; edit/overwrite custom profiles, save-as
  for built-ins, delete selected custom profile
- ListKeyboardProfiles reports builtin/saved name arrays

* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.2.0-1
- Fn hotkey integration (Fn+F7 shows GUI, Fn+Home cycles keyboard profiles)
- Built-in vendor-equivalent static keyboard presets, custom profile saving
- Original logo, desktop entry, icons and session D-Bus activation
- Bilingual Chinese/English man pages and CLI/GUI help

* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.1.0-1
- Initial RPM package for msictl 0.1.0
