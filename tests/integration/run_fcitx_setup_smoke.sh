#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 3 ]]; then
    printf 'Usage: %s SOURCE_DIR ENGINE_LIBRARY SERVICE_EXECUTABLE\n' "$0" >&2
    exit 64
fi

root=$(mktemp -d)
export HOME="$root" XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/config"
export XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_STATE_HOME="$root/state"
export XDG_DATA_DIRS="$root/data:/usr/share" XDG_CONFIG_DIRS=/etc/xdg XDG_SESSION_TYPE=x11
unset WAYLAND_DISPLAY SESSION_MANAGER MODERN_IME_TEST_UI_STATUS FCITX_CONFIG_HOME FCITX_CONFIG_DIRS
install -d -m 0700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME/fcitx5" "$XDG_DATA_HOME/fcitx5/addon" \
    "$XDG_DATA_HOME/fcitx5/inputmethod"
profile="$XDG_CONFIG_HOME/fcitx5/profile"
service_pid=
fcitx_pid=

cleanup() {
    local rc=$?
    if (( rc )); then cat "$root"/*.log >&2; fi
    for pid in "$fcitx_pid" "$service_pid"; do
        if [[ -n $pid ]]; then
            kill "$pid" 2>/dev/null || true
            wait "$pid" 2>/dev/null || true
        fi
    done
    rm -rf "$root"
}
trap cleanup EXIT

service() {
    local method=$1
    shift
    gdbus call --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 \
        --method "org.modernime.Service1.$method" "$@"
}

controller() {
    local method=$1
    shift
    gdbus call --session --dest org.fcitx.Fcitx5 --object-path /controller \
        --method "org.fcitx.Fcitx.Controller1.$method" "$@"
}

wait_for_name() {
    for _ in {1..80}; do
        if gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
            --method org.freedesktop.DBus.NameHasOwner "$1" | grep -q true; then return; fi
        sleep 0.05
    done
    printf 'D-Bus name did not appear: %s\n' "$1" >&2
    return 1
}

if [[ $2 != installed ]]; then
    sed "s|^Library=.*|Library=${2%.so}|" "$1/data/fcitx5/modernime.conf" > "$XDG_DATA_HOME/fcitx5/addon/modernime.conf"
    install -m 0644 "$1/data/fcitx5/modernime-inputmethod.conf" "$XDG_DATA_HOME/fcitx5/inputmethod/modernime.conf"
fi

printf 'Unparsed local profile\r\n' > "$profile"
cp "$profile" "$root/untouched"
start_service() {
    "$1" >> "$root/service.log" 2>&1 &
    service_pid=$!
    wait_for_name org.modernime.Service1
}

stop_service() {
    service Shutdown >/dev/null
    wait "$service_pid"
    service_pid=
}

start_service "$3"
if [[ $2 == installed ]] || command -v python3 >/dev/null; then
    interface="$1/data/dbus/org.modernime.Service1.xml"
    if [[ $2 == installed ]]; then interface=/usr/share/modern-ime/dbus/org.modernime.Service1.xml; fi
    gdbus introspect --session --dest org.modernime.Service1 --object-path /org/modernime/Service1 --xml \
        | python3 "$1/tests/integration/check_service_contract.py" "$interface"
fi
[[ $(service Diagnostics) == *'"fcitx_running":false'* ]]
[[ $(service RepairFcitx) == '(false,)' ]]
cmp "$profile" "$root/untouched"

config="$XDG_CONFIG_HOME/modern-ime/config.json"
data="$XDG_DATA_HOME/modern-ime"
[[ $(stat -c %a "$data") == 700 && $(stat -c %a "$data/user.db") == 600 ]]
[[ $(stat -c %a "$config") == 600 ]]

dicts="$data/dicts"
mkdir -p "$root/elsewhere"
printf '星穹铁道 xing\x27qiong\x27tie\x27dao 0.0\n' > "$root/elsewhere/test.txt"
ln -s "$root/elsewhere" "$dicts"
[[ $(service ListDictionaries) != *test.txt* ]]
[[ $(service DeleteDictionary test.txt) == '(false,)' && -f $root/elsewhere/test.txt ]]
unlink "$dicts"
mkdir "$dicts"
ln -s "$root/elsewhere/test.txt" "$dicts/link.txt"
[[ $(service DeleteDictionary link.txt) == '(false,)' && -L $dicts/link.txt ]]
[[ $(service DeleteDictionary ../test.txt) == '(false,)' ]]
cp "$root/elsewhere/test.txt" "$dicts/test.txt"
dictionary_id() {
    service ListDictionaries | sed -n 's/.*"file_id":"\([0-9-]*\)".*/\1/p'
}
file_id=$(dictionary_id)
[[ -n $file_id && $(service ListDictionaries) != *link.txt* ]]
printf 'replacement\n' > "$dicts/test.txt"
[[ $(service DeleteDictionaryIfMatches test.txt "$file_id") == '(false,)' ]]
file_id=$(dictionary_id)
[[ -n $file_id && $(cat "$dicts/test.txt") == replacement ]]
exec 8<"$dicts"
flock -n 8
[[ $(service DeleteDictionaryIfMatches test.txt "$file_id") == '(false,)' ]]
flock -u 8
exec 8<&-
[[ $(service DeleteDictionaryIfMatches test.txt "$file_id") == '(true,)' && ! -e $dicts/test.txt ]]
[[ -L $dicts/link.txt && -f $root/elsewhere/test.txt ]]
touch "$dicts/zhwiki-20261018.dict"
[[ $(service ListDictionaries) == *'"pack":"zhwiki"'* ]]
[[ $(service DeleteDictionary zhwiki.dict) == '(false,)' ]]
[[ -f $dicts/zhwiki-20261018.dict ]]
rm "$dicts/zhwiki-20261018.dict"
printf 'Verified replacement, installer locking and deletion of extension dictionaries.\n'

