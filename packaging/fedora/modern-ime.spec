%bcond downloads 0

Name:           modern-ime
Version:        0.5.0~rc1
Release:        %autorelease
Summary:        Chinese and English input method for Fcitx 5

%global upstream_version %{gsub %{version} ~ -}
%global appid io.github.iyuzhang.modernime
License:        MIT AND Apache-2.0
URL:            https://github.com/iyuzhang/modern-ime
Source0:        %{url}/releases/download/v%{upstream_version}/%{name}-%{upstream_version}.tar.xz

BuildRequires:  gcc-c++
BuildRequires:  cmake >= 3.28
BuildRequires:  ninja-build
BuildRequires:  boost-devel
BuildRequires:  cmake(Fcitx5Config)
BuildRequires:  cmake(Fcitx5Core)
BuildRequires:  cmake(Fcitx5Utils)
BuildRequires:  cmake(LibIMECore)
BuildRequires:  cmake(LibIMEPinyin)
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Qml)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6QuickControls2)
BuildRequires:  qt6-linguist
BuildRequires:  pkgconfig(libpipewire-0.3)
BuildRequires:  pkgconfig(opencc)
BuildRequires:  pkgconfig(sqlite3)
BuildRequires:  systemd-rpm-macros

BuildRequires:  appstream
BuildRequires:  cmake(Catch2) >= 3
BuildRequires:  dbus-daemon
BuildRequires:  desktop-file-utils
BuildRequires:  diffutils
BuildRequires:  fcitx5
BuildRequires:  fcitx5-qt6
BuildRequires:  gawk
BuildRequires:  glib2
BuildRequires:  google-noto-sans-sc-fonts
BuildRequires:  libappstream-glib
BuildRequires:  libime-data
BuildRequires:  qt6-qtsvg
BuildRequires:  util-linux-core
BuildRequires:  xdotool
BuildRequires:  xkbcomp
BuildRequires:  xorg-x11-server-Xvfb
BuildRequires:  xorg-x11-xauth

Requires:       (dbus-daemon or dbus-broker)
Requires:       fcitx5%{?_isa}
Requires:       fcitx5-qt6%{?_isa}
Requires:       hicolor-icon-theme
Requires:       qt6-qtsvg%{?_isa}
Requires:       /usr/bin/pactl
%if %{with downloads}
Requires:       bzip2
Requires:       ca-certificates
Requires:       /usr/bin/curl
Requires:       /usr/bin/flock
Requires:       diffutils
Requires:       tar
%endif
Recommends:     fcitx5-configtool
Recommends:     fcitx5-gtk3%{?_isa}
Recommends:     fcitx5-gtk4%{?_isa}
Recommends:     google-noto-sans-sc-fonts
Recommends:     google-noto-color-emoji-fonts
Suggests:       pipewire-pulseaudio
Suggests:       wireplumber

# Keep the private Fcitx plugin out of the system library namespace.
%global __provides_exclude_from ^%{_libdir}/fcitx5/libmodernime[.]so$

%description
Modern IME adds Pinyin and Shuangpin input, English completions and
personal dictionaries to Fcitx 5. Its settings application offers a typing
area and candidate window themes. Keyboard input works offline. Optional
dictation requires a separate speech runtime and model.

%prep
%autosetup

%conf
%cmake \
    -DBUILD_TESTING=ON \
    -DMODERN_IME_REQUIRE_X11_TESTS=ON \
    -DMODERN_IME_REQUIRE_TRANSLATIONS=ON \
    -DMODERN_IME_ENABLE_DOWNLOADS=%{?with_downloads:ON}%{!?with_downloads:OFF} \
    -DMODERN_IME_INSTALL_DOCS=OFF \
    -DMODERN_IME_SYSTEMD_USER_UNIT_DIR=%{_userunitdir}

%build
%cmake_build

%install
%cmake_install
# Omit the optional catalog icon rejected by libappstream-glib's stock list.
# Keep the input method type, settings launcher and installed theme icon.
sed -i '/<icon type="stock">modern-ime<\/icon>/d' \
    %{buildroot}%{_metainfodir}/%{appid}.metainfo.xml

%check
%{buildroot}%{_bindir}/%{name}-service --version | grep -Fx '%{name}-service %{upstream_version}'
desktop-file-validate %{buildroot}%{_datadir}/applications/%{name}-settings.desktop
appstream-util validate-relax --nonet %{buildroot}%{_metainfodir}/%{appid}.metainfo.xml
appstreamcli validate-tree --no-net %{buildroot}
export QT_QUICK_BACKEND=software
# Serialize Xvfb tests to avoid competing for the same display number.
%ctest --no-tests=error -j1

%post
%systemd_user_post modern-ime-service.service modern-ime-ui.service

%preun
%systemd_user_preun modern-ime-service.service modern-ime-ui.service

%files
%license LICENSE LICENSES/Apache-2.0.txt THIRD_PARTY.md
%doc README.md README.en.md CHANGELOG.md CONTRIBUTING.md PRIVACY.md SECURITY.md docs/usage.md docs/voice.md
%{_bindir}/%{name}-candidate-ui
%{_bindir}/%{name}-service
%{_bindir}/%{name}-settings
%{_bindir}/%{name}-voice-worker
%{_libdir}/fcitx5/libmodernime.so
%{_datadir}/fcitx5/addon/modernime.conf
%{_datadir}/fcitx5/inputmethod/modernime.conf
%{_datadir}/applications/%{name}-settings.desktop
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg
%{_datadir}/dbus-1/services/org.modernime.Service1.service
%{_datadir}/dbus-1/services/org.modernime.UI1.service
%{_datadir}/%{name}/
%{_metainfodir}/%{appid}.metainfo.xml
%{_mandir}/man1/%{name}-*.1*
%{_userunitdir}/%{name}-service.service
%{_userunitdir}/%{name}-ui.service

%changelog
%autochangelog
