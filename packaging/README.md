# Packaging msictl

`msictl` 0.1.0 is packaged for Arch Linux, Ubuntu 24.04, Debian 13,
Fedora 43, and openSUSE Tumbleweed.  Binary packages are attached to the
GitHub Release (`v0.1.0`); this directory contains the packaging metadata
used to build them.

| Distribution | Metadata | Binary package |
|---|---|---|
| Arch Linux | `packaging/arch/PKGBUILD`, `packaging/arch/msictl.install` | `msictl-0.1.0-1-x86_64.pkg.tar.zst` |
| Ubuntu 24.04 | `debian/`, `packaging/deb/README.md` | `msictl_0.1.0-1_ubuntu24.04_amd64.deb` |
| Debian 13 | `debian/`, `packaging/deb/README.md` | `msictl_0.1.0-1_debian13_amd64.deb` |
| Fedora 43 | `packaging/rpm/msictl.spec`, `packaging/rpm/README.md` | `msictl-0.1.0-1.fc43.x86_64.rpm` |
| openSUSE Tumbleweed | `packaging/suse/msictl.spec` | `msictl-0.1.0-0.x86_64.rpm` |

## Common install layout

All packages install:

- `/usr/bin/msictl`, `/usr/bin/msictl-gui`, `/usr/bin/msictl-daemon`
- `/usr/share/man/man1/msictl.1.gz`, `msictl-gui.1.gz`
- `/usr/share/man/man8/msictl-daemon.8.gz`
- `/usr/lib/systemd/system/msictl-daemon.service` (`ExecStart=/usr/bin/msictl-daemon`)
- `/usr/share/dbus-1/system.d/org.msictl.Control.conf`
- `/usr/lib/udev/rules.d/99-msictl.rules`
- `/usr/lib/modprobe.d/ec_sys.conf` (`options ec_sys write_support=1`)
- `/usr/lib/modules-load.d/ec_sys.conf` (`ec_sys`)
- `/etc/msictl/config.json` (conffile, preserved on upgrade)
- `/etc/msictl/profiles/`

After installing, enable the daemon:

```sh
sudo systemctl enable --now msictl-daemon.service
msictl status
```

## External msi-ec driver prerequisite

The packages do **not** bundle the community `msi-ec` DKMS driver.  The
in-kernel `msi-ec` driver does not support the GS65 MS-16Q2 EC firmware
`16Q2EMS1.107`, so fan control requires installing the community driver from
<https://github.com/MControlSuite/msi-ec> separately for the running kernel
(Arch AUR: `msi-ec-dkms-git`).  Verify it with:

```sh
modinfo -n msi_ec
sudo modprobe msi_ec
cat /sys/devices/platform/msi-ec/fw_version
```

Keyboard RGB control uses hidraw/hidapi and works without the driver.

## Rebuilding

- Arch: run `makepkg` in `packaging/arch/` (the release source tarball
  `msictl-0.1.0.tar.gz` must be in the same directory or downloadable from
  the Release URL).
- Ubuntu 24.04 / Debian 13: in a container with the build dependencies from
  `debian/control`, run `dpkg-buildpackage -b -us -uc` from the repository
  root.  The two distributions use different `t64` Qt6 package names, so
  build separately on each.
- Fedora 43: see `packaging/rpm/README.md`.
- openSUSE Tumbleweed: use `packaging/suse/msictl.spec` with `rpmbuild`
  after installing the `BuildRequires` listed in the spec.
