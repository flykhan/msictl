#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${BUILD:-$ROOT/build}"

if [[ $EUID -ne 0 ]]; then
  echo "install.sh must be run as root (sudo $0)" >&2
  exit 1
fi

for bin in msictl-daemon msictl msictl-gui; do
  if [[ ! -x "$BUILD/$bin" ]]; then
    echo "missing $BUILD/$bin; build first: cmake -S $ROOT -B $BUILD && cmake --build $BUILD -j" >&2
    exit 1
  fi
done

install -Dm755 "$BUILD/msictl-daemon" /usr/local/bin/msictl-daemon
install -Dm755 "$BUILD/msictl" /usr/local/bin/msictl
install -Dm755 "$BUILD/msictl-gui" /usr/local/bin/msictl-gui

install -Dm644 "$ROOT/man/msictl.1" /usr/local/share/man/man1/msictl.1
install -Dm644 "$ROOT/man/msictl-gui.1" /usr/local/share/man/man1/msictl-gui.1
install -Dm644 "$ROOT/man/msictl-daemon.8" /usr/local/share/man/man8/msictl-daemon.8

install -Dm644 "$ROOT/packaging/msictl-daemon.service" /etc/systemd/system/msictl-daemon.service
install -Dm644 "$ROOT/packaging/org.msictl.Control.conf" /etc/dbus-1/system.d/org.msictl.Control.conf
install -Dm644 "$ROOT/packaging/ec_sys.conf" /etc/modprobe.d/ec_sys.conf
install -Dm644 "$ROOT/packaging/ec_sys-modules.conf" /etc/modules-load.d/ec_sys.conf
install -Dm644 "$ROOT/packaging/99-msictl.rules" /etc/udev/rules.d/99-msictl.rules

install -d /etc/msictl/profiles
if [[ ! -f /etc/msictl/config.json ]]; then
  install -Dm644 "$ROOT/packaging/config.json" /etc/msictl/config.json
fi

modprobe ec_sys write_support=1 2>/dev/null || true
udevadm control --reload-rules 2>/dev/null || true
udevadm trigger --subsystem-match=hidraw 2>/dev/null || true
systemctl daemon-reload
systemctl enable --now msi-ec.service 2>/dev/null || true
modprobe msi_ec 2>/dev/null || true
systemctl enable --now msictl-daemon.service
systemctl restart msictl-daemon.service

for _ in $(seq 1 30); do
  if busctl --system status org.msictl.Control >/dev/null 2>&1; then
    break
  fi
  sleep 0.2
done

if command -v mandb >/dev/null 2>&1; then
  mandb -q >/dev/null 2>&1 || true
fi

echo "msictl installed. Try: msictl status"
