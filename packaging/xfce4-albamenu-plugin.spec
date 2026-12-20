# Built by .github/workflows/paquetes.yml from a tarball of the checkout
# (git archive --prefix=xfce4-albamenu-plugin/). The workflow passes
#   --define "alba_version 0.2.0"  and, between releases,
#   --define "alba_snapshot 12.g0e978e8"
# By hand, the defaults below build the version in meson.build.
%{!?alba_version: %global alba_version 0.2.0}

Name:           xfce4-albamenu-plugin
Version:        %{alba_version}%{?alba_snapshot:^git%{alba_snapshot}}
Release:        1%{?dist}
Summary:        Application launcher for the Xfce panel
License:        GPL-2.0-or-later
URL:            https://github.com/Tantin1/xfce4-albamenu-plugin
Source0:        %{name}.tar.gz

BuildRequires:  gcc
BuildRequires:  meson
BuildRequires:  gettext
BuildRequires:  pkgconfig(gtk+-3.0) >= 3.24
BuildRequires:  pkgconfig(gio-unix-2.0) >= 2.64
BuildRequires:  pkgconfig(libxfce4panel-2.0) >= 4.20
BuildRequires:  pkgconfig(exo-2)
BuildRequires:  pkgconfig(garcon-1) >= 4.18
BuildRequires:  pkgconfig(libxfce4util-1.0) >= 4.18
BuildRequires:  pkgconfig(libxfconf-0) >= 4.18
BuildRequires:  pkgconfig(gtk-layer-shell-0) >= 0.6

Requires:       xfce4-panel >= 4.20
Recommends:     exo

%description
Menú Alba is an application launcher for the Xfce 4.20 panel, on X11 and
Wayland. It offers favorites, recent applications and files, search,
categories, a configurable layout of components (including a two-column
menu) and theming with GTK CSS.

%prep
%autosetup -n %{name}

%build
%meson
%meson_build

%install
%meson_install
%find_lang %{name}

%check
%meson_test

%files -f %{name}.lang
%license COPYING
%doc README.md THEMING.md
%{_libdir}/xfce4/panel/plugins/libalbamenu.so
%{_datadir}/xfce4/panel/plugins/albamenu.desktop

%changelog
* Sun Dec 20 2026 Menú Alba contributors - 0.2.0-1
- Packaged by the GitHub workflow; see the repository history for changes.
