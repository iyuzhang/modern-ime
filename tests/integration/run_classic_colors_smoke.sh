#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 ]]; then
    printf 'Usage: %s SETTINGS SERVICE\n' "$0" >&2
    exit 64
fi

root=$(mktemp -d)
export HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config"
export XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_STATE_HOME="$root/state"
export XDG_DATA_DIRS="$root/data:/usr/share" XDG_CONFIG_DIRS=/etc/xdg
export QT_IM_MODULE=compose QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software QT_SCALE_FACTOR=1 NO_AT_BRIDGE=1
export PULSE_SERVER="unix:$root/run/pulse/native" DBUS_SYSTEM_BUS_ADDRESS="unix:path=$root/no-system-bus"
unset WAYLAND_DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE SESSION_MANAGER LANGUAGE
settings=$1
settings_pid=
service_pid=
fcitx_pid=
panel="$XDG_CONFIG_HOME/fcitx5/conf/classicui.conf"
history_file="$XDG_STATE_HOME/modern-ime/classic-colors.json"
themes="$XDG_DATA_HOME/fcitx5/themes"

stop_window() {
    if [[ -n $settings_pid ]]; then
        kill "$settings_pid" 2>/dev/null || true
        wait "$settings_pid" 2>/dev/null || true
        settings_pid=
    fi
}

cleanup() {
    local rc=$?
    if (( rc )); then cat "$root"/*.log "$panel" >&2 || true; fi
    stop_window
    for pid in "$service_pid" "$fcitx_pid"; do
        if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
    done
    wait || true
    rm -rf -- "$root"
}
trap cleanup EXIT

open_window() {
    local window
    XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=KDE "$settings" >>"$root/settings.log" 2>&1 &
    settings_pid=$!
    window=$(timeout 5 xdotool search --onlyvisible --sync --limit 1 --pid "$settings_pid")
    xdotool windowfocus --sync "$window"
    sleep 0.5
    keys alt+5
}

keys() {
    xdotool key --delay 50 "$@"
    sleep 0.22
}

open_action() {
    keys alt+5 Tab Tab Tab Tab "$@" space
}

expect_colors() {
    for _ in {1..60}; do
        if grep -Exq "(# )?Theme=$1" "$panel" && grep -Exq "(# )?DarkTheme=$2" "$panel"; then
            local live
            live=$(gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
                --method org.fcitx.Fcitx.Controller1.GetConfig fcitx://config/addon/classicui)
            [[ $live == *"'Theme': <'$1'>"* && $live == *"'DarkTheme': <'$2'>"* ]]
            [[ $live == *"'UseDarkTheme': <'$3'>"* ]]
            grep -Fxq 'Font="Sans 14"' "$panel"
            grep -Fxq 'WheelForPaging=False' "$panel"
            grep -Exq "(# )?UseDarkTheme=$3" "$panel"
            return
        fi
        sleep 0.05
    done
    printf 'Expected Fcitx colors %s and %s.\n' "$1" "$2" >&2
    exit 1
}

install -d -m 0700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/fcitx5/conf" "$XDG_STATE_HOME/modern-ime"
cat >"$panel" <<'CONFIG'
Font="Sans 14"
WheelForPaging=False
Theme=default
DarkTheme=default-dark
UseDarkTheme=True
CONFIG
cp "$panel" "$root/initial"
fcitx5 -D --disable=all --enable=keyboard,xcb,classicui,dbus,dbusfrontend >"$root/fcitx.log" 2>&1 &
fcitx_pid=$!
gdbus wait --session --timeout 5 org.fcitx.Fcitx5
"$2" >"$root/service.log" 2>&1 &
service_pid=$!
gdbus wait --session --timeout 5 org.modernime.Service1

open_window
open_action
keys Escape
cmp "$panel" "$root/initial"
[[ ! -e $themes/modern-ime-midnight && ! -e $history_file ]]

printf 'untouched\n' >"$root/unrelated"
ln -s "$root/unrelated" "$history_file"
open_action
keys Tab space
cmp "$panel" "$root/initial"
[[ -L $history_file && $(cat "$root/unrelated") == untouched ]]
rm "$history_file"

open_action
keys Tab space
expect_colors modern-ime-midnight modern-ime-midnight True
[[ $(stat -c %a "$history_file") == 600 ]]

open_action Tab Tab
expect_colors modern-ime-midnight modern-ime-midnight True
gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
    --method org.modernime.Service1.GetConfig | grep -Fq '"theme":"midnight"'
open_action Tab
keys Tab space
expect_colors modern-ime-aurora modern-ime-aurora True
stop_window

open_window
xdotool windowsize "$(xdotool getwindowfocus)" 620 360
open_action
keys Tab space
expect_colors default default-dark True
[[ ! -e $history_file ]]

open_action
keys Tab space
expect_colors modern-ime-midnight modern-ime-midnight True
open_action
gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
    --method org.fcitx.Fcitx.Controller1.SetConfig fcitx://config/addon/classicui \
    "<{'Theme': <'default-dark'>, 'UseDarkTheme': <'False'>}>" >/dev/null
keys Tab space
expect_colors default-dark modern-ime-midnight False

open_action
keys Tab space
expect_colors modern-ime-midnight modern-ime-midnight False
open_action
keys Tab space
expect_colors default-dark modern-ime-midnight False
[[ ! -e $history_file ]]
if grep -q 'qrc:/qml/' "$root/settings.log"; then exit 1; fi
printf 'Verified Classic UI consent, undo across restarts, dark mode and concurrent edits.\n'
