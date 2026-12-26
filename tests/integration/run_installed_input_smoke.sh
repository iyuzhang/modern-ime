#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
prefix=$(realpath "${1:-/usr}")
if [[ ${2:-} != session ]]; then
    root=$(mktemp -d)
    trap 'rm -rf -- "$root"' EXIT
    install -d -m 700 "$root/run" "$root/services" "$root/config/fcitx5" "$root/data"
    if [[ $prefix != /usr ]]; then ln -s "$prefix/share/fcitx5" "$root/data/fcitx5"; fi
    install -m 0644 "$source_dir/tests/fixtures/fcitx-profile-modernime" "$root/config/fcitx5/profile"
    cp "$prefix/share/dbus-1/services/"org.modernime.*.service "$root/services/"
    sed '/<type>session<\/type>/a\  <servicedir>services</servicedir>' \
        "$source_dir/tests/fixtures/dbus-session-isolated.conf" > "$root/bus.conf"

    env -i HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config" \
        XDG_DATA_HOME="$root/data" XDG_STATE_HOME="$root/state" XDG_CACHE_HOME="$root/cache" \
        XDG_DATA_DIRS=/usr/local/share:/usr/share XDG_SESSION_TYPE=x11 LC_ALL=C.UTF-8 \
        PATH="$prefix/bin:/usr/bin:/bin" GTK_IM_MODULE=fcitx XMODIFIERS=@im=fcitx \
        QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software GSK_RENDERER=cairo GDK_BACKEND=x11 GTK_A11Y=none NO_AT_BRIDGE=1 \
        xvfb-run -a dbus-run-session --config-file="$root/bus.conf" -- bash "$0" "$prefix" session
    exit 0
fi

fcitx5 -D --disable=all --enable=modernime,dbus,dbusfrontend,keyboard,xim > "$HOME/fcitx.log" 2>&1 &
fcitx_pid=$!
client=
cleanup() {
    if (( $? != 0 )); then cat "$HOME"/*.log >&2; fi
    if [[ -n $client ]]; then kill "$client" 2>/dev/null || true; fi
    kill "$fcitx_pid" 2>/dev/null || true
    wait || true
}
trap cleanup EXIT

activate_ime() {
    sleep 0.3
    for _ in {1..20}; do
        fcitx5-remote -o || true
        fcitx5-remote -s modernime || true
        if [[ $(fcitx5-remote -n) == modernime ]]; then break; fi
        sleep 0.1
    done
    [[ $(fcitx5-remote -n) == modernime ]]
}

wait_for_text() {
    for _ in {1..80}; do
        if grep -qx "$1" "$HOME/client.log"; then return; fi
        sleep 0.05
    done
    printf 'GTK %s did not report %s.\n' "$major" "$1" >&2
    return 1
}

gdbus wait --session --timeout 5 org.fcitx.Fcitx5
diagnostics=$(gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
    --method org.modernime.Service1.Diagnostics)
[[ $diagnostics == *'"fcitx_registers_modernime":true'* && $diagnostics == *'"profile_contains_modernime":true'* ]]
for major in 3 4; do
    python3 "$source_dir/tests/integration/gtk_input_client.py" "$major" > "$HOME/client.log" 2>&1 &
    client=$!
    window=$(timeout 6 xdotool search --sync --onlyvisible --limit 1 --name "Modern IME GTK $major")
    xdotool windowfocus --sync "$window"
    activate_ime
    xdotool type --delay 60 shijie
    wait_for_text cancelled
    activate_ime
    xdotool type --delay 60 nihao
    gdbus wait --session --timeout 5 org.modernime.UI1
    for _ in {1..60}; do
        response=$(gdbus call --session --dest org.modernime.UI1 --object-path /org/modernime/UI1 \
            --method org.modernime.UI1.Status)
        if [[ $response == *'"visible":true'* ]]; then break; fi
        sleep 0.05
    done
    [[ $response == *'"visible":true'* && $response != *'"preedit":'* && $response != *nihao* ]]
    xdotool key space
    wait_for_text committed
    xdotool type --delay 60 mima7
    wait_for_text literal
    wait "$client"
    client=
    printf 'GTK %s cancelled unfinished input, committed Chinese and passed password input through.\n' "$major"
done
grep -F -e "$prefix/lib/" -e "$prefix/lib64/" "/proc/$fcitx_pid/maps" | grep -F '/fcitx5/libmodernime.so' >/dev/null
printf 'Loaded the installed Fcitx plugin and activated the local D-Bus service.\n'