[[ $(service Diagnostics) == *'"config_healthy":true'* ]]
[[ $(service ReloadVoiceModels) == '(true,)' ]]
printf 'keep' > "$root/elsewhere/regular"
ln -s "$root/elsewhere/regular" "$data/voice-hotwords.txt"
[[ $(service ReloadVoiceModels) == '(false,)' ]]
[[ -L $data/voice-hotwords.txt && $(cat "$root/elsewhere/regular") == keep ]]
unlink "$data/voice-hotwords.txt"
[[ $(service UpdateConfig '{"protocol_version":1,"input_mode":"english","fuzzy_pinyin":{"an_ang":true}}') == '(true,)' ]]
snapshot=$(cat "$config")
[[ $(service UpdateConfig '{"protocol_version":1,"font_size":22,"fuzzy_pinyin":{"z_zh":true}}') == '(true,)' ]]
next=$(service GetConfig)
[[ $next == *'"font_size":22'* && $next == *'"input_mode":"english"'* ]]
[[ $next == *'"an_ang":true'* && $next == *'"z_zh":true'* ]]
[[ $(service UpdateConfig "$snapshot") == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"input_mode":"unsupported"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"font_size":42}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"fuzzy_pinyin":{"an_ang":"false"}}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"voice_hotkey":"a"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"traditional_toggle_hotkey":"Shift+A"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"voice_hotkey":"space"}') == '(false,)' ]]
[[ $(service GetConfig) == "$next" ]]
[[ $(service UpdateConfig '{"protocol_version":1,"next_page_hotkey":"2"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"cancel_hotkey":"Shift+x"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"voice_hotkey":"BackSpace"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"voice_hotkey":"<38>"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"voice_hotkey":"Control+period"}') == '(false,)' ]]
[[ $(service UpdateConfig '{"protocol_version":1,"microphone":"speaker.monitor"}') == '(false,)' ]]
cp "$config" "$root/working-config"
mv "$config" "$root/elsewhere/config"
ln -s "$root/elsewhere/config" "$config"
[[ $(service Diagnostics) == *'"config_healthy":false'* ]]
[[ $(service UpdateConfig '{"protocol_version":1,"font_size":15}') == '(false,)' ]]
cmp "$root/elsewhere/config" "$root/working-config"
stop_service
unlink "$config"
ln -s "$root/elsewhere/new" "$config"
log="$XDG_STATE_HOME/modern-ime/modern-ime.jsonl"
mv "$log" "$root/log"
ln -s "$root/elsewhere/regular" "$log"
start_service "$3"
[[ $(service Diagnostics) == *'"config_healthy":false'* ]]
[[ $(service UpdateConfig '{"protocol_version":1,"font_size":15}') == '(false,)' ]]
[[ ! -e $root/elsewhere/new && -L $config ]]
stop_service
[[ $(cat "$root/elsewhere/regular") == keep && -L $log ]]
unlink "$log"
mv "$root/log" "$log"
unlink "$config"
mv "$root/elsewhere/config" "$config"
start_service "$3"
[[ $(service GetConfig) == "$next" ]]
printf 'Verified that linked settings, hotwords and logs are left untouched.\n'

