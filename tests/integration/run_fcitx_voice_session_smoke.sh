#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 4 ]]; then
  printf 'usage: %s SOURCE_DIR ENGINE_LIBRARY FIXTURE_EXECUTABLE CANDIDATE_UI_EXECUTABLE\n' "$0" >&2
  exit 64
fi

# Symbolic F8 can make xdotool synthesize Alt+F8 on newer XKB keymaps.
# Resolve the physical F8 in this private X server and keep Ctrl explicit.
f8_keycode=$(xkbcomp -w 0 -xkb "$DISPLAY" - | awk '$1 == "<FK08>" && $2 == "=" {sub(/;$/, "", $3); print $3}')
if [[ ! $f8_keycode =~ ^[0-9]+$ ]]; then
  printf 'Could not locate F8 in the X11 keymap.\n' >&2
  exit 1
fi

source_dir=$1
engine_library=${2%.so}
fixture_executable=$3
candidate_ui_executable=$4
smoke_root=$(mktemp -d)
fixture_pid=
fcitx_pid=
candidate_ui_pid=

cleanup() {
  local status=$?
  if (( status != 0 )); then
    fixture_call Status >&2 || true
    candidate_status >&2 || true
    for log in fixture fcitx candidate-ui; do
      if [[ -f $smoke_root/$log.log ]]; then cat "$smoke_root/$log.log" >&2; fi
    done
  fi
  for pid in "$fixture_pid" "$fcitx_pid" "$candidate_ui_pid"; do
    if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
  done
  for pid in "$fixture_pid" "$fcitx_pid" "$candidate_ui_pid"; do
    if [[ -n $pid ]]; then wait "$pid" 2>/dev/null || true; fi
  done
  rm -rf "$smoke_root"
}

fixture_call() {
  local method=$1
  shift
  gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
    --method "org.modernime.Service1.$method" "$@"
}

fixture_has() {
  local status
  status=$(fixture_call Status 2>/dev/null) && [[ $status == *"$1"* ]]
}

candidate_has() {
  local status
  status=$(candidate_status 2>/dev/null) && [[ $status == *"$1"* ]]
}

candidate_status() {
  gdbus call --session --dest org.modernime.UI1 --object-path /org/modernime/UI1 --method org.modernime.UI1.Status
}

finish_request() {
  local reply
  reply=$(fixture_call "$@")
  if [[ $reply != '(true,)' ]]; then
    printf 'Fixture control %s failed with %s\n' "$1" "$reply" >&2
    return 1
  fi
}

wait_for() {
  local description=$1
  local attempts=${VOICE_SMOKE_ATTEMPTS:-50}
  local attempt
  shift
  for ((attempt = 0; attempt < attempts; ++attempt)); do
    if "$@"; then return 0; fi
    sleep 0.04
  done
  printf 'Timed out waiting for %s\n' "$description" >&2
  return 1
}

activate_modernime() {
  fcitx5-remote -o 2>/dev/null || true
  fcitx5-remote -s modernime 2>/dev/null || true
  [[ $(fcitx5-remote -n 2>/dev/null) == modernime ]]
}

fcitx_ready() {
  gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.NameHasOwner org.fcitx.Fcitx5 2>/dev/null | grep -q true
}

fcitx_controller() {
  local method=$1
  shift
  gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
    --method "org.fcitx.Fcitx.Controller1.$method" "$@"
}

release_phrase() {
  local start=$1
  xdotool keydown "$f8_keycode"
  wait_for "voice start $start" fixture_has "\"starts\":$start"
  finish_request CompleteStart "$start"
  fcitx_controller CurrentInputMethod >/dev/null
  xdotool keyup "$f8_keycode"
}

set_voice_trigger() {
  printf '{"protocol_version":1,"microphone":"synthetic-test","voice_trigger":"%s","voice_hotkey":"%s","candidate_ui_mode":"%s"%s}\n' \
    "$1" "${2:-F8}" "${3:-auto}" "${4:-}" > "$XDG_CONFIG_HOME/modern-ime/config.json"
  fcitx_controller ReloadAddonConfig modernime >/dev/null
}

