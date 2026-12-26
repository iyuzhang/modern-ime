#!/usr/bin/env bash
set -euo pipefail

if [[ $# == 1 && $1 == --installed ]]; then
    if (( EUID == 0 )); then
        printf 'Run the installed launcher test as an unprivileged user.\n' >&2
        exit 1
    fi
    source_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
    root=$(mktemp -d)
    trap 'rm -rf -- "$root"' EXIT
    install -d -m 0700 "$root/run" "$root/config" "$root/data" "$root/services"
    cp /usr/share/dbus-1/services/org.modernime.*.service "$root/services/"
    sed '/<type>session<\/type>/a\  <servicedir>services</servicedir>' \
        "$source_dir/tests/fixtures/dbus-session-isolated.conf" > "$root/bus.conf"
    env -i HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config" \
        XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_STATE_HOME="$root/state" \
        XDG_DATA_DIRS=/usr/share XDG_SESSION_TYPE=x11 LC_ALL=C.UTF-8 PATH=/usr/bin:/bin \
        DBUS_SYSTEM_BUS_ADDRESS="unix:path=$root/no-system-bus" PULSE_SERVER="unix:$root/no-pulse" \
        QT_QUICK_BACKEND=software NO_AT_BRIDGE=1 \
        xvfb-run -a -s "-screen 0 1366x768x24 -noreset" dbus-run-session --config-file="$root/bus.conf" -- \
        bash "$0" --session "$root"
    exit 0
fi

mode=build
if [[ $# == 2 && $1 == --session && $2 == "$HOME" && -f $HOME/bus.conf ]]; then
    mode=installed
    root=$HOME
elif [[ $# == 4 ]]; then
    root=$(mktemp -d)
    export HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config"
    export XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_STATE_HOME="$root/state"
    export XDG_DATA_DIRS="$root/data:/usr/share" XDG_CONFIG_DIRS=/etc/xdg
    export XMODIFIERS=@im=fcitx QT_IM_MODULE=fcitx QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software
    export PULSE_SERVER="unix:$root/run/pulse/native" QT_SCALE_FACTOR=1 NO_AT_BRIDGE=1
    unset WAYLAND_DISPLAY SESSION_MANAGER MODERN_IME_TEST_UI_STATUS FCITX_CONFIG_HOME FCITX_CONFIG_DIRS
else
    printf 'usage: %s --installed | SOURCE_DIR ENGINE SETTINGS SERVICE\n' "$0" >&2
    exit 64
fi

profile="$root/config/fcitx5/profile"
fcitx_pid=
settings_pid=
service_pid=

cleanup() {
    local rc=$?
    if (( rc )); then cat "$root"/*.log >&2; fi
    if [[ -f $root/fcitx.pid ]]; then kill "$(cat "$root/fcitx.pid")" 2>/dev/null || true; fi
    for pid in "$settings_pid" "$service_pid" "$fcitx_pid"; do
        if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
    done
    wait || true
    # Wait for the detached Fcitx process to finish saving its temporary profile.
    if [[ -f $root/fcitx.lock ]]; then flock -w 4 "$root/fcitx.lock" true; fi
    if [[ $mode == installed ]]; then
        wait_for_exit "$settings_pid"
        wait_for_exit "$fcitx_pid"
    else
        rm -rf "$root"
    fi
}

wait_for_exit() {
    local pid=$1
    if [[ -z $pid ]]; then return; fi
    # Check detached processes without waiting for an unrelated parent to reap them.
    for _ in {1..100}; do
        if [[ ! -e /proc/$pid/exe ]]; then return; fi
        sleep 0.04
    done
    printf 'Timed out waiting for process %s before removing its test profile.\n' "$pid" >&2
    return 1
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

service() {
    local method=$1
    shift
    gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
        --method "org.modernime.Service1.$method" "$@"
}

wait_for() {
    local expected=$1 response=
    shift
    for _ in {1..70}; do
        response=$("$@" 2>/dev/null || true)
        if [[ $response == *"$expected"* ]]; then return; fi
        sleep 0.06
    done
    printf 'Expected %s from %s, last response %s\n' "$expected" "$*" "$response" >&2
    return 1
}

prepare_build_session() {
    install -d -m 700 "$root/bin" "$root/run" "$root/config/fcitx5" "$root/data/fcitx5/"{addon,inputmethod}
    cat > "$profile" <<'PROFILE'
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=keyboard-fr

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=keyboard-de
Layout=us

[Groups/0/Items/2]
Name=keyboard-fr
Layout=

[GroupOrder]
0=Default
PROFILE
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
if [ "$XDG_CURRENT_DESKTOP" = ubuntu:GNOME ] && [ "$XDG_SESSION_TYPE" = wayland ]; then
    echo "${QT_IM_MODULE:-unset}" > "$HOME/child-module"
    echo "${QT_IM_MODULES:-unset}" > "$HOME/child-modules"
fi
SH
    chmod 0700 "$root/bin/fcitx5" "$root/bin/desktop-tool"
    for tool in systemsettings systemsettings5 gnome-language-selector im-config; do
        ln -s desktop-tool "$root/bin/$tool"
    done

    "$4" > "$root/service.log" 2>&1 &
    service_pid=$!
    gdbus wait --session --timeout 4 org.modernime.Service1
}

check_gnome_login() {
    local -x IM_CONFIG_PHASE=1 QT_IM_MODULE=ibus XMODIFIERS=@im=ibus
    local entry="$XDG_CONFIG_HOME/autostart/modern-ime-fcitx5.desktop"
    local layout="$XDG_CONFIG_HOME/fcitx5/conf/wayland.conf"
    local mock="$root/login"
    install -d -m 700 "$mock"
    cat > "$mock/fcitx5" <<'SH'
#!/bin/sh
echo "$#" >> "$HOME/starts"
SH
    chmod 0700 "$mock/fcitx5"
    open_settings "$1"
    keys alt+1 alt+d
    keys Escape
    [[ ! -e $entry && ! -e $layout && ! -e $root/.xinputrc ]]
    keys alt+d
    keys Tab space
    grep -Fxq 'Allow Overriding System XKB Settings=False' "$layout"
    grep -Fxq 'OnlyShowIn=GNOME;' "$entry"
    grep -Fxq "Exec=\"$1\" --gnome-autostart" "$entry"
    [[ ! -e $root/fcitx.pid && ! -e $root/.xinputrc ]]
    (
        export PATH="$mock:$PATH"
        unset DISPLAY QT_QPA_PLATFORM
        XDG_SESSION_TYPE=x11 WAYLAND_DISPLAY=wayland-1 "$1" --gnome-autostart
        XDG_CURRENT_DESKTOP=KDE "$1" --gnome-autostart
        mv "$layout" "$layout.saved"
        "$1" --gnome-autostart
        mv "$layout.saved" "$layout"
        cp "$entry" "$entry.saved"
        echo 'Hidden=true' >> "$entry"
        "$1" --gnome-autostart
        mv "$entry" "$entry.changed"
        ln -s "$entry.saved" "$entry"
        "$1" --gnome-autostart
        rm "$entry"
        mv "$entry.saved" "$entry"
        GTK_IM_MODULE=fcitx "$1" --gnome-autostart
        QT_IM_MODULE=fcitx "$1" --gnome-autostart
        QT_IM_MODULES=wayland "$1" --gnome-autostart
        XMODIFIERS=@im=fcitx "$1" --gnome-autostart
        env -u IM_CONFIG_PHASE "$1" --gnome-autostart
        ln -s missing "$root/.xinputrc"
        "$1" --gnome-autostart
        rm "$root/.xinputrc"
        for method in ibus fcitx5 none; do
            printf 'run_im %s\n' "$method" > "$root/.xinputrc"
            "$1" --gnome-autostart
            grep -Fxq "run_im $method" "$root/.xinputrc"
        done
        rm "$root/.xinputrc"
        printf '[Desktop Entry]\nExec=fcitx5\n' > "$XDG_CONFIG_HOME/autostart/fcitx5.desktop"
        "$1" --gnome-autostart
        rm "$XDG_CONFIG_HOME/autostart/fcitx5.desktop"
        [[ ! -e $root/starts ]]
        "$1" --gnome-autostart
        [[ $(cat "$root/starts") == 0 ]]
        rm "$root/starts"
        local session="$XDG_CONFIG_DIRS/autostart/im-launch.desktop"
        mv "$session" "$session.saved"
        printf '[Desktop Entry]\nExec=/usr/bin/true\n' > "$session"
        printf 'run_im ibus\n' > "$root/.xinputrc"
        "$1" --gnome-autostart
        [[ ! -e $root/starts ]]
        env -u IM_CONFIG_PHASE -u QT_IM_MODULE "$1" --gnome-autostart
        [[ $(cat "$root/starts") == 0 ]]
        mv "$session.saved" "$session"
    )
    keys alt+7
    keys alt+d
    keys Escape
    [[ -f $entry ]]
    keys alt+d
    keys Tab space
    [[ ! -e $entry && -e $layout ]]
    grep -Fxq 'run_im ibus' "$root/.xinputrc"
    rm "$root/.xinputrc"
    keys alt+7 alt+u
    keys Escape
    grep -Fxq 'Allow Overriding System XKB Settings=False' "$layout"
    keys alt+u
    keys Tab space
    [[ ! -e $entry && ! -e $layout && ! -e $root/.xinputrc ]]
    kill "$settings_pid"
    wait "$settings_pid" || true
    settings_pid=
}

check_desktop_actions() {
    export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=KDE
    open_settings "$1"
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

    export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=ubuntu:GNOME
    unset QT_IM_MODULE QT_IM_MODULES GTK_IM_MODULE IM_CONFIG_PHASE
    export XDG_CONFIG_DIRS="$root/desktop"
    local launcher="$XDG_CONFIG_DIRS/autostart/im-launch.desktop"
    install -d -m 700 "$(dirname "$launcher")"
    printf '[Desktop Entry]\nExec=fcitx5\nHidden=true\n' > "$XDG_CONFIG_DIRS/autostart/org.fcitx.Fcitx5.desktop"
    printf "[Desktop Entry]\nExec=sh -c 'IM_CONFIG_CHECK_ENV=1 im-launch true'\n" > "$launcher"
    check_gnome_login "$1"
    open_settings "$1"
    grep -q '/libfcitx5platforminputcontextplugin.so$' "/proc/$settings_pid/maps"
    layout="$XDG_CONFIG_HOME/fcitx5/conf/wayland.conf"
    # Reach the standalone option past the preview field and its example toggle.
    keys ctrl+f Tab Tab space
    keys Escape
    [[ ! -e $layout && ! -e $root/child-module && ! -e $root/fcitx.pid ]]
    keys ctrl+f Tab Tab space
    keys Tab space
    grep -Fxq 'Allow Overriding System XKB Settings=False' "$layout"
    [[ ! -e $root/child-module && ! -e $root/fcitx.pid && ! -e $root/.xinputrc ]]
    keys alt+7 alt+u
    printf "Other=10\nAllow Overriding System XKB Settings=False\n" > "$layout"
    cp "$layout" "$root/manual"
    keys Tab space
    cmp "$layout" "$root/manual"
    kill "$settings_pid"
    wait "$settings_pid" || true
    settings_pid=

    rm "$layout"
    export QT_IM_MODULE=ibus
    open_settings "$1"
    grep -q '/libfcitx5platforminputcontextplugin.so$' "/proc/$settings_pid/maps"
    kill "$settings_pid"
    wait "$settings_pid" || true
    settings_pid=

    export QT_IM_MODULES='wayland;ibus'
    open_settings "$1"
    grep -q '/libfcitx5platforminputcontextplugin.so$' "/proc/$settings_pid/maps"
    [[ ! -e $layout ]]
    keys alt+1 Tab Tab space
    keys Escape
    [[ ! -e $layout && ! -e $root/fcitx.pid ]]
    keys alt+1 alt+d
    keys Escape
    [[ ! -e $layout && ! -e $root/child-module ]]
    keys alt+1 alt+d
    keys Tab space
    grep -Fxq 'Allow Overriding System XKB Settings=False' "$layout"
    grep -Fxq ibus "$root/child-module"
    grep -Fxq 'wayland;ibus' "$root/child-modules"
    [[ ! -e $root/fcitx.pid ]]
    kill "$settings_pid"
    wait "$settings_pid" || true
    settings_pid=

    export XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=ubuntu:GNOME XDG_CONFIG_DIRS=/etc/xdg
    unset QT_IM_MODULE QT_IM_MODULES XMODIFIERS
    ln -s /bin/true "$root/bin/modern-ime-candidate-ui"
    open_settings "$1"
    keys alt+1 alt+d
    grep -Fxq 'gnome-language-selector ' "$root/actions.log"
}

check_offline_lookup() {
    keys ctrl+f End i space Return
    keys ctrl+f
    # Reject the full expression instead of copying a truncated answer over 可以.
    xdotool type --delay 3 "v1$(printf '+1%.0s' {1..32})"
    keys Return
    [[ $(service ListLexemes '') == *'"entries":[]'* ]]
    keys alt+3 Tab
    xdotool type --delay 35 lookup
    keys Tab ctrl+v Return
    wait_for '"output":"可以"' service ListLexemes lookup
    wait_for '"fcitx_running":false' service Diagnostics
    [[ ! -e $root/fcitx.pid && ! -e $root/.xinputrc ]]
}

open_installed_launcher() {
    local window
    gio launch /usr/share/applications/modern-ime-settings.desktop > "$root/settings.log" 2>&1
    window=$(timeout 6 xdotool search --sync --onlyvisible --limit 1 --name 'Modern IME')
    settings_pid=$(xdotool getwindowpid "$window")
    xdotool windowfocus --sync "$window"
    gdbus wait --session --timeout 5 org.modernime.Service1
    wait_for '"fcitx_running":false' service Diagnostics
    [[ ! -e $profile ]]
    sleep 0.6
}

if [[ $mode == installed ]]; then
    open_installed_launcher
else
    prepare_build_session "$@"
    check_desktop_actions "$3"
fi
check_offline_lookup

keys alt+1 Tab Tab space
keys Escape
[[ ! -e $root/fcitx.pid && ! -e $root/.xinputrc ]]
wait_for '"fcitx_running":false' service Diagnostics
if [[ $mode == installed ]]; then
    [[ ! -e $profile ]]
else
    cmp "$profile" "$root/original"
fi

keys alt+1 Tab Tab space
keys Tab space
gdbus wait --session --timeout 5 org.fcitx.Fcitx5
[[ ! -e $root/.xinputrc ]]
if [[ $mode == installed ]]; then
    owner=$(gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
        --method org.freedesktop.DBus.GetConnectionUnixProcessID org.fcitx.Fcitx5)
    fcitx_pid=$(sed -nE 's/.*uint32 ([0-9]+).*/\1/p' <<< "$owner")
    [[ -n $fcitx_pid ]]
else
    [[ -s $root/fcitx.pid && $(wc -l < "$root/actions.log") == 3 ]]
fi
wait_for '"fcitx_registers_modernime":true' service Diagnostics
wait_for '"fcitx_group_available":true' service Diagnostics
wait_for '"profile_contains_modernime":false' service Diagnostics
sleep 0.6
xdotool windowfocus --sync "$(xdotool search --onlyvisible --limit 1 --pid "$settings_pid")"
keys alt+1 ctrl+f alt+t
wait_for '"profile_contains_modernime":true' service Diagnostics
wait_for modernime fcitx5-remote -n
if [[ $mode != installed ]]; then
    full=$(gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
        --method org.fcitx.Fcitx.Controller1.FullInputMethodGroupInfo Default)
    [[ $full == "('Default', 'keyboard-fr',"* ]]
    grep -Fxq 'DefaultIM=keyboard-fr' "$profile"
fi
xdotool type --delay 90 nihao
if [[ $mode == installed ]]; then
    gdbus wait --session --timeout 5 org.modernime.UI1
    wait_for '"visible":true' gdbus call --session --dest org.modernime.UI1 --object-path /org/modernime/UI1 \
        --method org.modernime.UI1.Status
    grep -Eq '/usr/lib(64)?/([^/]+/)?fcitx5/libmodernime\.so$' "/proc/$fcitx_pid/maps"
    if grep -Eq 'qrc:/qml/|[Ff]ailed to load|[Nn]ot installed' "$root/settings.log"; then exit 1; fi
fi
keys space ctrl+a ctrl+c
fcitx5-remote -c
keys alt+3 Tab
xdotool type --delay 35 typed
keys Tab ctrl+v Return
wait_for '"output":"你好"' service ListLexemes typed
printf 'Verified %s launcher, cancellation, Fcitx startup, enablement and X11 practice without preset input modules.\n' "$mode"