printf '%s\n' '{"protocol_version":999,"unknown":true}' > "$config"
cp "$config" "$root/future-config"
[[ $(service UpdateConfig '{"protocol_version":1,"font_size":15}') == '(false,)' ]]
stop_service
start_service "$3"
[[ $(service Diagnostics) == *'"config_healthy":false'* ]]
[[ $(service UpdateConfig '{"protocol_version":1,"font_size":15}') == '(false,)' ]]
cmp "$config" "$root/future-config"
stop_service
cat > "$config" <<'LEGACY'
{"protocol_version":1,"version":7,"font_size":19,"voice_hotkey":"q","cancel_hotkey":"Control+Escape","future":{"keep":true},"fuzzy_pinyin":{"future":42}}
LEGACY
cp "$config" "$root/legacy-config"
start_service "$3"
[[ $(service Diagnostics) == *'"shortcuts_reset":true'* ]]
recovered=$(service GetConfig)
[[ $recovered == *'"font_size":19'* && $recovered == *'"voice_hotkey":"F8"'* ]]
[[ $recovered == *'"cancel_hotkey":"Control+Escape"'* ]]
cmp "$config" "$root/legacy-config"
[[ $(service UpdateConfig '{"protocol_version":1,"font_size":21}') == '(true,)' ]]
[[ $(service Diagnostics) == *'"shortcuts_reset":false'* ]]
grep -Fq '"future":{"keep":true}' "$config"
grep -Fq '"future":42' "$config"
grep -Fq '"voice_hotkey":"F8"' "$config"
stop_service
mv "$root/working-config" "$config"
start_service "$3"
[[ $(service GetConfig) == "$next" ]]

[[ $(service UpsertLexeme '{"reading":"guding","output":"固定","pinned":true}') == *'"pinned":true'* ]]
[[ $(service UpdateConfig '{"protocol_version":1,"learn_from_input":false}') == '(true,)' ]]
stop_service
start_service "$3"
[[ $(service GetConfig) == *'"learn_from_input":false'* ]]
[[ $(service RecordSelection xuexi 学习) == '(false,)' ]]
[[ $(service RecordInputPreference keyi editor true) == '(false,)' ]]
[[ $(service RecordCommit xuexi 学习 editor false) == '(false,)' ]]
[[ $(service RecordCommitV2 xuexi 学习 editor false true 1.0) == '(false,)' ]]
[[ $(service PenalizeLexeme guding 固定) == '(false,)' ]]
[[ $(service ListLexemes xuexi) == *'"entries":[]'* ]]
[[ $(service UpsertLexeme '{"reading":"shoudong","output":"手动"}') == *'"output":"手动"'* ]]
[[ $(service UpdateConfig '{"protocol_version":1,"learn_from_input":true}') == '(true,)' ]]
[[ $(service RecordSelection xuexi 学习) == '(true,)' ]]
[[ $(service ListLexemes xuexi) == *'"output":"学习"'* ]]
mv "$data/libime" "$data/old-libime"
ln -s "$root/elsewhere" "$data/libime"
printf 'keep' > "$root/elsewhere/user.history"
[[ $(service ClearLearned) == '(false,)' && $(cat "$root/elsewhere/user.history") == keep ]]
[[ $(service ListLexemes xuexi) == *'"output":"学习"'* ]]
unlink "$data/libime"
mv "$data/old-libime" "$data/libime"
for path in .model_v2 user.dict user.history user.dict.tmp user.history.tmp; do
    printf 'old' > "$data/libime/$path"
done
printf 'keep' > "$data/libime/unrelated"
printf 'old' > "$data/voice-hotwords.txt"
[[ $(service ClearLearned) == '(true,)' ]]
stop_service
start_service "$3"
[[ ! -e $data/voice-hotwords.txt && $(cat "$data/libime/unrelated") == keep ]]
[[ $(find "$data/libime" -type f | wc -l) == 1 ]]
[[ $(service ListLexemes xuexi) == *'"entries":[]'* ]]
[[ $(service ListLexemes guding) == *'"output":"固定"'* ]]
printf 'Validated partial and stale settings, offline clearing and restart persistence.\n'

cat > "$profile" <<'PROFILE'
[Groups/0]
Name=Other
Default Layout=us
DefaultIM=modernime

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=modernime
Layout=

[Groups/1]
Name=Work 中文
Default Layout=de
DefaultIM=keyboard-fr

[Groups/1/Items/0]
Name=keyboard-de
Layout=

[Groups/1/Items/1]
Name=keyboard-us
Layout=de

[Groups/1/Items/2]
Name=keyboard-fr
Layout=

[GroupOrder]
0=Other
1=Work 中文
PROFILE

fcitx5 -D --disable=all --enable=modernime,dbus,dbusfrontend,keyboard > "$root/fcitx.log" 2>&1 &
fcitx_pid=$!
wait_for_name org.fcitx.Fcitx5
for section in inputmethod addon; do
    settings=$(controller GetConfig "fcitx://config/$section/modernime")
    [[ $settings == *"'External'"* && $settings == *'/modern-ime-settings'* ]]
    if [[ $2 == installed ]]; then
        [[ $settings == *"'/usr/bin/modern-ime-settings'"* && -x /usr/bin/modern-ime-settings ]]
    fi
