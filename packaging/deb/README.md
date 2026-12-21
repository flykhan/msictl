# Debian / Ubuntu packaging for msictl

The Debian source package metadata and maintainer scripts live in the
top-level `debian/` directory of this repository.

Build a binary package on Ubuntu 24.04 or Debian 13:

```sh
sudo apt-get update
sudo apt-get install -y build-essential cmake pkgconf qt6-base-dev \
  libhidapi-dev debhelper dpkg-dev devscripts
dpkg-buildpackage -b -us -uc
```

The resulting package is written to the parent directory as
`msictl_0.1.0-1_amd64.deb`.

## External msi-ec driver

The community `msi-ec` DKMS driver (<https://github.com/MControlSuite/msi-ec>)
is an external prerequisite for fan control and is intentionally not bundled
in the `.deb`.  Install it separately (for example `msi-ec-dkms`) before
using the fan features.  Keyboard RGB control uses hidraw and works without
that driver.
