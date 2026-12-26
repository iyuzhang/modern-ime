#!/usr/bin/env bash
set -euo pipefail

tools=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../tools" && pwd)
root=$(mktemp -d)
trap 'rm -rf -- "$root"' EXIT
export HOME="$root/用户 Home" XDG_RUNTIME_DIR="$root/run"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/app data" XDG_STATE_HOME="$HOME/state"
export PATH="$root/bin:/usr/bin:/bin" TMPDIR="$root/tmp"
install -d -m 700 "$root/bin" "$HOME" "$XDG_RUNTIME_DIR" "$TMPDIR"

if (( EUID == 0 )); then
  if bash "$tools/install-user.sh" "$root/build" || bash "$tools/uninstall-user.sh"; then exit 1; fi
  printf 'The per-user scripts refused to run as root.\n'
  exit 0
fi

# Replaces the build phase with a staged manifest so these checks can run inside CTest.
# shellcheck source=tools/user-install-common.sh
source "$tools/user-install-common.sh"
modern_ime_user_paths
modern_ime_user_files > "$root/manifest"
cat > "$root/bin/cmake" <<'MOCK'
#!/usr/bin/env bash
set -eu
if [[ $1 == --install ]]; then
  while IFS= read -r file; do
    mkdir -p -- "$(dirname "$DESTDIR$file")"
    printf 'new program\n' > "$DESTDIR$file"
  done < "$HOME/../manifest"
fi
MOCK
cat > "$root/bin/mv" <<'MOCK'
#!/usr/bin/env bash
if [[ ${!#} == "${FAIL_AT:-}" ]]; then exit 1; fi
exec /usr/bin/mv "$@"
MOCK
cat > "$root/bin/dpkg-query" <<'MOCK'
#!/usr/bin/env bash
if [[ -n ${PACKAGE_STATE:-} ]]; then printf '%s' "$PACKAGE_STATE"; else exit 1; fi
MOCK
cat > "$root/bin/rpm" <<'MOCK'
#!/usr/bin/env bash
[[ $* == '-q --quiet modern-ime' && ${RPM_INSTALLED:-} == 1 ]]
MOCK
cat > "$root/bin/pacman" <<'MOCK'
#!/usr/bin/env bash
[[ $* == '-Q modern-ime' && ${PACMAN_INSTALLED:-} == 1 ]]
MOCK
cat > "$root/bin/dbus-send" <<'MOCK'
#!/usr/bin/env bash
set -eu
printf '%s\n' "$*" >> "$HOME/../reloads"
exit "${RELOAD_STATUS:-0}"
MOCK
export DBUS_SESSION_BUS_ADDRESS=unix:path="$root/session"
chmod +x "$root/bin/"*
ln -s /usr/bin/true "$root/bin/ctest"

program="$prefix/bin/modern-ime-service"
addon="$prefix/lib/fcitx5/libmodernime.so"
profile="$config_home/fcitx5/profile"
user_file="$data_home/modern-ime/dicts/custom.txt"
units="$HOME/.config/systemd/user"
environment="$HOME/.config/environment.d/90-modern-ime.conf"
mkdir -p "$prefix/bin" "$config_home/fcitx5" "$data_home/modern-ime/dicts" "$units" \
         "$HOME/.config/environment.d" "$state_home/modern-ime"
printf 'old program\n' > "$program"
printf 'my settings\n' > "$profile"
printf 'my dictionary\n' > "$user_file"
printf 'XDG_DATA_DIRS=/custom\n' > "$environment"
printf 'X-Custom=yes\n' > "$units/modern-ime-service.service"
sha256sum "$profile" "$user_file" "$environment" "$units/modern-ime-service.service" > "$root/user-files"

expect_failure() {
  if "$@" > "$root/test.log" 2>&1; then
    cat "$root/test.log" >&2
    printf 'Unexpected success: %s\n' "$*" >&2
    exit 1
  fi
  [[ $(cat "$program") == 'old program' && ! -e $addon && -z $(ls -A "$TMPDIR") ]]
  sha256sum --status --check "$root/user-files"
}

install=(bash "$tools/install-user.sh" "$root/build")
expect_failure env PACKAGE_STATE=installed "${install[@]}"
expect_failure env RPM_INSTALLED=1 "${install[@]}"
expect_failure env PACMAN_INSTALLED=1 "${install[@]}"
exec 7<"$state_home/modern-ime"
flock -n 7
expect_failure "${install[@]}"
expect_failure bash "$tools/uninstall-user.sh"
flock -u 7
ln -s "$profile" "$prefix/bin/modern-ime-settings"
expect_failure "${install[@]}"
unlink "$prefix/bin/modern-ime-settings"
expect_failure env FAIL_AT="$data_home/applications/modern-ime-settings.desktop" "${install[@]}"
[[ ! -e $prefix/bin/modern-ime-candidate-ui && -e $units/modern-ime-service.service ]]

[[ ! -e $root/reloads ]]
"${install[@]}"
reload="--session --dest=org.freedesktop.DBus --print-reply --reply-timeout=3000 /org/freedesktop/DBus org.freedesktop.DBus.ReloadConfig"
[[ $(cat "$root/reloads") == "$reload" ]]
[[ $(cat "$program") == 'new program' && -f $addon ]]
[[ -f $data_home/modern-ime/install-dictionary.sh && -f $data_home/modern-ime/install-voice-model.sh ]]
sha256sum --status --check "$root/user-files"
RELOAD_STATUS=1 bash "$tools/uninstall-user.sh"
env -u DBUS_SESSION_BUS_ADDRESS bash "$tools/uninstall-user.sh"
[[ $(cat "$root/reloads") == "$reload"$'\n'"$reload" ]]
while IFS= read -r file; do [[ ! -e $file ]]; done < "$root/manifest"
sha256sum --status --check "$root/user-files"
printf 'Verified package conflicts, concurrent deployment, rollback and preservation of user files.\n'
