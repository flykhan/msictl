# msictl Fedora RPM packaging

Build the RPM from the release source tarball inside a Fedora container:

```sh
mkdir -p /tmp/msictl-rpm/rpmbuild/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
cp dist/release/msictl-0.2.0.tar.gz /tmp/msictl-rpm/rpmbuild/SOURCES/
cp packaging/rpm/msictl.spec /tmp/msictl-rpm/rpmbuild/SPECS/
podman run --rm -v /tmp/msictl-rpm/rpmbuild:/rpmbuild:Z docker.io/library/fedora:43 \
  bash -c 'dnf install -y rpm-build cmake gcc-c++ pkgconf-pkg-config \
    qt6-qtbase-devel hidapi-devel systemd-rpm-macros && \
    rpmbuild --define "_topdir /rpmbuild" -bb /rpmbuild/SPECS/msictl.spec'
```

The spec's `%check` section runs the four CTest suites (`test_fan`, `test_kbd`,
`test_presets`, `test_hotkey`) during the RPM build.

Install on Fedora:

```sh
sudo dnf install ./msictl-0.2.0-1.fc43.x86_64.rpm
```

## External msi-ec DKMS driver

This package does **not** ship the msi-ec kernel driver. Fan control requires
the out-of-tree community msi-ec DKMS driver from
<https://github.com/MControlSuite/msi-ec> (the in-tree kernel driver does not
support the GS65 MS-16Q2 EC firmware `16Q2EMS1.107`). Install and load it
separately for the running kernel, then verify:

```sh
modinfo msi_ec
sudo modprobe msi_ec
cat /sys/devices/platform/msi-ec/fw_version
```

Until the driver is installed, `msictl-gui` and the daemon's fan controls are
unavailable (the systemd unit has `ConditionPathExists=/sys/devices/platform/msi-ec/fw_version`),
while keyboard RGB control via hidraw still works.
