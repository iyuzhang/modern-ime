#!/usr/bin/env bash
set -euo pipefail

if [[ $# -eq 1 && $1 == --installed ]]; then
  source_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
  set -- "$source_dir" installed installed /usr/bin/python3 sway /usr/bin/wtype /usr/bin/grim /usr/bin/fcitx5 /usr/bin/fcitx5-remote
elif [[ $# -ne 9 ]]; then
  printf 'usage: %s --installed | SOURCE_DIR ENGINE SERVICE PYTHON SWAY WTYPE GRIM FCITX REMOTE\n' "$0" >&2
  exit 64
fi
if (( EUID == 0 )); then
  printf 'Run the headless Sway test as an unprivileged user.\n' >&2
  exit 1
fi

source_dir=$1
# Keep the Wayland socket path below the UNIX socket length limit on deeply nested builds.
test_root=$(mktemp -d /tmp/modern-ime-wayland.XXXXXXXX)
trap 'rm -rf "$test_root"' EXIT
unset DISPLAY XAUTHORITY WAYLAND_DISPLAY WAYLAND_SOCKET SWAYSOCK SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS
export HOME="$test_root" XDG_CONFIG_HOME="$test_root/config" XDG_DATA_HOME="$test_root/data"
export XDG_CACHE_HOME="$HOME/cache" XDG_STATE_HOME="$HOME/state" XDG_RUNTIME_DIR="$HOME/run"
export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=sway XDG_SESSION_DESKTOP=sway
export XDG_DATA_DIRS="$XDG_DATA_HOME:/usr/share" XDG_CONFIG_DIRS=/etc/xdg
export WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=1 WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1
export GTK_IM_MODULE=wayland GDK_BACKEND=wayland NO_AT_BRIDGE=1 GTK_A11Y=none GSETTINGS_BACKEND=memory
export DBUS_SYSTEM_BUS_ADDRESS="unix:path=$HOME/no-system-bus" PULSE_SERVER="unix:$HOME/no-pulse" PIPEWIRE_REMOTE=none
export PATH="$HOME/bin:$PATH"
install -d -m 0700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/fcitx5" "$XDG_CONFIG_HOME/modern-ime" "$HOME/bin"
printf '%s\n' '{"protocol_version":1,"microphone":"unavailable-test-device"}' > "$XDG_CONFIG_HOME/modern-ime/config.json"
install -m 0644 "$source_dir/tests/fixtures/fcitx-profile-modernime" "$XDG_CONFIG_HOME/fcitx5/profile"
bus_config="$source_dir/tests/fixtures/dbus-session-isolated.conf"
if [[ $2 == installed ]]; then
  # Use the packaged Fcitx descriptors and allow only the installed service on the private bus.
  install -Dm 0644 -t "$HOME/services" /usr/share/dbus-1/services/org.modernime.Service1.service
  sed '/<type>session<\/type>/a\  <servicedir>services</servicedir>' "$bus_config" > "$HOME/bus.conf"
  bus_config="$HOME/bus.conf"
else
  install -d -m 0700 "$XDG_DATA_HOME/fcitx5/addon" "$XDG_DATA_HOME/fcitx5/inputmethod"
  sed "s|^Library=.*|Library=${2%.so}|" "$source_dir/data/fcitx5/modernime.conf" \
    > "$XDG_DATA_HOME/fcitx5/addon/modernime.conf"
  install -m 0644 "$source_dir/data/fcitx5/modernime-inputmethod.conf" "$XDG_DATA_HOME/fcitx5/inputmethod/modernime.conf"
fi
cat > "$HOME/bin/modern-ime-candidate-ui" <<'POPUP'
#!/bin/sh
: > "$HOME/external-popup"
POPUP
chmod 0700 "$HOME/bin/modern-ime-candidate-ui"
cat > "$HOME/sway.conf" <<'SWAY'
xwayland disable
output * mode 1280x720
focus_follows_mouse no
default_border none
SWAY

dbus-run-session --config-file="$bus_config" -- \
  "$4" -I "$source_dir/tests/integration/fcitx_wayland_smoke.py" "$3" "${@:5}"
