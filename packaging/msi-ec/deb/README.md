# Debian / Ubuntu packaging for msi-ec-dkms 0.19

This directory contains the Debian packaging metadata for the community
msi-ec 0.19 DKMS kernel driver.  The resulting architecture-independent
package (`msi-ec-dkms_0.19-1_all.deb`) is shared by Ubuntu 24.04 and
Debian 13.

## Build

Extract the upstream tarball and copy this `debian/` directory into the
top-level `msi-ec-0.19/` source tree, then run:

```sh
sudo apt-get update
sudo apt-get install -y debhelper dpkg-dev build-essential
dpkg-buildpackage -b -us -uc
```

The package is written to the parent directory as
`msi-ec-dkms_0.19-1_all.deb`.

## Runtime requirements

The package depends on `dkms`, `make`, `gcc | build-essential` and
`libc6-dev`, and recommends `linux-headers-generic | linux-headers-amd64`.
DKMS builds the module for the running kernel after installation, so
matching kernel headers are required.  The module is loaded at boot via
`/etc/modules-load.d/msi-ec.conf`.

Upstream source: <https://github.com/BeardOverflow/msi-ec>
