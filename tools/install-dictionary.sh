#!/usr/bin/env bash
set -euo pipefail
umask 077

pack="${1:-zhwiki}"
data_home="${XDG_DATA_HOME:-}"
if [[ $data_home != /* ]]; then data_home="$HOME/.local/share"; fi
data_home="$data_home/modern-ime"
dict_root="$data_home/dicts"

case "$pack" in
  zhwiki)
    filename="zhwiki-20261018.dict"
    bytes=35865725
    url="https://github.com/felixonmars/fcitx5-pinyin-zhwiki/releases/download/0.3.1/zhwiki-20261018.dict"
    expected_sha256="8213ca17acaffe3a3506cdfd1f26181104920047a7f80ef7045b1a961d352959"
    label="中文维基百科词库 (~36 MB)"
    ;;
  web-slang)
    filename="web-slang-20261018.dict"
    bytes=9516
    url="https://github.com/felixonmars/fcitx5-pinyin-zhwiki/releases/download/0.3.1/web-slang-20261018.dict"
    expected_sha256="d2b7b8a01b146e4745c63e31ca43ddc98e42477559d88982ab0ada5ea84d1b14"
    label="中文网络热词词库 (~10 KB)"
    ;;
  moegirl)
    filename="moegirl.dict"
    bytes=2805434
    url="https://github.com/outloudvi/mw2fcitx/releases/download/20261024/moegirl.dict"
    expected_sha256="7aa49ebda9e6ce37d934bb47d33397ee358db5a1f8c0d141c13ad76526699abb"
    label="萌娘百科词库 (~2.8 MB)"
    ;;
  *)
    printf 'Unsupported dictionary pack: %s (expected zhwiki, web-slang, or moegirl)\n' "$pack" >&2
    exit 2
    ;;
esac

target="$dict_root/$filename"
temp_file=
pending_backup=
download_pid=

cleanup() {
  if [[ -n $download_pid ]]; then
    kill "$download_pid" 2>/dev/null || true
    wait "$download_pid" 2>/dev/null || true
  fi
  if [[ -n $temp_file ]]; then rm -f -- "$temp_file"; fi
  if [[ -n $pending_backup ]]; then rm -f -- "$pending_backup"; fi
}

verified() {
  [[ -f $1 && ! -L $1 && $(stat -c %s -- "$1") == "$bytes" &&
     $(sha256sum < "$1") == "$expected_sha256  -" ]]
}

prepare_directory() {
  local dir=$1
  [[ ! -L $dir ]] && mkdir -p -- "$dir" && [[ -O $dir ]] && chmod 700 -- "$dir" || exit 5
}

target_version() {
  if [[ -L $target || ( -e $target && ! -f $target ) ]]; then return 1; fi
  if [[ -f $target ]]; then stat -c '%d:%i:%s:%y:%z' -- "$target"; fi
}

publish() {
  local version
  version=$(target_version) || exit 5
  [[ $version == "$original" ]] || exit 5
  if [[ -n $original ]]; then
    prepare_directory "$dict_root/backups"
    pending_backup=$(mktemp "$dict_root/backups/$filename.XXXXXXXX") || exit 5
    cp --reflink=auto -- "$target" "$pending_backup" || exit 5
    cmp -s -- "$target" "$pending_backup" || exit 5
    version=$(target_version) || exit 5
    [[ $version == "$original" ]] || exit 5
    pending_backup=
    mv -fT -- "$temp_file" "$target" || exit 5
  else
    # Publish a new file without overwriting anything created during download.
    ln -T -- "$temp_file" "$target" || exit 5
    rm -f -- "$temp_file"
  fi
  temp_file=
}

prepare_directory "$data_home"
prepare_directory "$dict_root"
exec 9<"$dict_root"
flock -n 9 || exit 3
original=$(target_version) || exit 5
if verified "$target"; then
  printf '词库 %s 已安装并通过 SHA-256 校验。\n' "$filename"
  exit 0
fi

trap cleanup EXIT
trap 'exit 130' INT TERM HUP
temp_file=$(mktemp "$dict_root/.download.XXXXXXXX") || exit 5
printf '正在下载%s…\n' "$label"
curl --disable --fail --show-error --silent --location --proto '=https' --proto-redir '=https' \
  --connect-timeout 15 --speed-limit 1024 --speed-time 45 --max-time 600 --max-filesize "$bytes" \
  --retry 3 --retry-delay 2 --retry-all-errors --output "$temp_file" "$url" &
download_pid=$!
progress=-1
while kill -0 "$download_pid" 2>/dev/null; do
  size=$(stat -c %s -- "$temp_file" 2>/dev/null || printf 0)
  current=$((size * 100 / bytes))
  if (( current != progress && current <= 100 )); then
    printf '正在下载%s… %d%%\n' "$label" "$current"
    progress=$current
  fi
  sleep 0.25
done
result=0
wait "$download_pid" || result=$?
download_pid=
case "$result" in
  0) ;;
  23) exit 5 ;;
  63) exit 4 ;;
  *) exit 6 ;;
esac

printf '正在校验 %s 的 SHA-256 完整性…\n' "$filename"
verified "$temp_file" || exit 4
publish
printf '词库安装完成。\n'
