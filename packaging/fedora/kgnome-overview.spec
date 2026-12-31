Name:           kgnome-overview
Version:        0.2.0
Release:        1%{?dist}
Summary:        GNOME Shell-style overview, app grid and system menu for KDE Plasma 6

License:        GPL-2.0-or-later
URL:            https://github.com/Adroited-LLC/kgnome-overview
Source0:        %{url}/archive/refs/tags/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  extra-cmake-modules >= 6.0
BuildRequires:  gcc-c++
BuildRequires:  kf6-rpm-macros
BuildRequires:  cmake(Qt6Core) >= 6.6
BuildRequires:  cmake(Qt6DBus) >= 6.6
BuildRequires:  cmake(Qt6Gui) >= 6.6
BuildRequires:  cmake(Qt6Qml) >= 6.6
BuildRequires:  cmake(Qt6Quick) >= 6.6
BuildRequires:  cmake(KF6Config) >= 6.0
BuildRequires:  cmake(KF6CoreAddons) >= 6.0
BuildRequires:  cmake(KF6Service) >= 6.0

Requires:       kwin-wayland
Requires:       plasma-workspace
Requires:       qt6-qttools

Recommends:     plasma-discover
Recommends:     PackageKit
Recommends:     plasma-pa
Recommends:     plasma-nm
Recommends:     bluedevil
Recommends:     powerdevil
Recommends:     spectacle

%description
GNOME Shell's overview, paged app grid with folders, dash, iOS-style
press-and-hold app uninstall, optional macOS-style fullscreen spaces, and
Quick Settings System Menu for KDE Plasma 6 (KWin, Wayland).

After installing, log out and back in once so KWin loads the new QML module,
then run kgnome-overview-make-default to bind Meta/panel defaults (undo with
kgnome-overview-restore-defaults).

%prep
%autosetup -n %{name}-%{version}

%build
%{cmake_kf6} -DBUILD_TESTING=OFF
%cmake_build

%install
%cmake_install

%files
%license LICENSES/GPL-2.0-or-later.txt
%doc README.md CHANGELOG.md
%{_bindir}/kgnome-overview-make-default
%{_bindir}/kgnome-overview-restore-defaults
%{_libexecdir}/kgnome-overview-uninstall
%{_kf6_qmldir}/org/kgnome/overview/
%{_datadir}/kwin/effects/kgnomeoverview/
%{_datadir}/plasma/plasmoids/org.kgnome.overview.showapps/
%{_datadir}/plasma/plasmoids/org.kgnome.systemsheet/
%{_datadir}/kgnome-overview/

%changelog
* Thu Dec 31 2026 Matt Hoffer <matt@adroited.com> - 0.2.0-1
- Release 0.2.0: app uninstall, fullscreen spaces, overview fixes, and packaging
