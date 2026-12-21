# msi-ec DKMS driver packages

The packages in this directory bundle the community `msi-ec` out-of-tree
kernel driver as a DKMS source package.  The driver is required for fan and
temperature control on the MSI GS65 Stealth Thin 8RF (MS-16Q2, EC firmware
`16Q2EMS1.107`); the in-kernel `msi-ec` driver does not support that EC
firmware.

- Upstream: <https://github.com/MControlSuite/msi-ec>
- Upstream commit: `92102fc149707bc918cd9935eb80aca65c8310d6`
- Upstream version: `0.19`
- License: GPL-2.0-or-later (full text in the upstream `LICENSE` file)
- Source tarball: `msi-ec-0.19.tar.gz` (attached to the `v0.1.0` GitHub
  Release, and also installed to `/usr/src/msi-ec-0.19/` by the packages)

## Why not a prebuilt kernel module?

Kernel modules are tied to the exact kernel version, compiler, configuration,
and symbol versions (`vermagic`).  A `.ko` built on one kernel will not load on
another, so a universal prebuilt module is not possible.  DKMS is the standard
solution: the package ships the source and registers it with DKMS; the
package's post-install script builds and installs the module for the running
kernel (and DKMS rebuilds it on kernel upgrades when `AUTOINSTALL=yes` and
the DKMS service is enabled).  Matching kernel headers (`linux-headers`,
`kernel-devel`) are still required at build time.

## Packages

| Distribution | Packaging metadata | Output |
|---|---|---|
| Arch Linux | `arch/PKGBUILD`, `arch/msi-ec-dkms.install` | `msi-ec-dkms-0.19-1-any.pkg.tar.zst` |
| Debian / Ubuntu | `deb/debian/` | `msi-ec-dkms_0.19-1_all.deb` |
| Fedora | `rpm/msi-ec-dkms.spec` | `msi-ec-dkms-0.19-1.fc43.noarch.rpm` |
| openSUSE Tumbleweed | `suse/msi-ec-dkms.spec` | `msi-ec-dkms-0.19-0.noarch.rpm` |

All packages install the full source tree and `dkms.conf` under
`/usr/src/msi-ec-0.19/`, install `/etc/modules-load.d/msi-ec.conf`, and run
idempotent `dkms add` / `dkms install` scriptlets.  When matching headers are
not present, installation still succeeds and prints instructions.

## Verify after installation

```sh
sudo modprobe msi-ec
cat /sys/devices/platform/msi-ec/fw_version
```

The module is installed into the kernel's `updates/dkms` directory and is
loaded automatically at boot via `/etc/modules-load.d/msi-ec.conf`.
