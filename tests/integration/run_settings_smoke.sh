#!/usr/bin/env bash
set -euo pipefail

if (( $# != 5 && $# != 6 )); then
    printf 'Usage: %s SOURCE_DIR ENGINE_LIBRARY SETTINGS SERVICE CANDIDATE_UI [PREFERENCE_TEST_EDITOR]\n' "$0" >&2
    exit 64
fi

root=$(mktemp -d)
export HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config"
export XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_STATE_HOME="$root/state"
export XDG_DATA_DIRS="$root/data:/usr/share" XDG_CONFIG_DIRS=/etc/xdg XDG_SESSION_TYPE=x11
export PULSE_SERVER="unix:$root/run/pulse/native" PATH="$root/bin:$PATH"
export XMODIFIERS=@im=fcitx QT_IM_MODULE=fcitx QT_QPA_PLATFORM=xcb QT_QUICK_BACKEND=software QT_SCALE_FACTOR=1.5
unset WAYLAND_DISPLAY SESSION_MANAGER QT_IM_MODULES MODERN_IME_TEST_UI_STATUS
pids=()

cleanup() {
    local rc=$?
    if (( rc )); then cat "$root"/*.log >&2; fi
    if [[ -n ${service_pid:-} ]]; then kill -CONT "$service_pid" 2>/dev/null || true; fi
    for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null || true; done
    wait || true
    rm -rf "$root"
}
trap cleanup EXIT

service() {
    local method=$1
    shift
    gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
        --method "org.modernime.Service1.$method" "$@"
}

candidate() {
    gdbus call --session --dest org.modernime.UI1 --object-path /org/modernime/UI1 \
        --method org.modernime.UI1.Status
}

wait_for() {
    local expected=$1 response=
    shift
    for _ in {1..60}; do
        response=$("$@" 2>/dev/null || true)
        if [[ $response == *"$expected"* ]]; then return; fi
        sleep 0.05
    done
    printf '%s did not contain %s. Last response: %s\n' "$*" "$expected" "$response" >&2
    return 1
}

focus_client() {
    xdotool windowfocus --sync "$1"
    # Wait for Qt to register its input context after the X11 focus event.
    wait_for "program:$2 frontend:dbus focus:1" \
        gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
        --method org.fcitx.Fcitx.Controller1.DebugInfo
}

require_owner() {
    local owner
    gdbus wait --session --timeout 4 "$1"
    owner=$(gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
        --method org.freedesktop.DBus.GetConnectionUnixProcessID "$1")
    if [[ $owner != "(uint32 $2,)" ]]; then
        printf 'Unexpected D-Bus owner for %s: %s\n' "$1" "$owner" >&2
        return 1
    fi
}

keys() {
    xdotool key --delay 45 "$@"
}

save_clipboard_as_phrase() {
    keys alt+3 Tab
    xdotool type --delay 20 "$1"
    keys Tab ctrl+v Return
}

install -d -m 0700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/fcitx5" "$XDG_DATA_HOME/fcitx5/addon" \
    "$XDG_DATA_HOME/fcitx5/inputmethod" "$root/bin"
sed "s|^Library=.*|Library=${2%.so}|" "$1/data/fcitx5/modernime.conf" > "$XDG_DATA_HOME/fcitx5/addon/modernime.conf"
install -m 0644 "$1/data/fcitx5/modernime-inputmethod.conf" "$XDG_DATA_HOME/fcitx5/inputmethod/modernime.conf"
profile="$XDG_CONFIG_HOME/fcitx5/profile"
if [[ -n ${6:-} ]]; then
    sed 's/modernime/keyboard-fr/g' "$1/tests/fixtures/fcitx-profile-modernime" > "$profile"
else
    sed -e 's/^DefaultIM=.*/DefaultIM=keyboard-us/' -e '/Groups\/0\/Items\/1/,/^$/d' \
        "$1/tests/fixtures/fcitx-profile-modernime" > "$profile"
fi
ln -s "$5" "$root/bin/modern-ime-candidate-ui"

"$4" > "$root/service.log" 2>&1 &
service_pid=$!
pids+=("$service_pid")
require_owner org.modernime.Service1 "$service_pid"
fcitx5 -D --disable=all --enable=modernime,dbus,dbusfrontend,xim,keyboard > "$root/fcitx.log" 2>&1 &
pids+=("$!")
require_owner org.fcitx.Fcitx5 "$!"
wait_for '"fcitx_registers_modernime":true' service Diagnostics
wait_for '"fcitx_group_available":true' service Diagnostics
[[ $(service Diagnostics) == *'"profile_contains_modernime":false'* ]]
MODERN_IME_TEST_UI_STATUS=1 "$5" > "$root/candidate.log" 2>&1 &
pids+=("$!")
require_owner org.modernime.UI1 "$!"

"$3" > "$root/settings.log" 2>&1 &
settings_pid=$!
pids+=("$settings_pid")
window=$(timeout 5 xdotool search --sync --onlyvisible --limit 1 --pid "$settings_pid")
xdotool windowfocus --sync "$window"
geometry=$(xdotool getwindowgeometry --shell "$window")
width=$(awk -F= '/^WIDTH=/{print $2}' <<< "$geometry")
height=$(awk -F= '/^HEIGHT=/{print $2}' <<< "$geometry")
read -r screen_width screen_height < <(xdotool getdisplaygeometry)
(( width > 0 && height > 0 && width <= screen_width && height <= screen_height ))

sleep 0.3
if [[ -n ${6:-} ]]; then
    keys alt+1 Tab Tab space
    wait_for modernime fcitx5-remote -n
    wait_for '"method":"keyboard-fr"' service Diagnostics
    cp "$profile" "$root/before-choice"
    keys alt+1 Tab Tab Tab space Escape
    cmp "$root/before-choice" "$profile"
    keys alt+1 Tab Tab Tab space Tab space
    wait_for '"method":"modernime"' service Diagnostics

    "$6" > "$root/editor.log" 2>&1 &
    editor_pid=$!
    pids+=("$editor_pid")
    editor=$(timeout 5 xdotool search --sync --onlyvisible --limit 1 --pid "$editor_pid")
    focus_client "$editor" modern-ime-fcitx-client-smoke
    wait_for keyboard-us fcitx5-remote -n
    keys ctrl+space
    wait_for modernime fcitx5-remote -n
    xdotool type --delay 40 nihao
    wait_for '"preedit":"nihao"' candidate
    keys space F12
    wait "$editor_pid"
    grep -Fxq 'RESULT=你好' "$root/editor.log"

    focus_client "$window" modern-ime-settings
    keys alt+1 Tab Tab Tab space Tab space
    wait_for '"method":"keyboard-fr"' service Diagnostics
    cmp "$root/before-choice" "$profile"
    printf 'Verified local trial, explicit default, new editor and undo.\n'
    exit 0
fi
keys alt+1 Tab Tab Tab space
wait_for '"profile_contains_modernime":true' service Diagnostics
sleep 0.25
wait_for keyboard-us fcitx5-remote -n
keys alt+1 Tab Tab space
wait_for modernime fcitx5-remote -n
xdotool type --delay 45 shijie
wait_for '"preedit":"shijie"' candidate
keys ctrl+l
wait_for '"visible":false' candidate
if [[ ${MODERN_IME_TEST_TRANSLATIONS:-OFF} == ON ]]; then
    for language in en zh; do
        keys alt+l
        if [[ "$language" == en ]]; then
            wait_for '"tech_label":"Tech"' candidate
            badge=Smart
        else
            wait_for '"tech_label":"开发词"' candidate
            badge=智能
        fi
        keys alt+t
        xdotool type --delay 45 keyi
        wait_for '"mode":"'"$badge"'"' candidate
        wait_for '"可以":1' candidate
        keys ctrl+l
        wait_for '"visible":false' candidate
    done
fi
xdotool type --delay 45 nihao
wait_for '"preedit":"nihao"' candidate
keys space
fcitx5-remote -c
wait_for keyboard-us fcitx5-remote -n
keys alt+t
wait_for modernime fcitx5-remote -n
keys ctrl+a ctrl+c
fcitx5-remote -c
save_clipboard_as_phrase typed
wait_for '"output":"你好"' service ListLexemes typed
typed_id=$(service ListLexemes typed | sed -n 's/.*"id":\([0-9]*\).*/\1/p')

keys alt+7 Tab space
save_clipboard_as_phrase diag
wait_for qt_version service ListLexemes diag
report=$(service ListLexemes diag)
diag_id=$(sed -n 's/.*"id":\([0-9]*\).*/\1/p' <<< "$report")
[[ $report == *fcitx_running* && $report != *"$root"* && $report != *service_pid* && $report != *_path* ]]

backup="$XDG_DATA_HOME/modern-ime/lexicon-backup.json"
keys alt+e Escape
[[ ! -e $backup ]]
keys alt+e Tab space
wait_for '"output":"你好"' cat "$backup"
[[ $(stat -c %a "$backup") == 600 ]]
cp "$backup" "$root/verified.json"
[[ $(service DeleteLexeme "$typed_id") == '(true,)' ]]
[[ $(service DeleteLexeme "$diag_id") == '(true,)' ]]
[[ $(service ClearLearned) == '(true,)' ]]
[[ $(service ListLexemes '') == *'"entries":[]'* ]]
keys alt+e Tab space
sleep 0.25
cmp "$backup" "$root/verified.json"
keys alt+i Tab space
wait_for '"output":"你好"' service ListLexemes typed

for letter in a b c d e f g h; do
    service UpsertLexeme "{\"reading\":\"row$letter\",\"output\":\"sample$letter\",\"kind\":\"manual\"}" >/dev/null
done
wait_for '"output":"sampleb"' service ListLexemes rowb
keys alt+3 ctrl+f
xdotool type --delay 20 row
sleep 0.35
keys Tab End Up space Escape space Tab space
wait_for '"entries":[]' service ListLexemes rowb
[[ $(service ListLexemes rowa) == *'"output":"samplea"'* ]]
[[ $(service ListLexemes rowc) == *'"output":"samplec"'* ]]

keys alt+2 Tab Tab Tab Tab Down
wait_for '"digit_policy":"select"' service GetConfig
keys Down
wait_for '"digit_policy":"literal"' service GetConfig
keys Up Up
wait_for '"digit_policy":"smart"' service GetConfig

# Hold the first write until the editor has received a burst of keys and a change to a second control.
keys alt+2 Tab Tab Tab Tab Tab
kill -STOP "$service_pid"
keys Down Down Down Down Up Tab Tab space
kill -CONT "$service_pid"
wait_for '"candidate_count":4' service GetConfig
wait_for '"shift_tap_toggle":false' service GetConfig
keys alt+2 Tab Tab Tab Tab Tab Up Up Up Tab Tab space
wait_for '"candidate_count":7' service GetConfig
wait_for '"shift_tap_toggle":true' service GetConfig
wait_for '"commit_preedit_on_focus_out":false' service GetConfig
keys Tab Tab Tab Tab Tab Tab Tab Tab space
wait_for '"commit_preedit_on_focus_out":true' service GetConfig
keys space
wait_for '"commit_preedit_on_focus_out":false' service GetConfig

config="$XDG_CONFIG_HOME/modern-ime/config.json"
mv "$config" "$config.saved"
mkdir "$config"
keys alt+2 Tab Down
sleep 0.25
[[ $(service GetConfig) == *'"input_mode":"auto"'* ]]
keys alt+2 Tab Tab Tab Tab Tab Tab Tab space
sleep 0.25
[[ $(service GetConfig) == *'"shift_tap_toggle":true'* ]]
rmdir "$config"
mv "$config.saved" "$config"
keys alt+2 Tab Down
wait_for '"input_mode":"chinese"' service GetConfig
keys alt+2 Tab Tab Tab Tab Tab Tab space
wait_for '"shift_tap_toggle":false' service GetConfig

before_conflict=$(service GetConfig)
keys alt+6 Tab Tab Tab Tab Tab Tab Tab Tab Tab Tab Tab space ctrl+Delete
sleep 0.2
[[ $(service GetConfig) == "$before_conflict" ]]
keys Escape alt+6 Tab Tab Tab Tab Tab space Escape space
keys a shift+a space ctrl+shift+f
sleep 0.2
keys ctrl+shift+k
wait_for '"voice_hotkey":"Control+Shift+K"' service GetConfig
keys alt+6 Tab Tab Tab Tab space BackSpace
wait_for '"traditional_toggle_hotkey":""' service GetConfig
keys alt+6 Tab Tab Tab Tab space
wait_for '"traditional_toggle_hotkey":"Control+Shift+F"' service GetConfig

for size in large small; do
    model="wenetspeech-zipformer-$size"
    directory="$XDG_DATA_HOME/modern-ime/models/$model"
    mkdir -p "$directory"
    printf 'test' > "$directory/weights"
    cat > "$directory/model.json" <<EOF
{"format":"modern-ime-model","id":"$model","kind":"transducer","files":{"encoder":"weights","decoder":"weights","joiner":"weights","tokens":"weights"}}
EOF
done
wait_for '"id":"wenetspeech-zipformer-small"' service ListVoiceModels
keys alt+4 Tab Tab space End Return
sleep 0.25
[[ $(service GetConfig) == *'"model_id":"wenetspeech-zipformer-large"'* ]]
keys Tab Return
wait_for '"model_id":"wenetspeech-zipformer-small"' service GetConfig
keys alt+1 alt+4 Tab Tab space Home Return Tab space
wait_for '"model_id":"wenetspeech-zipformer-large"' service GetConfig
keys alt+1 alt+4 shift+Tab space
wait_for '"voice_format_numbers":false' service GetConfig
keys space
wait_for '"voice_format_numbers":true' service GetConfig

# Exercise the practice link without granting access to a host microphone or downloading a runtime.
cat > "$root/bin/pactl" <<'EOF'
#!/bin/sh
case "$1" in
    -f) printf '%s\n' '[{"name":"practice-source","description":"Practice microphone"}]' ;;
    list) printf '1\tpractice-source\tPipeWire\n' ;;
    *) exit 1 ;;
esac
EOF
chmod 0700 "$root/bin/pactl"
runtime="$XDG_DATA_HOME/modern-ime/runtime/sherpa-onnx-v2.0.4/lib"
mkdir -p "$runtime"
for lib in libonnxruntime.so libsherpa-onnx-c-api.so; do printf 'fixture' > "$runtime/$lib"; done
[[ $(service UpdateConfig '{"protocol_version":1,"microphone":"practice-source"}') == '(true,)' ]]
wait_for '"selected_microphone_available":true' service Diagnostics
fcitx5-remote -c
wait_for keyboard-us fcitx5-remote -n
keys alt+1
sleep 0.35
keys alt+4 Tab Return
wait_for modernime fcitx5-remote -n
keys ctrl+l
xdotool type --delay 45 zaijian
wait_for '"preedit":"zaijian"' candidate
keys Escape
[[ $(service UpdateConfig '{"protocol_version":1,"microphone":""}') == '(true,)' ]]

if grep -q 'qrc:/qml/' "$root/settings.log"; then exit 1; fi
printf 'Verified scaled settings, first use, trial typing, dictionary keyboard navigation, redaction, backup, failed-save recovery, shortcut capture, voice model selection and number formatting.\n'
