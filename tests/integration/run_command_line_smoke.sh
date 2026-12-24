#!/usr/bin/env bash
set -euo pipefail

bin=$1
version=$2
home=$(mktemp -d)
trap 'rm -rf -- "$home"' EXIT
ulimit -c 0
export LC_ALL=C.UTF-8 HOME="$home" DBUS_SESSION_BUS_ADDRESS="unix:path=$home/no-session"
export XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_CACHE_HOME="$home/cache"
export XDG_RUNTIME_DIR="$home" XDG_STATE_HOME="$home/state"
unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET QT_QPA_PLATFORM XDG_SESSION_TYPE

components=(settings candidate-ui service voice-worker)
case ${3:-} in
    '') components+=(asr-smoke) ;;
    --installed) ;;
    *) exit 2 ;;
esac
for component in "${components[@]}"; do
    name="modern-ime-$component"
    for option in --version -v; do
        output=$("$bin/$name" "$option")
        if [[ "$output" != "$name $version" ]]; then
            echo "Unexpected version for $name [$output]" >&2
            exit 1
        fi
    done
    output=$(QT_QPA_PLATFORM=unavailable "$bin/$name" --version)
    [[ "$output" == "$name $version" ]]
    for option in --help -h --help-all; do
        output=$("$bin/$name" "$option")
        [[ "$output" != *--smoke-test-model-installer* ]]
        [[ "$output" == *"$name"* && "$output" == *--version* && "$output" == *--help* ]]
    done
done

check_invalid_batch() {
    local rc=0 output
    output=$("$bin/modern-ime-asr-smoke" --wav one.wav --wav two.wav "$@" 2>&1) || rc=$?
    [[ $rc == 10 && $output == *"Multiple WAVs"* ]]
}
if [[ ${3:-} != --installed ]]; then
    check_invalid_batch
    check_invalid_batch --json --expected test
    check_invalid_batch --json --max-cer 0
fi

for component in settings candidate-ui; do
    rc=0
    output=$(QT_LOGGING_RULES='*.critical=false' "$bin/modern-ime-$component" 2>&1) || rc=$?
    [[ $rc == 1 && "$output" == *"graphical session"* ]]
done

test -z "$(ls -A "$home")"
