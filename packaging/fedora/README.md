# Fedora 45 RPM candidate

This recipe produces unsigned local packages. Fedora review and publication are separate steps. If accepted, the [Fedora dist-git spec](https://docs.fedoraproject.org/en-US/packaging-guidelines/#_spec_maintenance_and_canonicity) is authoritative.

By default, the RPM omits the speech and dictionary downloaders. Keyboard
input and local dictionaries work without them. To include both installers
in a private build, pass `--with downloads` to `rpmbuild`. This adds runtime
dependencies for downloading and verifying resources. Neither build bundles
speech libraries, model weights or dictionaries.

## Build from a commit

Use Bash at the repository root on Fedora 45. Build as a regular user in a disposable environment.

```bash
set -euo pipefail
sudo dnf install git tar xz rpm-build redhat-rpm-config dnf5-plugins rpmdevtools rpmlint
ref=$(git rev-parse --verify 'HEAD^{commit}')
top=$(mktemp -d)
mkdir -p "$top"/{checkout,SOURCES}
git archive "$ref" | tar -xf - -C "$top/checkout"
cd "$top/checkout"
spec="$PWD/packaging/fedora/modern-ime.spec"
sudo dnf builddep "$spec"
tools/build-source.sh "$top/SOURCES"
rpmbuild -ba --define "_topdir $top" --define 'packager Local build' "$spec"
rpmlint "$spec" "$top"/SRPMS/*.rpm "$top"/RPMS/*/*.rpm
printf 'Local packages in %s\n' "$top"
```

For review, use the published tag's commit and replace the `tools/build-source.sh` command with `spectool -g -S -C "$top/SOURCES" "$spec"`. Verify the release attachment against its published checksum. The archive name uses `-rc1` while the source directory and RPM version use `~rc1`.

## Test the installed package

Copy the main RPM into a matching checkout on a fresh Fedora 45 desktop. Run these commands from that checkout. The tests use temporary homes, private displays and isolated session buses.

```bash
sudo dnf --setopt=install_weak_deps=False install ./modern-ime-[0-9]*.rpm
rpm -V modern-ime
sudo dnf install dbus-daemon gawk glib2 gobject-introspection google-noto-sans-sc-fonts xdotool xorg-x11-server-Xvfb \
    xorg-x11-xauth xkbcomp fcitx5-gtk3 fcitx5-gtk4 gtk3 gtk4 python3-gobject sway wtype grim
bash tests/integration/run_settings_launch_smoke.sh --installed
bash tests/integration/run_installed_input_smoke.sh /usr
bash tests/integration/run_fcitx_wayland_smoke.sh --installed
```

To test upgrades, install an older build first and record checksums of a test user's Fcitx profile and dictionaries. Run `sudo dnf upgrade ./modern-ime-[0-9]*.rpm` with only the newer main RPM in the directory. Repeat the tests and verify the checksums after upgrade and removal.

The [Fedora AppData check](https://docs.fedoraproject.org/en-US/packaging-guidelines/AppData/) rejects the custom stock icon. The RPM omits that optional catalog icon. The input method type, launcher and installed SVG remain intact. Optional speech libraries, models and extra dictionaries need independent review before submission.
