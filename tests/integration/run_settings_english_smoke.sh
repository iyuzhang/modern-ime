#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 ]]; then
    printf 'Usage: %s SETTINGS SERVICE\n' "$0" >&2
    exit 64
fi

root=$(mktemp -d)
export HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config"
export XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_STATE_HOME="$root/state"
export XDG_DATA_DIRS="$root/data:/usr/share" XDG_CONFIG_DIRS=/etc/xdg XDG_SESSION_TYPE=x11
export PULSE_SERVER="unix:$root/run/pulse/native" QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software QT_SCALE_FACTOR=1.5
export QT_IM_MODULE=compose
unset WAYLAND_DISPLAY SESSION_MANAGER LANGUAGE
install -d -m 0700 "$XDG_RUNTIME_DIR"
settings=$1
preference="$XDG_CONFIG_HOME/modern-ime/interface-language"
settings_pid=
service_pid=
window=

stop_settings() {
    if [[ -n $settings_pid ]]; then
        kill "$settings_pid" 2>/dev/null || true
        wait "$settings_pid" 2>/dev/null || true
        settings_pid=
    fi
}

cleanup() {
    local rc=$?
    if (( rc )); then cat "$root"/*.log >&2; fi
    stop_settings
    if [[ -n $service_pid ]]; then
        kill "$service_pid" 2>/dev/null || true
        wait "$service_pid" 2>/dev/null || true
    fi
    rm -rf "$root"
}
trap cleanup EXIT

expect_title() {
    local actual=
    for _ in {1..50}; do
        actual=$(xdotool getwindowname "$window")
        if [[ $actual == "$1" ]]; then return; fi
        sleep 0.04
    done
    printf 'Expected window title "%s", got "%s"\n' "$1" "$actual" >&2
    return 1
}

start_settings() {
    LC_ALL="$1" "$settings" >> "$root/settings.log" 2>&1 &
    settings_pid=$!
    window=$(timeout 5 xdotool search --sync --onlyvisible --limit 1 --pid "$settings_pid")
    xdotool windowfocus --sync "$window"
    expect_title "$2"
    sleep 0.25
}

keys() {
    xdotool key --delay 40 "$@"
}

expect_setting() {
    local config="$XDG_CONFIG_HOME/modern-ime/config.json"
    for _ in {1..50}; do
        if grep -Eq "\"$1\"[[:space:]]*:[[:space:]]*$2" "$config"; then return; fi
        sleep 0.04
    done
    printf 'Expected %s=%s\n' "$1" "$2" >&2
    return 1
}

"$2" > "$root/service.log" 2>&1 &
service_pid=$!
gdbus wait --session --timeout 4 org.modernime.Service1
owner=$(gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.GetConnectionUnixProcessID org.modernime.Service1)
[[ $owner == "(uint32 $service_pid,)" ]]
gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
    --method org.modernime.Service1.GetConfig > /dev/null
cp "$XDG_CONFIG_HOME/modern-ime/config.json" "$root/service-config"

start_settings en_US.UTF-8 "Modern IME Settings"
[[ ! -e $preference ]]
# Translate inactive pages before the stacked layout has shown them.
keys alt+l
expect_title "Modern IME 设置"
keys alt+l
expect_title "Modern IME Settings"
for size in '930 540' '1330 684'; do
    read -r width height <<< "$size"
    xdotool windowsize "$window" "$width" "$height"
    keys alt+2 alt+3 alt+e Escape alt+i Escape alt+4 alt+5 alt+6 alt+7 alt+1 alt+l
    expect_title "Modern IME 设置"
    [[ $(cat "$preference") == zh ]]
    keys alt+2 alt+3 alt+4 alt+5 alt+6 alt+7 alt+1 alt+l
    expect_title "Modern IME Settings"
    [[ $(cat "$preference") == en ]]
done
[[ $(stat -c %a "$preference") == 600 ]]
stop_settings

start_settings zh_CN.UTF-8 "Modern IME Settings"
keys alt+1 Tab Right space
expect_title "Modern IME 设置"
stop_settings

start_settings en_US.UTF-8 "Modern IME 设置"
stop_settings
rm "$preference"
printf 'en\n' > "$root/unrelated"
ln -s "$root/unrelated" "$preference"
start_settings zh_CN.UTF-8 "Modern IME 设置"
keys alt+l
expect_title "Modern IME Settings"
keys alt+l
expect_title "Modern IME 设置"
[[ -L $preference && $(cat "$root/unrelated") == en ]]
stop_settings

rm "$preference"
mkdir "$preference"

start_settings C.UTF-8 "Modern IME 设置"
keys alt+l
expect_title "Modern IME Settings"
[[ -d $preference ]]
rmdir "$preference"
keys alt+l
expect_title "Modern IME 设置"
[[ $(cat "$preference") == zh ]]
cmp "$XDG_CONFIG_HOME/modern-ime/config.json" "$root/service-config"
expect_setting learn_from_input true
keys alt+l alt+3 ctrl+f Tab Tab Tab space
expect_setting learn_from_input false
keys alt+1 alt+l alt+3 ctrl+f Tab Tab Tab space
expect_setting learn_from_input true
# Move one choice from a nondefault value after each translation.
keys alt+2 Tab Tab Tab Down Down
expect_setting punctuation_mode '"english"'
keys alt+1 alt+l
expect_title "Modern IME Settings"
keys alt+2 Tab Tab Tab Up
expect_setting punctuation_mode '"chinese"'
keys alt+1 alt+l
expect_title "Modern IME 设置"
keys alt+2 Tab Tab Tab Up
expect_setting punctuation_mode '"smart"'
if grep -q 'qrc:/qml/' "$root/settings.log"; then exit 1; fi
printf 'Verified locale detection, live language changes, failed writes, preference isolation and keyboard access to learning.\n'
