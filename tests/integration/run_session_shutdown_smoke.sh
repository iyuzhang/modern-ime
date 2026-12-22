#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 ]]; then
    printf 'Usage: %s SERVICE CANDIDATE_UI\n' "$0" >&2
    exit 64
fi

root=$(mktemp -d)
daemon=
service=
panel=
cleanup() {
    if (( $? != 0 )); then cat "$root"/*.log >&2; fi
    for pid in "$panel" "$service" "$daemon"; do
        if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
    done
    wait || true
    rm -rf -- "$root"
}
trap cleanup EXIT

export HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config"
export XDG_DATA_HOME="$root/data" XDG_STATE_HOME="$root/state" XDG_CACHE_HOME="$root/cache"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS
install -d -m 0700 "$XDG_RUNTIME_DIR"
fixtures=$(cd "$(dirname "${BASH_SOURCE[0]}")/../fixtures" && pwd)
dbus-daemon --nofork --config-file="$fixtures/dbus-session-isolated.conf" --print-address=1 \
    > "$root/address" 2> "$root/bus.log" &
daemon=$!
for _ in {1..100}; do
    if [[ -s $root/address ]]; then break; fi
    sleep 0.02
done
read -r DBUS_SESSION_BUS_ADDRESS < "$root/address"
[[ $DBUS_SESSION_BUS_ADDRESS == unix:* ]]
export DBUS_SESSION_BUS_ADDRESS
"$1" > "$root/service.log" 2>&1 &
service=$!
"$2" > "$root/panel.log" 2>&1 &
panel=$!
gdbus wait --session --timeout 4 org.modernime.Service1
gdbus wait --session --timeout 4 org.modernime.UI1
kill "$daemon"
wait "$daemon" || true
daemon=
for _ in {1..100}; do
    if ! kill -0 "$service" "$panel" 2>/dev/null; then break; fi
    sleep 0.03
done
for pid in "$service" "$panel"; do
    if kill -0 "$pid" 2>/dev/null; then
        printf 'Process %s outlived its private session bus.\n' "$pid" >&2
        exit 1
    fi
    wait "$pid"
done
service=
panel=
printf 'Control service and candidate window both stopped on bus disconnect.\n'