trap cleanup EXIT
mkdir -p "$smoke_root/config/fcitx5" "$smoke_root/config/modern-ime" "$smoke_root/data/fcitx5/addon" \
  "$smoke_root/data/fcitx5/inputmethod" "$smoke_root/state" "$smoke_root/cache" "$smoke_root/bin"
install -d -m 0700 "$smoke_root/runtime"
install -m 0644 "$source_dir/tests/fixtures/fcitx-profile-modernime" "$smoke_root/config/fcitx5/profile"
sed "s|^Library=.*|Library=$engine_library|" "$source_dir/data/fcitx5/modernime.conf" > "$smoke_root/data/fcitx5/addon/modernime.conf"
install -m 0644 "$source_dir/data/fcitx5/modernime-inputmethod.conf" "$smoke_root/data/fcitx5/inputmethod/modernime.conf"
ln -s "$candidate_ui_executable" "$smoke_root/bin/modern-ime-candidate-ui"

export MODERN_IME_TEST_UI_STATUS=1
export HOME="$smoke_root"
export XDG_SESSION_TYPE=x11
unset WAYLAND_DISPLAY SESSION_MANAGER QT_IM_MODULES
export XDG_CONFIG_HOME="$smoke_root/config"
export XDG_DATA_HOME="$smoke_root/data"
export XDG_STATE_HOME="$smoke_root/state"
export XDG_CACHE_HOME="$smoke_root/cache"
export XDG_RUNTIME_DIR="$smoke_root/runtime"
export XDG_DATA_DIRS="$smoke_root/data:/usr/share"
export QT_IM_MODULE=fcitx
export QT_QPA_PLATFORM=xcb
export XMODIFIERS=@im=fcitx
export PATH="$smoke_root/bin:$PATH"

fcitx5 -D --disable=all --enable=modernime,dbus,dbusfrontend,xim,keyboard >"$smoke_root/fcitx.log" 2>&1 &
fcitx_pid=$!
wait_for 'private Fcitx controller' fcitx_ready
set_voice_trigger push_to_talk
"$fixture_executable" >"$smoke_root/fixture.log" 2>&1 &
fixture_pid=$!
wait_for 'voice fixture' fixture_has '"starts":0'
"$candidate_ui_executable" >"$smoke_root/candidate-ui.log" 2>&1 &
candidate_ui_pid=$!
wait_for 'private candidate UI' candidate_has '"visible":false'

first_window=$(xdotool search --sync --onlyvisible --name '^Modern IME voice smoke A$' | head -1)
second_window=$(xdotool search --sync --onlyvisible --name '^Modern IME voice smoke B$' | head -1)
xdotool windowfocus --sync "$first_window"
wait_for 'first Qt window focus' fixture_has '"activeWindow":"Modern IME voice smoke A"'
wait_for 'Modern IME in the first input context' activate_modernime

xdotool keydown "$f8_keycode"
wait_for 'pending first voice start' fixture_has '"starts":1'
xdotool keyup "$f8_keycode"
xdotool key ctrl+slash
wait_for 'application shortcut while StartVoice is pending' fixture_has '"firstShortcuts":1'
# Let the debounced release reach the engine while the fake StartVoice is still pending.
sleep 0.25
finish_request CompleteStart 1
wait_for 'StopVoice after a quick F8 release' fixture_has '"stops":1'
xdotool key ctrl+slash
wait_for 'application shortcut while StopVoice is pending' fixture_has '"firstShortcuts":2'
xdotool key "$f8_keycode"
fcitx_controller CurrentInputMethod >/dev/null
fixture_has '"starts":1'
fixture_has '"cancels":0'
finish_request CompleteStop 1 '语音测试'
wait_for 'first voice transcript' fixture_has '"firstText":"语音测试"'