done
group='Work 中文'
controller SwitchInputMethodGroup "$group" > /dev/null
[[ $(controller CurrentInputMethodGroup) == *"$group"* ]]
other=$(controller FullInputMethodGroupInfo Other)
before=$(controller InputMethodGroupInfo "$group")
[[ $(controller FullInputMethodGroupInfo "$group") == "('$group', 'keyboard-fr',"* ]]
[[ $before == *keyboard-de* && $before == *keyboard-us* && $before != *modernime* ]]
[[ $other == *modernime* ]]
diagnostics=$(service Diagnostics)
[[ $diagnostics == *'"fcitx_running":true'* && $diagnostics == *'"fcitx_group_available":true'* ]]
[[ $diagnostics == *'"profile_contains_modernime":false'* && $diagnostics == *'"fcitx_registers_modernime":true'* ]]
cp "$root/untouched" "$profile"
controller SetConfig fcitx://config/addon/modernime/join-group "<'Other'>" >/dev/null
controller SetConfig fcitx://config/addon/modernime/join-group-protected "<'$group'>" >/dev/null
[[ $(controller InputMethodGroupInfo "$group") == "$before" ]]
[[ $(service RepairFcitxPreservingLayout) == '(false,)' ]]
[[ $(controller InputMethodGroupInfo "$group") == "$before" ]]
install -d -m 0700 "$XDG_CONFIG_HOME/fcitx5/conf"
echo 'Allow Overriding System XKB Settings=False' > "$XDG_CONFIG_HOME/fcitx5/conf/wayland.conf"
[[ $(service RepairFcitxPreservingLayout) == '(true,)' ]]
after=$(controller InputMethodGroupInfo "$group")
expected="${before%??}, ('modernime', '')])"
[[ $after == "$expected" ]]
[[ $(controller FullInputMethodGroupInfo Other) == "$other" ]]
[[ $(controller FullInputMethodGroupInfo "$group") == "('$group', 'keyboard-fr',"* ]]
grep -Fxq 'DefaultIM=keyboard-fr' "$profile"
[[ $(service Diagnostics) == *'"profile_contains_modernime":true'* ]]
[[ $(service RepairFcitx) == '(true,)' ]]
[[ $(controller InputMethodGroupInfo "$group") == "$after" ]]
[[ $(grep -c '^Name=modernime$' "$profile") == 2 ]]
printf 'Offline profile preserved, current-group setup verified twice against live Fcitx.\n'

# The trial switches only the settings editor. Changing the preference requires
# an explicit request bound to the daemon, group and current method.
diagnostics=$(service Diagnostics)
[[ $diagnostics == *'"method":"keyboard-fr"'* && $diagnostics == *'"group":"Work 中文"'* ]]
owner=$(gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.GetNameOwner org.fcitx.Fcitx5 | cut -d"'" -f2)
[[ $owner == :* ]]
prefer() {
    service SetFcitxPreference "$owner" "$group" "$1" "$2" true
}

[[ $(service SetFcitxPreference :0.0 "$group" keyboard-fr modernime false) == '(false,)' ]]
[[ $(service SetFcitxPreference "$owner" Other keyboard-fr modernime false) == '(false,)' ]]
[[ $(prefer keyboard-us modernime) == '(false,)' ]]
[[ $(prefer keyboard-fr keyboard-us) == '(false,)' ]]
echo 'Allow Overriding System XKB Settings=True' > "$XDG_CONFIG_HOME/fcitx5/conf/wayland.conf"
[[ $(prefer keyboard-fr modernime) == '(false,)' ]]
echo 'Allow Overriding System XKB Settings=False' > "$XDG_CONFIG_HOME/fcitx5/conf/wayland.conf"
[[ $(controller FullInputMethodGroupInfo "$group") == "('$group', 'keyboard-fr',"* ]]
cp "$profile" "$root/before-change"

[[ $(prefer keyboard-fr modernime) == '(true,)' ]]
[[ $(controller FullInputMethodGroupInfo "$group") == "('$group', 'modernime',"* ]]
[[ $(controller InputMethodGroupInfo "$group") == "$after" ]]
[[ $(controller FullInputMethodGroupInfo Other) == "$other" ]]
[[ $(grep -c '^DefaultIM=modernime$' "$profile") == 2 ]]
[[ $(prefer keyboard-fr modernime) == '(false,)' ]]
[[ $(prefer modernime missing) == '(false,)' ]]
[[ $(prefer modernime keyboard-de) == '(false,)' ]]
[[ $(prefer modernime keyboard-fr) == '(true,)' ]]
cmp "$root/before-change" "$profile"
printf 'Changing and restoring the preferred method preserved the group, keyboard layout and other groups.\n'
