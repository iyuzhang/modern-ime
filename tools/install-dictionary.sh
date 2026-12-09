#!/usr/bin/env bash
set -euo pipefail

pack="${1:-zhwiki}"
data_home="${XDG_DATA_HOME:-$HOME/.local/share}/modern-ime"
dict_root="$data_home/dicts"

case "$pack" in
  zhwiki)
    filename="zhwiki-20261018.dict"
    url="https://github.com/felixonmars/fcitx5-pinyin-zhwiki/releases/download/0.3.1/zhwiki-20261018.dict"
    expected_sha256="8213ca17acaffe3a3506cdfd1f26181104920047a7f80ef7045b1a961d352959"
    label="中文维基百科词库 (~35 MB)"
    ;;
  web-slang)
    filename="web-slang-20261018.dict"
    url="https://github.com/felixonmars/fcitx5-pinyin-zhwiki/releases/download/0.3.1/web-slang-20261018.dict"
    expected_sha256="d2b7b8a01b146e4745c63e31ca43ddc98e42477559d88982ab0ada5ea84d1b14"
    label="中文网络热词词库 (~10 KB)"
    ;;
  moegirl)
    filename="moegirl.dict"
    url="https://github.com/outloudvi/mw2fcitx/releases/download/20261024/moegirl.dict"
    expected_sha256="7aa49ebda9e6ce37d934bb47d33397ee358db5a1f8c0d141c13ad76526699abb"
    label="萌娘百科词库 (~2.7 MB)"
    ;;
  *)
    printf 'Unsupported dictionary pack: %s (expected zhwiki, web-slang, or moegirl)\n' "$pack" >&2
    exit 2
    ;;
esac

mkdir -p "$dict_root"
target="$dict_root/$filename"

if [[ -f "$target" ]] && printf '%s  %s\n' "$expected_sha256" "$target" | sha256sum --check --status; then
  printf '词库 %s 已安装并通过 SHA-256 校验。\n' "$filename"
  exit 0
fi

temp_root=$(mktemp -d)
trap 'rm -rf "$temp_root"' EXIT
temp_file="$temp_root/$filename"

printf '正在下载%s…\n' "$label"
curl --fail --location --continue-at - --retry 3 --retry-all-errors --retry-delay 2 --output "$temp_file" "$url"

printf '正在校验 %s 的 SHA-256 完整性…\n' "$filename"
printf '%s  %s\n' "$expected_sha256" "$temp_file" | sha256sum --check --status

mv -f "$temp_file" "$target"
printf '词库安装完成：%s\n' "$target"
