Name:    screenshot-plus
Version: 1.0.0
Release: 1%{?dist}
Summary: Screenshot+ - powerful yet simple to use screenshot software

License: GPL-3.0-or-later
URL:     https://github.com/paultmhai-cyber/screenshot-plus
Source0: %{url}/archive/v%{version}/%{name}-%{version}.tar.gz
Vendor:  Screenshot+

BuildRequires: git
BuildRequires: cmake
BuildRequires: desktop-file-utils
BuildRequires: jdupes

%if 0%{?suse_version}
BuildRequires: gcc15-c++
BuildRequires: ninja
BuildRequires: update-desktop-files
BuildRequires: appstream-glib
%else
BuildRequires: gcc-c++
BuildRequires: ninja-build
BuildRequires: libappstream-glib
%endif

BuildRequires: cmake(Qt6Core) >= 6.2.4
BuildRequires: cmake(Qt6DBus) >= 6.2.4
BuildRequires: cmake(Qt6Gui) >= 6.2.4
BuildRequires: cmake(Qt6LinguistTools) >= 6.2.4
BuildRequires: cmake(Qt6Network) >= 6.2.4
BuildRequires: cmake(Qt6Svg) >= 6.2.4
BuildRequires: cmake(Qt6Widgets) >= 6.2.4

%if 0%{?fedora} || 0%{?suse_version} >= 1550 || (0%{?rhel} >= 10 && (0%{?centos} || 0%{?epel}))
%global wayland_clipboard ON
BuildRequires:  kf6-kguiaddons-devel >= 6.7.0
%else
%global wayland_clipboard OFF
%endif

Requires: hicolor-icon-theme

%if 0%{?suse_version}
Requires: qt6-svg
%else
%if 0%{?fedora} || 0%{?rhel}
Requires: qt6-qtsvg%{?_isa}
%else
Requires: qt6-svg%{?_isa}
%endif
%endif

%if 0%{?suse_version}
Recommends: qt6-imageformats
%else
Recommends: qt6-qtimageformats%{?_isa}
%endif

Recommends: xdg-desktop-portal%{?_isa}
Recommends: (xdg-desktop-portal-gnome%{?_isa} if gnome-shell%{?_isa})
Recommends: (xdg-desktop-portal-kde%{?_isa} if plasma-workspace-wayland%{?_isa})
Recommends: (xdg-desktop-portal-wlr%{?_isa} if wlroots%{?_isa})

%description
Screenshot+ is a powerful and simple to use screenshot software
(based on Flameshot, GPL-3.0-or-later). with built-in
editor with advanced features.

Features:

 * Customizable appearance.
 * Easy to use.
 * In-app screenshot edition.
 * DBus interface.

%prep
%autosetup -p1

%build
%if 0%{?suse_version}
export CXX=/usr/bin/g++-15

cmake -G Ninja -S . -B build \
    -DCMAKE_INSTALL_PREFIX=%{_prefix} \
    -DCMAKE_BUILD_TYPE=Release \
    -DUSE_WAYLAND_CLIPBOARD=%{wayland_clipboard} \
    -DBUILD_SHARED_LIBS=OFF

cmake --build build -j $(nproc)
%else
%cmake -G Ninja \
    -DCMAKE_INSTALL_PREFIX=%{_prefix} \
    -DCMAKE_BUILD_TYPE=Release \
    -DUSE_WAYLAND_CLIPBOARD=%{wayland_clipboard} \
    -DBUILD_SHARED_LIBS=OFF

%cmake_build
%endif

%install
%if 0%{?suse_version}
DESTDIR=%{buildroot} cmake --install build
%suse_update_desktop_file -r org.screenshotplus.ScreenshotPlus Utility X-SuSE-DesktopUtility
%else
%cmake_install
%endif

rm -rf %{buildroot}%{_includedir}/QtColorWidgets
rm -rf %{buildroot}%{_libdir}/cmake/QtColorWidgets
rm -f %{buildroot}%{_libdir}/libQtColorWidgets.*
rm -f %{buildroot}%{_libdir}/pkgconfig/QtColorWidgets.pc
rm -rf %{buildroot}%{_includedir}/kdsingleapplication-qt6
rm -rf %{buildroot}%{_libdir}/cmake/KDSingleApplication-qt6
rm -f %{buildroot}%{_libdir}/libkdsingleapplication-qt6.*

jdupes %{buildroot}%{_datadir}/icons

%check
%if ! (0%{?rhel} <= 9)
appstream-util validate-relax --nonet %{buildroot}%{_datadir}/metainfo/*.metainfo.xml || true
%endif
desktop-file-validate %{buildroot}%{_datadir}/applications/*.desktop

%files
%{_datadir}/%{name}/translations/*.qm
%doc README.md
%license LICENSE
%dir %{_datadir}/%{name}
%dir %{_datadir}/%{name}/translations
%dir %{_datadir}/bash-completion/completions
%dir %{_datadir}/zsh/site-functions
%{_bindir}/%{name}
%{_datadir}/applications/org.screenshotplus.ScreenshotPlus.desktop
%{_datadir}/metainfo/org.screenshotplus.ScreenshotPlus.metainfo.xml
%{_datadir}/bash-completion/completions/%{name}
%{_datadir}/zsh/site-functions/_%{name}
%{_datadir}/fish/vendor_completions.d/%{name}.fish
%{_datadir}/dbus-1/interfaces/org.screenshotplus.ScreenshotPlus.xml
%{_datadir}/dbus-1/services/org.screenshotplus.ScreenshotPlus.service
%{_datadir}/icons/hicolor/*/apps/*.png
%{_datadir}/icons/hicolor/scalable/apps/*.svg
%{_mandir}/man1/%{name}.1*

%changelog
* Thu Dec 31 2026 Screenshot+ <https://github.com/paultmhai-cyber/screenshot-plus> - 1.0.0-1
- Screenshot+ 1.0.0 (based on Flameshot, GPL-3.0-or-later)
