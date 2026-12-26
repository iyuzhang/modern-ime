#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 5 ]]; then
  printf 'usage: %s SOURCE_DIR ENGINE_LIBRARY CLIENT_EXECUTABLE CANDIDATE_UI_EXECUTABLE SERVICE_EXECUTABLE\n' "$0" >&2
  exit 64
fi

source_dir=$1
engine_library=${2%.so}
client_executable=$3
candidate_ui_executable=$4
service_executable=$5
smoke_root=$(mktemp -d)
fcitx_pid=
client_pid=
candidate_ui_pid=
service_pid=
cleanup() {
  for pid in "$client_pid" "$candidate_ui_pid" "$fcitx_pid" "$service_pid"; do
    if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || true; fi
  done
  for pid in "$client_pid" "$candidate_ui_pid" "$fcitx_pid" "$service_pid"; do
    if [[ -n $pid ]]; then wait "$pid" 2>/dev/null || true; fi
  done
  rm -rf "$smoke_root"
}
trap cleanup EXIT

mkdir -p "$smoke_root/config/fcitx5" "$smoke_root/data/fcitx5/addon" \
  "$smoke_root/data/fcitx5/inputmethod" "$smoke_root/state" "$smoke_root/bin" "$smoke_root/cache"
install -d -m 0700 "$smoke_root/runtime"
install -m 0644 "$source_dir/tests/fixtures/fcitx-profile-modernime" \
  "$smoke_root/config/fcitx5/profile"
sed "s|^Library=.*|Library=$engine_library|" \
  "$source_dir/data/fcitx5/modernime.conf" > "$smoke_root/data/fcitx5/addon/modernime.conf"
install -m 0644 "$source_dir/data/fcitx5/modernime-inputmethod.conf" \
  "$smoke_root/data/fcitx5/inputmethod/modernime.conf"
ln -s "$candidate_ui_executable" "$smoke_root/bin/modern-ime-candidate-ui"

export HOME="$smoke_root"
export MODERN_IME_TEST_UI_STATUS=1
export XDG_SESSION_TYPE=x11
unset WAYLAND_DISPLAY SESSION_MANAGER QT_IM_MODULES
export XDG_CONFIG_HOME="$smoke_root/config"
export XDG_DATA_HOME="$smoke_root/data"
export XDG_STATE_HOME="$smoke_root/state"
export XDG_RUNTIME_DIR="$smoke_root/runtime"
export XDG_CACHE_HOME="$smoke_root/cache"
export XDG_DATA_DIRS="$smoke_root/data:/usr/share"
export QT_IM_MODULE=fcitx QT_QPA_PLATFORM=xcb
export XMODIFIERS=@im=fcitx
export PATH="$smoke_root/bin:$PATH"

"$service_executable" >"$smoke_root/service.log" 2>&1 &
service_pid=$!
service_ready=
for _ in $(seq 1 30); do
  if gdbus call --session --dest org.freedesktop.DBus \
      --object-path /org/freedesktop/DBus \
      --method org.freedesktop.DBus.NameHasOwner org.modernime.Service1 \
      2>/dev/null | grep -q true; then
    service_ready=1
    break
  fi
  sleep 0.1
done
if [[ -z $service_ready ]]; then
  printf 'Modern IME service did not acquire its private D-Bus name.\n' >&2
  cat "$smoke_root/service.log" >&2
  exit 5
fi

service_call() {
  local method=$1
  shift
  gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
    --method "org.modernime.Service1.$method" "$@"
}
config_file="$smoke_root/config/modern-ime/config.json"
initial_config=$(service_call GetConfig)
mv "$config_file" "$config_file.saved"
mkdir "$config_file"
failed_config=$(service_call UpdateConfig '{"protocol_version":1,"input_mode":"english"}')
if [[ $failed_config != '(false,)' || $(service_call GetConfig) != "$initial_config" ]]; then
  printf 'A failed config write changed the live settings.\n' >&2
  exit 13
fi
rmdir "$config_file"
mv "$config_file.saved" "$config_file"

for token in ok pr key; do
  for _ in 1 2 3; do
    if [[ $(service_call RecordInputPreference "$token" '' true) != '(true,)' ]]; then
      printf 'Could not record a literal preference for %s.\n' "$token" >&2
      exit 17
    fi
  done
done

fcitx5 -D --disable=all --enable=modernime,dbus,dbusfrontend,xim,keyboard \
  >"$smoke_root/fcitx.log" 2>&1 &
fcitx_pid=$!
sleep 1
"$candidate_ui_executable" >"$smoke_root/candidate-ui.log" 2>&1 &
candidate_ui_pid=$!
sleep 0.2
"$client_executable" >"$smoke_root/client.log" 2>&1 &
client_pid=$!

