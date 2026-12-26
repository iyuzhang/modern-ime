#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
umask 022

project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
# shellcheck source=tools/source-common.sh
source "$project_root/tools/source-common.sh"
modern_ime_require_packaging "$project_root"
output_dir=${1:-"$project_root/dist"}
mkdir -p -- "$output_dir"
output_dir=$(realpath "$output_dir")
cd "$project_root"

# Read the same version and timestamp as dpkg-parsechangelog on non-Debian hosts.
upstream=$(sed -nE '1s/^modern-ime \(([0-9.]+(~rc[0-9]+)?)-[^)]+\).*/\1/p' debian/changelog)
stamp=$(sed -n '/^ -- .*  /{s/.*  //;p;q;}' debian/changelog)
if [[ ! $upstream =~ ^[0-9]+\.[0-9]+\.[0-9]+(~rc[0-9]+)?$ || -z $stamp ]]; then
  printf 'Cannot determine release version and date from debian/changelog.\n' >&2
  exit 2
fi
epoch=${SOURCE_DATE_EPOCH:-$(date -ud "$stamp" +%s)}
sandbox=$(mktemp -d "$output_dir/.source.XXXXXXXX")
trap 'rm -rf -- "$sandbox"' EXIT
source_dir="modern-ime-$upstream"
archive="modern-ime-${upstream/\~/-}.tar.xz"
modern_ime_stage_source "$sandbox/$source_dir"
cd "$sandbox"
modern_ime_archive_source "$source_dir" "$archive" "$epoch"
mv -T "$archive" "$output_dir/$archive"
printf 'Built %s\n' "$output_dir/$archive"
