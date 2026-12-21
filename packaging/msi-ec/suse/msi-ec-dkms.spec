#
# spec file for package msi-ec-dkms
#
# Copyright (c) 2026 flykhan
#
# All modifications and additions to the file contributed by third parties
# remain the property of their copyright owners, unless otherwise agreed
# upon.

Name:           msi-ec-dkms
Version:        0.19
Release:        0
Summary:        DKMS driver for MSI Embedded Controller (msi-ec)
License:        GPL-2.0-or-later
Group:          System/Kernel
URL:            https://github.com/MControlSuite/msi-ec
Source0:        msi-ec-0.19.tar.gz
BuildArch:      noarch

Requires:       dkms
Requires:       make
Requires:       gcc
Requires:       kmod
Suggests:       kernel-devel

%description
Community msi-ec DKMS driver (upstream version 0.19) for MSI laptop
Embedded Controllers. The driver registers the /sys/devices/platform/msi-ec
platform device and exposes fan, temperature and other EC attributes.

This version supports the MSI GS65 Stealth Thin 8RF (MS-16Q2, firmware
16Q2EMS1.107), which is not supported by the in-kernel msi-ec driver.

The module is compiled on the target machine by DKMS and therefore requires
the matching kernel-devel package for the running kernel.

Upstream project: https://github.com/MControlSuite/msi-ec
The upstream source is licensed under GPL-2.0-or-later (SPDX identifier in
msi-ec.c).

%prep
%autosetup -n msi-ec-0.19

%build
# DKMS source package: the kernel module is built on the target system.

%install
install -d %{buildroot}%{_prefix}/src/msi-ec-0.19
install -m 644 msi-ec.c ec_memory_configuration.h Makefile Makefile.vars \
    LICENSE README.md dkms.conf \
    %{buildroot}%{_prefix}/src/msi-ec-0.19/

install -d %{buildroot}%{_sysconfdir}/modules-load.d
printf 'msi-ec\n' > %{buildroot}%{_sysconfdir}/modules-load.d/msi-ec.conf
chmod 644 %{buildroot}%{_sysconfdir}/modules-load.d/msi-ec.conf

%post
dkms add -m msi-ec -v 0.19 2>/dev/null || :
if [ -d "/lib/modules/$(uname -r)/build" ]; then
    dkms install -m msi-ec -v 0.19 -k "$(uname -r)" 2>/dev/null || :
fi
depmod -a 2>/dev/null || :
modprobe msi-ec 2>/dev/null || :
exit 0

%preun
if [ "$1" -eq 0 ]; then
    dkms remove -m msi-ec -v 0.19 --all 2>/dev/null || :
    depmod -a 2>/dev/null || :
fi
exit 0

%postun
if [ "$1" -eq 0 ]; then
    dkms remove -m msi-ec -v 0.19 --all 2>/dev/null || :
    depmod -a 2>/dev/null || :
fi
exit 0

%files
%license LICENSE
%doc README.md
%dir %{_prefix}/src/msi-ec-0.19
%{_prefix}/src/msi-ec-0.19/*
%config(noreplace) %{_sysconfdir}/modules-load.d/msi-ec.conf

%changelog
* Tue Dec 22 2026 flykhan <flykhan@users.noreply.github.com> - 0.19-0
- Initial openSUSE DKMS package for msi-ec 0.19
