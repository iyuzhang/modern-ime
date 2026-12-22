#!/usr/bin/env bash
set -euo pipefail

root=$(mktemp -d)
export HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config"
export XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_STATE_HOME="$root/state"
export XDG_DATA_DIRS="$root/data:/usr/share" XDG_CONFIG_DIRS=/etc/xdg
export XMODIFIERS=@im=fcitx QT_IM_MODULE=fcitx QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software
export PULSE_SERVER="unix:$root/run/pulse/native" QT_SCALE_FACTOR=1 NO_AT_BRIDGE=1
unset WAYLAND_DISPLAY SESSION_MANAGER MODERN_IME_TEST_UI_STATUS
settings_pid=
service_pid=

cleanup() {
    local rc=$?
    if (( rc )); then cat "$root"/*.log >&2; fi
    if [[ -f $root/fcitx.pid ]]; then kill "$(cat "$root/fcitx.pid")" 2>/dev/null || true; fi
    for pid in "$settings_pid" "$service_pid"; do
        if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
    done
    wait || true
    # Wait for the detached Fcitx process to finish saving its temporary profile.
    if [[ -f $root/fcitx.lock ]]; then flock -w 4 "$root/fcitx.lock" true; fi
    rm -rf "$root"
}
trap cleanup EXIT

open_settings() {
    "$1" >> "$root/settings.log" 2>&1 &
    settings_pid=$!
    local window
    window=$(timeout 5 xdotool search --sync --onlyvisible --limit 1 --pid "$settings_pid")
    xdotool windowfocus --sync "$window"
    sleep 0.45
}

keys() {
    xdotool key --delay 65 "$@"
    sleep 0.18
}

install -d -m 700 "$root/bin" "$root/run" "$root/config/fcitx5" "$root/data/fcitx5/"{addon,inputmethod}
profile="$root/config/fcitx5/profile"
sed -e 's/^DefaultIM=.*/DefaultIM=keyboard-us/' -e '/Groups\/0\/Items\/1/,/^$/d' \
    "$1/tests/fixtures/fcitx-profile-modernime" > "$profile"
sed "s|^Library=.*|Library=${2%.so}|" "$1/data/fcitx5/modernime.conf" > "$root/data/fcitx5/addon/modernime.conf"
cp "$1/data/fcitx5/modernime-inputmethod.conf" "$root/data/fcitx5/inputmethod/modernime.conf"
cp "$profile" "$root/original"
export FCITX_TEST_EXECUTABLE
FCITX_TEST_EXECUTABLE=$(command -v fcitx5)
export PATH="$root/bin:$PATH"
cat > "$root/bin/fcitx5" <<'SH'
#!/bin/sh
[ "$#" = 0 ] || exit 1
[ -z "${QT_IM_MODULE+x}" ] || exit 1
exec 9>"$HOME/fcitx.lock"
flock -n 9
echo $$ > "$HOME/fcitx.pid"
exec "$FCITX_TEST_EXECUTABLE" -D --disable=all --enable=modernime,dbus,dbusfrontend,keyboard > "$HOME/fcitx.log" 2>&1
SH
cat > "$root/bin/desktop-tool" <<'SH'
#!/bin/sh
echo "${0##*/} $*" >> "$HOME/actions.log"
SH
chmod 0700 "$root/bin/fcitx5" "$root/bin/desktop-tool"
for tool in systemsettings systemsettings5 gnome-language-selector im-config; do
    ln -s desktop-tool "$root/bin/$tool"
done

"$4" > "$root/service.log" 2>&1 &
service_pid=$!
gdbus wait --session --timeout 4 org.modernime.Service1
export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=KDE
open_settings "$3"
keys alt+1 Tab Tab space
grep -Fxq 'systemsettings kcm_virtualkeyboard' "$root/actions.log"
[[ ! -e $root/fcitx.pid ]]
theme="$XDG_DATA_HOME/fcitx5/themes/modern-ime-midnight/theme.conf"
keys alt+5 Tab Tab Tab space
keys space
[[ ! -e $theme ]]
keys alt+5 Tab Tab Tab space
keys Tab space
grep -Fxq 'Name=Modern IME · Midnight' "$theme"
[[ ! -e $XDG_CONFIG_HOME/fcitx5/conf/classicui.conf ]]
keys space
kill "$settings_pid"
wait "$settings_pid" || true
settings_pid=

export XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=ubuntu:GNOME
unset QT_IM_MODULE QT_IM_MODULES XMODIFIERS
ln -s /bin/true "$root/bin/modern-ime-candidate-ui"
open_settings "$3"
keys alt+1 Tab Tab Tab space
grep -Fxq 'gnome-language-selector ' "$root/actions.log"
keys alt+1 Tab Tab space
keys Escape
[[ ! -e $root/fcitx.pid && ! -e $root/.xinputrc ]]
cmp "$profile" "$root/original"
keys alt+1 Tab Tab space
keys Tab space
gdbus wait --session --timeout 5 org.fcitx.Fcitx5
[[ -s $root/fcitx.pid && ! -e $root/.xinputrc && $(wc -l < "$root/actions.log") == 2 ]]
diagnostics() {
    gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
        --method org.modernime.Service1.Diagnostics
}
for _ in {1..60}; do
    if [[ $(diagnostics) == *'"fcitx_registers_modernime":true'* ]]; then break; fi
    sleep 0.05
done
[[ $(diagnostics) == *'"profile_contains_modernime":false'* ]]
sleep 0.5
keys alt+1 Tab Tab space
for _ in {1..60}; do
    if [[ $(diagnostics) == *'"profile_contains_modernime":true'* ]]; then break; fi
    sleep 0.05
done
[[ $(diagnostics) == *'"profile_contains_modernime":true'* ]]
for _ in {1..60}; do
    if [[ $(fcitx5-remote -n) == modernime ]]; then break; fi
    sleep 0.05
done
[[ $(fcitx5-remote -n) == modernime ]]
xdotool type --delay 75 nihao
keys space ctrl+a ctrl+c
fcitx5-remote -c
keys alt+3 Tab
xdotool type --delay 35 typed
keys Tab ctrl+v Return
for _ in {1..40}; do
    phrases=$(gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
        --method org.modernime.Service1.ListLexemes typed)
    if [[ $phrases == *'"output":"你好"'* ]]; then break; fi
    sleep 0.05
done
[[ $phrases == *'"output":"你好"'* ]]
printf 'Desktop actions, cancellation, explicit startup and unconfigured X11 practice passed.\n'