sleep 0.2
fixture_has '"starts":1'
xdotool key "$f8_keycode"
wait_for 'pending second voice start' fixture_has '"starts":2'
sleep 0.25
xdotool type --delay 10 nihao
wait_for 'first composition after a pending start' candidate_has '"preedit":"nihao"'
finish_request CompleteStart 2
finish_request PublishResult 2 '过期开始'
xdotool key "$f8_keycode"
wait_for 'dictation blocked by uncommitted typing' candidate_has '"mode":"选词后听写"'
candidate_has '"preedit":"nihao"'
fixture_has '"starts":2'
xdotool key space
wait_for 'first composition preserved after a stale start' fixture_has '"firstText":"语音测试你好"'
fixture_has '"stops":1'

set_voice_trigger toggle F8 native
xdotool key "$f8_keycode"
wait_for 'pending toggle voice start' fixture_has '"starts":3'
fixture_has '"nativeStarts":1'
finish_request CompleteStart 3
xdotool key "$f8_keycode"
wait_for 'pending toggle voice stop' fixture_has '"stops":2'
transcript='手动语音完整保留超过原生面板预览宽度的内容再提交到当前输入框'
xdotool key Return
finish_request CompleteStop 2 "$transcript"
fcitx_controller CurrentInputMethod >/dev/null
fixture_has '"firstText":"语音测试你好"'
xdotool key "$f8_keycode"
fcitx_controller CurrentInputMethod >/dev/null
fixture_has '"starts":3'
xdotool key Page_Up Page_Down Page_Down Page_Up
fcitx_controller CurrentInputMethod >/dev/null
fixture_has '"firstPages":0'
xdotool key Return
wait_for 'manual transcript after Enter' fixture_has "\"firstText\":\"语音测试你好${transcript}\""
fixture_has '"firstReturns":0'

xdotool key Page_Down
wait_for 'page key released to the editor' fixture_has '"firstPages":1'

set_voice_trigger push_to_talk Control+F8
xdotool keydown Control_L keydown "$f8_keycode"
wait_for 'pending voice start with Ctrl+F8' fixture_has '"starts":4'
finish_request CompleteStart 4
xdotool keyup Control_L keyup "$f8_keycode"
wait_for 'voice stop after releasing Ctrl before F8' fixture_has '"stops":3'
finish_request AcknowledgeStop 3
xdotool key Return
xdotool key ctrl+slash
wait_for 'shortcut while waiting for a voice transcript' fixture_has '"firstShortcuts":3'
fixture_has '"firstReturns":0'
VOICE_SMOKE_ATTEMPTS=175 wait_for 'cancellation when no final voice result arrives' fixture_has '"cancels":2'
xdotool key Return
wait_for 'forwarded Enter after the voice result timeout' fixture_has '"firstReturns":1'
fixture_has "\"firstText\":\"语音测试你好${transcript}\""

set_voice_trigger toggle F8 native
xdotool key "$f8_keycode"
wait_for 'toggle session before Escape' fixture_has '"starts":5'
fixture_has '"nativeStarts":2'
finish_request CompleteStart 5
xdotool key Escape
wait_for 'cancellation with Escape' fixture_has '"cancels":3'
finish_request PublishResult 5 '取消后的结果'
xdotool key Return
wait_for 'forwarded Enter after Escape' fixture_has '"firstReturns":2'
fixture_has "\"firstText\":\"语音测试你好${transcript}\""

xdotool key "$f8_keycode"
wait_for 'toggle session before service restart' fixture_has '"starts":6'
finish_request CompleteStart 6
finish_request RestartService
xdotool key Return
wait_for 'forwarded Enter after service restart' fixture_has '"firstReturns":3'
xdotool key "$f8_keycode"
wait_for 'fresh session after service restart' fixture_has '"starts":7'
finish_request CompleteStart 7
xdotool key "$f8_keycode"
wait_for 'stop in the restarted service' fixture_has '"stops":4'
finish_request CompleteStop 4 '恢复输入'
xdotool key Return
wait_for 'review after service restart' fixture_has "\"firstText\":\"语音测试你好${transcript}恢复输入\""