window_id=
for _ in $(seq 1 30); do
  window_id=$(xdotool search --name 'Modern IME Fcitx smoke' 2>/dev/null | head -1 || true)
  if [[ -n $window_id ]]; then break; fi
  sleep 0.1
done
if [[ -z $window_id ]]; then
  printf 'Qt smoke client did not create its window.\n' >&2
  cat "$smoke_root/client.log" >&2
  exit 2
fi

xdotool windowfocus --sync "$window_id"
sleep 1
active_input_method=
for _ in $(seq 1 20); do
  fcitx5-remote -o || true
  fcitx5-remote -s modernime || true
  active_input_method=$(fcitx5-remote -n 2>/dev/null || true)
  if [[ $active_input_method == modernime ]]; then break; fi
  sleep 0.1
done
if [[ $active_input_method != modernime ]]; then
  printf 'Modern IME did not become active in the private Fcitx session.\n' >&2
  cat "$smoke_root/fcitx.log" >&2
  exit 4
fi

# Let the asynchronous Qt client acknowledge each burst before queueing more events.
# This keeps key and focus requests below the session bus pending-reply limit.
await_editor() {
  local text=$1 title
  for _ in {1..80}; do
    title=$(xdotool getwindowname "$window_id")
    if [[ $title == "Modern IME Fcitx smoke ${#text}" ]]; then return; fi
    sleep 0.02
  done
  printf 'Expected a committed length of %d after %s. Last title was %s.\n' "${#text}" "$text" "$title" >&2
  xdotool key --window "$window_id" F12 || true
  wait "$client_pid" || true
  client_pid=
  cat "$smoke_root/client.log" >&2
  exit 20
}

assert_candidate_status() {
  local expected=$1 status=
  for _ in $(seq 1 30); do
    status=$(gdbus call --session --dest org.modernime.UI1 --object-path /org/modernime/UI1 \
      --method org.modernime.UI1.Status 2>/dev/null || true)
    if [[ $status == *"$expected"* ]]; then return; fi
    sleep 0.02
  done
  printf 'Candidate UI did not show %s. Last snapshot: %s\n' "$expected" "$status" >&2
  exit 14
}

select_candidate_word() {
  local word=$1 status pattern
  pattern="\"$word\":([1-9])"
  status=$(gdbus call --session --dest org.modernime.UI1 --object-path /org/modernime/UI1 \
    --method org.modernime.UI1.Status)
  if [[ ! $status =~ $pattern ]]; then
    printf 'Expected candidate %s on the first page, got %s\n' "$word" "$status" >&2
    exit 21
  fi
  xdotool key --window "$window_id" "${BASH_REMATCH[1]}"
}

