# msi-ec-dkms Fedora RPM packaging

Community MSI EC kernel driver (upstream
<https://github.com/MControlSuite/msi-ec>, version 0.19) packaged as a
`noarch` DKMS source RPM.

Build inside Fedora 43:

```sh
mkdir -p /tmp/msi-ec-rpm/rpmbuild/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
cp /home/lsl/Projects/msictl/dist/msi-ec/msi-ec-0.19.tar.gz \
  /tmp/msi-ec-rpm/rpmbuild/SOURCES/
cp /home/lsl/Projects/msictl/packaging/msi-ec/rpm/msi-ec-dkms.spec \
  /tmp/msi-ec-rpm/rpmbuild/SPECS/
podman run --rm -v /tmp/msi-ec-rpm/rpmbuild:/rpmbuild:Z docker.io/library/fedora:43 \
  bash -c 'dnf install -y rpm-build && \
    rpmbuild --define "_topdir /rpmbuild" -bb /rpmbuild/SPECS/msi-ec-dkms.spec'
```

Install on Fedora:

```sh
sudo dnf install ./msi-ec-dkms-0.19-1.fc43.noarch.rpm
```

The package installs the driver sources to `/usr/src/msi-ec-0.19` and
registers them with DKMS. Building the module requires `kernel-devel` matching
the running kernel (`sudo dnf install kernel-devel-$(uname -r)`); without it,
the post-install scriptlet still succeeds but `dkms install` is skipped or
fails harmlessly until headers are available.
