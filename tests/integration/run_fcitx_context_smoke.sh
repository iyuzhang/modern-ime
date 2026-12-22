#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 5 ]]; then
  printf 'usage: %s SOURCE_DIR ENGINE_LIBRARY TEST_EXECUTABLE CANDIDATE_UI_EXECUTABLE SERVICE_EXECUTABLE\n' "$0" >&2
  exit 64
fi

source_dir=$1
engine_library=${2%.so}
smoke_root=$(mktemp -d)
trap 'rm -rf "$smoke_root"' EXIT
export HOME="$smoke_root"
export XDG_CONFIG_HOME="$HOME/config" XDG_DATA_HOME="$HOME/data"
export XDG_RUNTIME_DIR="$HOME/runtime" XDG_STATE_HOME="$HOME/state" XDG_CACHE_HOME="$HOME/cache"
export XDG_DATA_DIRS="$HOME/data:/usr/share" XDG_CONFIG_DIRS=/etc/xdg XDG_SESSION_TYPE=x11
export MODERN_IME_TEST_UI_STATUS=1
export PATH="$HOME/bin:$PATH" FCITX_X11_USE_CLIENT_SIDE_UI=1 QT_QPA_PLATFORM=xcb
unset WAYLAND_DISPLAY SESSION_MANAGER

install -d -m 0700 "$XDG_CONFIG_HOME/fcitx5" "$XDG_DATA_HOME/fcitx5/addon" \
  "$XDG_DATA_HOME/fcitx5/inputmethod" "$XDG_RUNTIME_DIR" "$HOME/bin" "$HOME/services"
install -m 0644 "$source_dir/tests/fixtures/fcitx-profile-modernime" "$XDG_CONFIG_HOME/fcitx5/profile"
sed "s|^Library=.*|Library=$engine_library|" "$source_dir/data/fcitx5/modernime.conf" \
  > "$XDG_DATA_HOME/fcitx5/addon/modernime.conf"
install -m 0644 "$source_dir/data/fcitx5/modernime-inputmethod.conf" "$XDG_DATA_HOME/fcitx5/inputmethod/modernime.conf"

# Simulate an unavailable popup and allow only the test service to be activated on demand.
printf '#!/bin/sh\nexit 1\n' > "$HOME/bin/modern-ime-candidate-ui"
chmod 0700 "$HOME/bin/modern-ime-candidate-ui"
ln -s "$5" "$HOME/bin/modern-ime-service"
printf '[D-BUS Service]\nName=org.modernime.Service1\nExec="%s/bin/modern-ime-service"\n' "$HOME" \
  > "$HOME/services/org.modernime.Service1.service"
sed '/<type>session<\/type>/a\  <servicedir>services</servicedir>' \
  "$source_dir/tests/fixtures/dbus-session-isolated.conf" > "$HOME/bus.conf"

dbus-run-session --config-file="$HOME/bus.conf" -- bash -euo pipefail -s -- "$3" "$4" <<'SESSION'
umask 022
fcitx5 -D --disable=all --enable=modernime,dbus,dbusfrontend,keyboard >"$HOME/fcitx.log" 2>&1 &
fcitx_pid=$!
cleanup() {
  if (( $? != 0 )); then cat "$HOME/fcitx.log" >&2; fi
  kill "$fcitx_pid" 2>/dev/null || true
  wait "$fcitx_pid" 2>/dev/null || true
  if gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
      --method org.freedesktop.DBus.NameHasOwner org.modernime.Service1 | grep -q true; then
    gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
      --method org.modernime.Service1.Shutdown >/dev/null || true
  fi
}
trap cleanup EXIT
"$1" "$2"
SESSION