set_voice_trigger push_to_talk F8 native
xdotool keydown "$f8_keycode"
wait_for 'pending voice start before the focus switch' fixture_has '"starts":8'
finish_request CompleteStart 8
# Hold through the initial X11 repeat interval and several subsequent repeats.
sleep 1
fixture_has '"starts":8'
fixture_has '"stops":4'
xdotool keyup "$f8_keycode"
wait_for 'pending voice stop before the focus switch' fixture_has '"stops":5'
xdotool keydown "$f8_keycode"
xdotool windowfocus --sync "$second_window"
xdotool keyup "$f8_keycode"
wait_for 'second Qt window focus' fixture_has '"activeWindow":"Modern IME voice smoke B"'
wait_for 'cancellation in the old focus' fixture_has '"cancels":4'
xdotool key ctrl+slash
wait_for 'second window shortcut while the old stop is pending' fixture_has '"secondShortcuts":1'
finish_request CompleteStop 5 '过期结束'
fcitx_controller CurrentInputMethod >/dev/null
xdotool key ctrl+slash
wait_for 'second window shortcut after a stale stop' fixture_has '"secondShortcuts":2'
fixture_has '"secondText":""'
fixture_has "\"firstText\":\"语音测试你好${transcript}恢复输入\""
fixture_has '"starts":8'

xdotool windowfocus --sync "$first_window"
wait_for 'first Qt window focus restored' fixture_has '"activeWindow":"Modern IME voice smoke A"'
wait_for 'Modern IME on return' activate_modernime
entered="语音测试你好${transcript}恢复输入"
xdotool key "$f8_keycode"
wait_for 'first phrase on return' fixture_has '"starts":9'
finish_request CompleteStart 9
wait_for 'processing the first phrase' fixture_has '"stops":6'
xdotool keydown "$f8_keycode"
fcitx_controller CurrentInputMethod >/dev/null
fixture_has '"starts":9'
finish_request CompleteStop 6 '第一句。'
wait_for 'first phrase before the next recording' fixture_has "\"firstText\":\"${entered}第一句。\""
wait_for 'next recording while the key remains down' fixture_has '"starts":10'
finish_request CompleteStart 10
xdotool keyup "$f8_keycode"
wait_for 'processing the second phrase' fixture_has '"stops":7'
finish_request CompleteStop 7 '第二句。'
wait_for 'consecutive phrases' fixture_has "\"firstText\":\"${entered}第一句。第二句。\""

entered+="第一句。第二句。"
set_voice_trigger push_to_talk
release_phrase 11
xdotool type --delay 10 ni
wait_for 'stop while resuming Pinyin' fixture_has '"stops":8'
wait_for 'Pinyin without waiting for recognition' candidate_has '"preedit":"ni"'
finish_request CompleteStop 8 '第三句。'
entered+="第三句。"
wait_for 'speech during composition' fixture_has "\"firstText\":\"$entered\""
wait_for 'same composition after speech' candidate_has '"preedit":"ni"'
xdotool type --delay 10 hao
xdotool key space
entered+="你好"
wait_for 'uninterrupted Pinyin' fixture_has "\"firstText\":\"$entered\""

set_voice_trigger push_to_talk F8 native
release_phrase 12
wait_for 'recognition before selection' fixture_has '"stops":9'
xdotool type --delay 10 nihao
xdotool key space
fcitx_controller CurrentInputMethod >/dev/null
fixture_has "\"firstText\":\"$entered\""
finish_request CompleteStop 9 '第四句。'
entered+="第四句。你好"
wait_for 'speech before a fully selected word' fixture_has "\"firstText\":\"$entered\""

release_phrase 13
wait_for 'recognition before service loss' fixture_has '"stops":10'
xdotool type --delay 10 nihao
xdotool key space
fcitx_controller CurrentInputMethod >/dev/null
finish_request RestartService
entered+="你好"
wait_for 'keep a selected word on service loss' fixture_has "\"firstText\":\"$entered\""
finish_request CompleteStop 10 '丢失连接'
fcitx_controller CurrentInputMethod >/dev/null
fixture_has "\"firstText\":\"$entered\""
fixture_has '"cancels":4'

