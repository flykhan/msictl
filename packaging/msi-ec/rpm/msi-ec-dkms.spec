Name:           msi-ec-dkms
Version:        0.19
Release:        1%{?dist}
Summary:        MSI Embedded Controller (EC) kernel driver via DKMS
License:        GPLv2
URL:            https://github.com/MControlSuite/msi-ec
Source0:        msi-ec-0.19.tar.gz
BuildArch:      noarch

Requires:       dkms
Requires:       make
Requires:       gcc
Requires:       kmod
Suggests:       kernel-devel

%description
Community out-of-tree MSI Embedded Controller (EC) kernel driver, packaged as
a DKMS module from https://github.com/MControlSuite/msi-ec.

The upstream driver is licensed under GPLv2 and provides the msi-ec kernel
module used by msictl for fan and thermal control on MSI GS65 Stealth Thin
8RF (MS-16Q2, EC firmware 16Q2EMS1.107) as well as other supported MSI
laptops.

Building the module with DKMS requires kernel-devel (or matching kernel
headers) for the running kernel. Install the matching kernel-devel package
and reboot or reload the module after installation. The source is installed
under /usr/src/msi-ec-0.19 and registered with DKMS by the package scriptlets.

%prep
%autosetup -n msi-ec-0.19

%build
# DKMS builds the module on the target system against installed kernel headers.

%install
install -d %{buildroot}/usr/src/msi-ec-0.19
install -pm0644 msi-ec.c ec_memory_configuration.h Makefile Makefile.vars \
    dkms.conf LICENSE README.md %{buildroot}/usr/src/msi-ec-0.19/

install -d %{buildroot}%{_sysconfdir}/modules-load.d
printf 'msi-ec\n' > %{buildroot}%{_sysconfdir}/modules-load.d/msi-ec.conf
chmod 0644 %{buildroot}%{_sysconfdir}/modules-load.d/msi-ec.conf

%post
dkms add -m msi-ec -v 0.19 2>/dev/null || :
if [ -d "/lib/modules/$(uname -r)/build" ]; then
    dkms install -m msi-ec -v 0.19 -k "$(uname -r)" 2>/dev/null || :
fi
depmod -a 2>/dev/null || :
modprobe msi-ec 2>/dev/null || :

%preun
if [ "$1" -eq 0 ]; then
    dkms remove -m msi-ec -v 0.19 --all 2>/dev/null || :
    depmod -a 2>/dev/null || :
fi

%postun
if [ "$1" -eq 0 ]; then
    dkms remove -m msi-ec -v 0.19 --all 2>/dev/null || :
    depmod -a 2>/dev/null || :
fi

%files
%dir /usr/src/msi-ec-0.19
/usr/src/msi-ec-0.19/*
%config(noreplace) %{_sysconfdir}/modules-load.d/msi-ec.conf
%license LICENSE
%doc README.md

%changelog
* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.19-1
- Initial RPM package for community msi-ec 0.19 DKMS driver
