#!/usr/bin/env bash
set -euo pipefail

root=$(mktemp -d)
pid=
cleanup() {
  if [[ -n $pid ]]; then
    kill -TERM "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  fi
  rm -rf -- "$root"
}
trap cleanup EXIT

export HOME="$root" XDG_DATA_HOME="$root/词库 data" PATH="$root/bin:/usr/bin:/bin"
dicts="$XDG_DATA_HOME/modern-ime/dicts"
file="$dicts/web-slang-20261018.dict"
script="$root/install.sh"
mkdir -p "$HOME/bin" "$root/other"
# Keep the byte count and production checksum verification, but use synthetic bytes.
head -c 9516 /dev/zero > "$root/fixture"
digest=$(sha256sum < "$root/fixture")
sed "/^  web-slang)/,/^    ;;/s/expected_sha256=.*/expected_sha256=${digest%% *}/" "$1" > "$script"
cat > "$root/bin/curl" <<'CURL'
#!/usr/bin/env bash
set -euo pipefail
[[ $1 == --disable && $* == *"--proto =https --proto-redir =https"* ]]
[[ $* == *"--max-filesize 9516 "* && ${!#} == https://github.com/*/web-slang-20261018.dict ]]
echo request >> "$HOME/requests"
while [[ $1 != --output ]]; do shift; done
case "$MODE" in
  offline) exit 7 ;;
  full) exit 23 ;;
  oversize) exit 63 ;;
  short) printf "incomplete" > "$2" ;;
  corrupt) tr '\0' x < "$HOME/fixture" > "$2" ;;
  valid) cp "$HOME/fixture" "$2" ;;
  blocked) printf '%s\n' "$$" > "$HOME/child"; exec sleep 30 ;;
  concurrent)
    cp "$HOME/fixture" "$2"
    printf 'updated elsewhere' > "$XDG_DATA_HOME/modern-ime/dicts/web-slang-20261018.dict" ;;
  *) exit 99 ;;
esac
CURL
chmod +x "$root/bin/curl"

attempt() {
  local mode=$1 code=$2 result=0
  MODE=$mode bash "$script" "${3:-web-slang}" > "$root/output" 2>&1 || result=$?
  if (( result != code )); then
    cat "$root/output" >&2
    printf 'Expected exit %d for %s, got %d.\n' "$code" "$mode" "$result" >&2
    exit 1
  fi
  if [[ -d $dicts && ! -L $dicts ]]; then
    [[ -z $(find "$dicts" -maxdepth 1 -name '.download.*' -print -quit) ]]
  fi
}

attempt offline 2 unknown
mkdir -p "$XDG_DATA_HOME/modern-ime"
ln -s "$root/other" "$dicts"
attempt valid 5
unlink "$dicts"
mkdir -p "$dicts"
ln -s "$root/other/missing" "$file"
attempt valid 5
unlink "$file"
mkdir "$file"
attempt valid 5
rmdir "$file"
exec 8<"$dicts"
flock -n 8
attempt valid 3
flock -u 8
[[ ! -e $root/requests ]]
attempt concurrent 5
[[ $(cat "$file") == 'updated elsewhere' ]]
printf 'my dictionary' > "$file"
attempt offline 6
attempt full 5
attempt oversize 4
attempt short 4
attempt corrupt 4
[[ ! -e $dicts/backups && $(cat "$file") == 'my dictionary' ]]

MODE=blocked bash "$script" web-slang > "$root/output" 2>&1 &
pid=$!
for _ in {1..120}; do
  if [[ -s $root/child ]]; then break; fi
  sleep 0.025
done
[[ -s $root/child ]]
kill -TERM "$pid"
result=0
wait "$pid" || result=$?
pid=
[[ $result == 130 ]]
if kill -0 "$(cat "$root/child")" 2>/dev/null; then exit 1; fi
[[ -z $(find "$dicts" -name '.download.*' -print -quit) && $(cat "$file") == 'my dictionary' ]]

ln -s "$root/other" "$dicts/backups"
attempt valid 5
unlink "$dicts/backups"
[[ $(cat "$file") == 'my dictionary' && -z $(ls -A "$root/other") ]]
attempt concurrent 5
[[ $(cat "$file") == 'updated elsewhere' && ! -e $dicts/backups ]]
attempt valid 0
cmp "$root/fixture" "$file"
[[ $(stat -c %a "$dicts") == 700 && $(stat -c %a "$file") == 600 ]]
[[ $(stat -c %a "$dicts/backups") == 700 && $(stat -c %a "$dicts"/backups/*) == 600 ]]
[[ $(cat "$dicts"/backups/*) == 'updated elsewhere' ]]
rm "$root/requests"
attempt offline 0
[[ ! -e $root/requests ]]
rm "$file"
attempt valid 0
cmp "$root/fixture" "$file"
printf 'Verified dictionary integrity, backup, cancellation, locking and offline reuse.\n'