release_phrase 14
wait_for 'recognition before editing a selection' fixture_has '"stops":11'
xdotool type --delay 10 nihao
xdotool key space BackSpace 2 space Left
fcitx_controller CurrentInputMethod >/dev/null
fixture_has "\"firstText\":\"$entered\""
finish_request CompleteStop 11 '第五句。'
entered+="第五句。你2 "
wait_for 'edit only the pending selection' fixture_has "\"firstText\":\"$entered\""

release_phrase 15
wait_for 'recognition on a focus change' fixture_has '"stops":12'
xdotool type --delay 10 nihao
xdotool key space
xdotool windowfocus --sync "$second_window"
wait_for 'discarding pending text on blur' fixture_has '"cancels":5'
finish_request CompleteStop 12 '不要跨窗口提交'
xdotool key ctrl+slash
wait_for 'application still responds' fixture_has '"secondShortcuts":3'
fixture_has '"secondText":""'
fixture_has "\"firstText\":\"$entered\""

xdotool windowfocus --sync "$first_window"
wait_for 'first editor for manual review' fixture_has '"activeWindow":"Modern IME voice smoke A"'
wait_for 'reactivating the input method' activate_modernime
set_voice_trigger toggle
xdotool key "$f8_keycode"
wait_for 'long dictation in the custom panel' fixture_has '"starts":16'
finish_request CompleteStart 16
xdotool key "$f8_keycode"
wait_for 'waiting for a long phrase' fixture_has '"stops":13'
long_phrase="$transcript$transcript$transcript"
finish_request CompleteStop 13 "$long_phrase"
wait_for 'first review page' candidate_has '"voice_review_page":1'
xdotool key Page_Up Page_Down Page_Down
wait_for 'last review page' candidate_has '"voice_review_page":2'
xdotool key Page_Up
wait_for 'returning to the opening' candidate_has '"voice_review_page":1'
xdotool key Page_Down Return
entered+="$long_phrase"
wait_for 'one complete transcript from the last page' fixture_has "\"firstText\":\"$entered\""
wait_for 'review hidden on confirmation' candidate_has '"visible":false'
fixture_has '"firstPages":1'

hold_review=',"voice_hold_auto_commit":false,"next_page_hotkey":"Control+Page_Down"'
set_voice_trigger push_to_talk F8 auto "$hold_review"
release_phrase 17
wait_for 'manual release before the result' fixture_has '"stops":14'
xdotool key Return
set_voice_trigger push_to_talk F8 auto
finish_request CompleteStop 14 "$long_phrase"
wait_for 'preserving the original review choice' candidate_has '"voice_review_page":1'
xdotool key "$f8_keycode"
fcitx_controller CurrentInputMethod >/dev/null
fixture_has '"starts":17'
fixture_has "\"firstText\":\"$entered\""
xdotool key Escape
wait_for 'cancel without inserting' candidate_has '"visible":false'
fixture_has "\"firstText\":\"$entered\""

set_voice_trigger push_to_talk F8 auto "$hold_review"
release_phrase 18
wait_for 'second manual release' fixture_has '"stops":15'
finish_request CompleteStop 15 "$long_phrase"
wait_for 'starting at the first page' candidate_has '"voice_review_page":1'
xdotool key ctrl+Page_Down
wait_for 'configured review shortcut' candidate_has '"voice_review_page":2'
xdotool key Return
entered+="$long_phrase"
wait_for 'confirmed hold-to-talk text' fixture_has "\"firstText\":\"$entered\""
fixture_has '"firstPages":1'

set_voice_trigger toggle F8 native ',"voice_auto_commit":true,"voice_hold_auto_commit":false'
xdotool key "$f8_keycode"
wait_for 'automatic toggle start' fixture_has '"starts":19'
finish_request CompleteStart 19
xdotool key "$f8_keycode"
wait_for 'automatic toggle stop' fixture_has '"stops":16'
finish_request CompleteStop 16 "按键切换"
entered+="按键切换"
wait_for 'independent toggle preference' fixture_has "\"firstText\":\"$entered\""

printf 'Fcitx voice responsiveness, cancellation, service recovery and stale-session isolation verified.\n'