move_to_candidate_popup() {
  local x_offset=$1 y_offset=$2 status popup geometry previous='' target pointer mouse_x mouse_y
  local scale popup_x popup_y popup_width popup_height
  # The D-Bus model can precede the X11 resize. Wait for the actual surface
  # to settle and check the target before the test sends a single mouse press.
  for _ in $(seq 1 30); do
    status=$(gdbus call --session --dest org.modernime.UI1 --object-path /org/modernime/UI1 \
      --method org.modernime.UI1.Status)
    popup=$(xdotool search --onlyvisible --limit 1 --pid "$candidate_ui_pid" 2>/dev/null || true)
    geometry=$(xdotool getwindowgeometry --shell "$popup" 2>/dev/null || true)
    if [[ -n $geometry && $geometry == "$previous" ]]; then
      popup_x=$(sed -nE 's/.*"x":(-?[0-9]+).*/\1/p' <<<"$status")
      popup_y=$(sed -nE 's/.*"y":(-?[0-9]+).*/\1/p' <<<"$status")
      popup_width=$(sed -nE 's/.*"window_width":([0-9]+).*/\1/p' <<<"$status")
      popup_height=$(sed -nE 's/.*"window_height":([0-9]+).*/\1/p' <<<"$status")
      scale=$(sed -nE 's/.*"device_pixel_ratio":([0-9.]+).*/\1/p' <<<"$status")
      target=$(awk -F= -v x="$popup_x" -v y="$popup_y" -v w="$popup_width" -v h="$popup_height" -v scale="$scale" \
        -v dx="$x_offset" -v dy="$y_offset" '
        { window[$1] = $2 }
        function matches(actual, expected) { return (actual - expected * scale)^2 <= 1 }
        END {
          if (scale > 0 && matches(window["X"], x) && matches(window["Y"], y) &&
              matches(window["WIDTH"], w) && matches(window["HEIGHT"], h))
            printf "%.0f %.0f\n", (x + dx + (dx < 0 ? w : 0)) * scale, (y + dy) * scale
        }' <<<"$geometry")
      if [[ -n $target ]]; then
        read -r mouse_x mouse_y <<<"$target"
        xdotool mousemove "$mouse_x" "$mouse_y"
        pointer=$(xdotool getmouselocation --shell)
        if grep -Fxq "WINDOW=$popup" <<<"$pointer" && grep -Fxq "X=$mouse_x" <<<"$pointer" &&
           grep -Fxq "Y=$mouse_y" <<<"$pointer"; then
          return
        fi
      fi
    fi
    previous=$geometry
    sleep 0.02
  done
  printf 'Candidate popup not ready for mouse input.\n%s\n%s\n%s\n' "$status" "$geometry" "${pointer:-}" >&2
  exit 18
}

click_candidate_popup() {
  move_to_candidate_popup "$@"
  xdotool click 1
  if [[ $(xdotool getwindowfocus) != "$window_id" ]]; then
    printf 'Clicking the candidate popup moved focus away from the input client.\n' >&2
    exit 18
  fi
}

xdotool type --window "$window_id" --delay 10 nihaoshijie
xdotool key --window "$window_id" ctrl+Left ctrl+Left
assert_candidate_status '"display_preedit":"nihao▏shijie"'
select_candidate_word 你好
assert_candidate_status '"preedit":"你好shijie"'
xdotool key --window "$window_id" Escape
assert_candidate_status '"visible":false'

xdotool type --window "$window_id" --delay 10 miaokongchumoban
assert_candidate_status '"preedit":"miaokongchumoban"'
click_candidate_popup -26 25
assert_candidate_status '"page":2'
click_candidate_popup -80 25
assert_candidate_status '"page":1'
move_to_candidate_popup -26 25
xdotool mousedown 1 sleep 0.05 key --window "$window_id" Page_Down
assert_candidate_status '"page":2'
move_to_candidate_popup -26 25
xdotool mouseup 1 sleep 0.1 key --window "$window_id" Page_Up
assert_candidate_status '"page":1'
select_candidate_word 妙
assert_candidate_status '"preedit":"妙kongchumoban"'
xdotool key --window "$window_id" --repeat 12 --delay 2 BackSpace
assert_candidate_status '"preedit":"妙"'
xdotool key --window "$window_id" BackSpace
assert_candidate_status '"preedit":"miao"'
xdotool key --window "$window_id" Escape

xdotool type --window "$window_id" --delay 10 miaokongchumoban
assert_candidate_status '"preedit":"miaokongchumoban"'
select_candidate_word 妙
xdotool key --window "$window_id" --repeat 12 --delay 2 BackSpace
xdotool type --window "$window_id" --delay 10 nihao
assert_candidate_status '"preedit":"妙nihao"'
# Reproduce a stale X11 surface after a burst of edits. The current composition
# must recover its full hit area without waiting for another keystroke.
move_to_candidate_popup 33 60
popup=$(xdotool search --onlyvisible --limit 1 --pid "$candidate_ui_pid")
xdotool windowsize "$popup" 300 76
click_candidate_popup 33 60
assert_candidate_status '"visible":false'

xdotool type --window "$window_id" --delay 10 miaokongchumoban
assert_candidate_status '"preedit":"miaokongchumoban"'
select_candidate_word 妙
assert_candidate_status '"preedit":"妙kongchumoban"'
select_candidate_word 控触摸板

# The segmented commit must also learn the complete reading/output pair and
# refresh the running engine. Wait until the asynchronous D-Bus write is
# observable before checking that the same running engine uses it.
learned_entries=
for _ in $(seq 1 30); do
  learned_entries=$(gdbus call --session \
    --dest org.modernime.Service1 \
    --object-path /org/modernime/Service1 \
    --method org.modernime.Service1.ListLexemes miaokongchumoban 2>/dev/null || true)
  if [[ $learned_entries == *'妙控触摸板'* ]]; then break; fi
  sleep 0.1
done
if [[ $learned_entries != *'妙控触摸板'* ]]; then
  printf 'The complete composed sentence was not persisted: %s\n' "$learned_entries" >&2
  exit 6
fi
sleep 0.2
xdotool type --window "$window_id" --delay 10 miaokongchumoban
xdotool key --window "$window_id" space

confirmed='妙你好妙控触摸板妙控触摸板'
await_editor "$confirmed"

# Pure-lowercase developer tokens rank literal first without mid-word auto-commit
# so prefixes like ll->llm, tr->true, or stat->status never truncate. Space commits
# the literal token with a trailing space. Structural code tokens (uppercase, digits,
# code punctuation) auto-commit immediately and pass the remainder of the token through.
xdotool type --window "$window_id" --delay 10 git
assert_candidate_status '"preedit":"git"'
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 status
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 ls
xdotool key --window "$window_id" comma
xdotool key --window "$window_id" space
confirmed+=" git status ls, "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 ll
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 llm
assert_candidate_status '"preedit":"llm"'
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 true
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 React
assert_candidate_status '"visible":false'
assert_candidate_status '"preedit":""'
xdotool key --window "$window_id" space
confirmed+="ll llm true React "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 'std::vector'
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 main
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 make
xdotool key --window "$window_id" 1
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 sha256
xdotool key --window "$window_id" space
confirmed+="std::vector main make sha256 "
await_editor "$confirmed"
# A learned one-letter raw preference must not submit the first letter of
# a longer pinyin word and pass the rest through as English.
for _ in 1 2; do
  gdbus call --session \
    --dest org.modernime.Service1 \
    --object-path /org/modernime/Service1 \
    --method org.modernime.Service1.RecordInputPreference n '' true >/dev/null
done
sleep 0.2
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" space
# Longer developer words sharing a shorter command prefix stay intact.
xdotool type --window "$window_id" --delay 10 gitlab
xdotool key --window "$window_id" space
# A typed separator between an English word and pinyin remains present.
xdotool type --window "$window_id" --delay 10 agent
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space
confirmed+="你好 gitlab agent 你好 "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 '/usr/local/bin'
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 -- '--help'
xdotool key --window "$window_id" space
confirmed+="/usr/local/bin --help "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 '/tmp'
xdotool key --window "$window_id" ctrl+c
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" period
xdotool type --window "$window_id" --delay 10 git
assert_candidate_status '"preedit":"git"'
xdotool key --window "$window_id" Return
assert_candidate_status '"preedit":""'
xdotool key --window "$window_id" Return
text_after_git="${confirmed}/tmp 你好。git"

for token in ok pr; do
  xdotool key --window "$window_id" space
  xdotool type --window "$window_id" --delay 10 "$token"
  assert_candidate_status "\"preedit\":\"$token\""
  xdotool key --window "$window_id" Return
  assert_candidate_status '"preedit":""'
done
xdotool key --window "$window_id" Return space

# Neither a normal Control shortcut nor a short Control press may toggle mode.
xdotool key --window "$window_id" ctrl+c
xdotool key --window "$window_id" Control_L
xdotool type --window "$window_id" --delay 10 React
assert_candidate_status '"visible":false'
xdotool key --window "$window_id" space
# Only the configured full shortcut disables automatic literal decisions.
xdotool key --window "$window_id" ctrl+alt+space
xdotool type --window "$window_id" --delay 10 React
assert_candidate_status '"visible":true'
assert_candidate_status '"preedit":"React"'
xdotool key --window "$window_id" Escape
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" space
xdotool key --window "$window_id" ctrl+alt+space
xdotool type --window "$window_id" --delay 10 git
xdotool key --window "$window_id" space

confirmed="$text_after_git ok pr React 你好 git "
await_editor "$confirmed"
xdotool key --window "$window_id" ctrl+slash
xdotool type --window "$window_id" --delay 10 shang
assert_candidate_status '"preedit":"shang"'
xdotool key --window "$window_id" ctrl+slash
assert_candidate_status '"preedit":"shang"'
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 shao
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 '(nihao'
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 gitgui
xdotool key --window "$window_id" space
confirmed+="上少（你好 gitgui "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 key
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 keyi
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space

# Verify smart decimal point, digit-followed Chinese without needing Space,
# BackSpace exiting literal passthrough, "=" / "-" paging, "[" / "]" character selection,
# v-mode arithmetic, and Ctrl+. punctuation toggle in the live Fcitx session.
xdotool type --window "$window_id" --delay 10 '3.14'
xdotool key --window "$window_id" space
confirmed+="key 可以 3.14 "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 '3nian'
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 '1.nihao'
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space
confirmed+="3 年 1.你好 "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 React
xdotool key --window "$window_id" --repeat 5 --delay 5 BackSpace
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 '/nihao'
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space
confirmed+="你好/你好 "
await_editor "$confirmed"
xdotool type --window "$window_id" --delay 10 miaokongchumoban
assert_candidate_status '"preedit":"miaokongchumoban"'
xdotool key --window "$window_id" equal
assert_candidate_status '"page":2'
xdotool key --window "$window_id" minus
assert_candidate_status '"page":1'
xdotool key --window "$window_id" Escape
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" bracketleft
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" bracketright
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 'v1+2*3'
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space
xdotool key --window "$window_id" ctrl+period
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" period
xdotool key --window "$window_id" ctrl+period
xdotool key --window "$window_id" space
xdotool key --window "$window_id" Shift_L
xdotool type --window "$window_id" --delay 10 shifteng
xdotool key --window "$window_id" space
xdotool key --window "$window_id" Shift_L
xdotool type --window "$window_id" --delay 10 ujinjinjin
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 kuber
xdotool key --window "$window_id" 2
xdotool key --window "$window_id" space
xdotool type --window "$window_id" --delay 10 nihao
xdotool key --window "$window_id" Tab
xdotool key --window "$window_id" space
assert_candidate_status '"preedit":"你hao"'
xdotool key --window "$window_id" space
xdotool key --window "$window_id" space
# Immediately backspacing a just-committed non-default choice cancels learning.
xdotool type --window "$window_id" --delay 10 denglu
xdotool key --window "$window_id" 2
xdotool key --window "$window_id" --repeat 2 --delay 10 BackSpace
sleep 1.7
regret_entries=$(service_call ListLexemes denglu)
if [[ $regret_entries != *'"entries":[]'* ]]; then
  printf 'Regretted commit was still persisted into user lexicon: %s\n' "$regret_entries" >&2
  exit 19
fi
if [[ $(service_call ReloadDictionaries) != '(true,)' ]]; then
  printf 'ReloadDictionaries D-Bus call failed.\n' >&2
  exit 17
fi

navigation_config='{"protocol_version":1,"next_candidate_hotkey":"Down","microphone":"unavailable-test-device"}'
if [[ $(service_call UpdateConfig "$navigation_config") != '(true,)' ]]; then
  printf 'Could not bind Down to the next candidate.\n' >&2
  exit 15
fi
sleep 0.2
xdotool type --window "$window_id" --delay 10 miaokongchumoban
assert_candidate_status '"preedit":"miaokongchumoban"'
xdotool key --window "$window_id" Down
assert_candidate_status '"selected":1'
assert_candidate_status '"page":1'
xdotool key --window "$window_id" Escape

# Resolve the physical key to avoid synthesizing Alt+F8 with newer XKB maps.
f8_keycode=$(xkbcomp -w 0 -xkb "$DISPLAY" - | awk '$1 == "<FK08>" && $2 == "=" {sub(/;$/, "", $3); print $3}')
xdotool key --window "$window_id" "$f8_keycode"
assert_candidate_status '"voice_error":"AudioDeviceMissing"'

# Explicit English mode remains available as a predictable escape hatch and
# forwards the original key stream without opening a composition.
english_config='{"protocol_version":1,"input_mode":"english"}'
updated=$(gdbus call --session \
  --dest org.modernime.Service1 \
  --object-path /org/modernime/Service1 \
  --method org.modernime.Service1.UpdateConfig "$english_config")
if [[ $updated != *true* ]]; then
  printf 'Could not switch the private session to English mode: %s\n' "$updated" >&2
  exit 8
fi
sleep 0.2
xdotool type --window "$window_id" --delay 10 EnglishMode
xdotool key --window "$window_id" F12

wait "$client_pid"
client_pid=
result=$(sed -n 's/^RESULT=//p' "$smoke_root/client.log")
return_events=$(sed -n '/^RETURN_\(PRESS\|RELEASE\)=/p' "$smoke_root/client.log")
slash_shortcut_count=$(sed -n 's/^SLASH_SHORTCUT_COUNT=//p' "$smoke_root/client.log")
expected="${confirmed}你好 7 你好. shifteng 鑫 kubernetes 你好 EnglishMode"
if [[ $result != "$expected" ]]; then
  printf 'Expected %s, got %s\n' "$expected" "$result" >&2
  cat "$smoke_root/fcitx.log" >&2
  cat "$smoke_root/service.log" >&2
  exit 3
fi
expected_return_events=$(printf 'RETURN_PRESS=%s\nRETURN_RELEASE=%s\n' \
  "$text_after_git" "$text_after_git" "$text_after_git ok pr" "$text_after_git ok pr")
if [[ $return_events != "$expected_return_events" ]]; then
  printf 'Unexpected Return events, with text at each event:\n%s\n' "$return_events" >&2
  cat "$smoke_root/fcitx.log" >&2
  exit 7
fi
if [[ $slash_shortcut_count != 2 ]]; then
  printf 'Expected two Ctrl+/ shortcuts in the application, got %s\n' "$slash_shortcut_count" >&2
  exit 16
fi
printf 'fcitx_composition_result=%s\n' "$result"
