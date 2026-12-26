#!/usr/bin/env bash
set -euo pipefail
umask 022

project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
# shellcheck source=tools/source-common.sh
source "$project_root/tools/source-common.sh"
modern_ime_require_packaging "$project_root"
build_dir=${1:-"$project_root/build-package"}
output_dir=${2:-"$project_root/dist"}
arch=$(dpkg --print-architecture)

mkdir -p -- "$build_dir" "$output_dir"
sandbox=$(mktemp -d "$(realpath "$build_dir")/deb.XXXXXXXX")
output_dir=$(realpath "$output_dir")
trap 'rm -rf -- "$sandbox"' EXIT
cd "$project_root"
dpkg-checkbuilddeps
base_version=$(dpkg-parsechangelog -SVersion)
upstream=${base_version%-*}
# Qt and Fcitx packages have different ABI dependencies across distributions.
# A suite-specific revision also permits in-place upgrades between Ubuntu LTSes.
suite=$(
  . /etc/os-release
  case "$ID" in
    ubuntu) printf 'u%s' "${VERSION_ID//./}" ;;
    debian) printf 'debian%s' "${VERSION_ID:-${VERSION_CODENAME:-sid}}" ;;
    *) version_id=${VERSION_ID:-}; printf '%s%s' "$ID" "${version_id//./}" ;;
  esac
)
if [[ ! "$suite" =~ ^[a-z][a-z0-9]+$ ]]; then
  printf 'Cannot identify build distribution.\n' >&2
  exit 2
fi
version=$(modern_ime_deb_version "$base_version" "$suite")
source_dir="modern-ime-$upstream"
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(dpkg-parsechangelog -STimestamp)}
jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}
if [[ ! "$jobs" =~ ^[1-9][0-9]*$ ]]; then
  printf 'CMAKE_BUILD_PARALLEL_LEVEL must be a positive integer.\n' >&2
  exit 2
fi

modern_ime_stage_source "$sandbox/$source_dir" --with-debian
cd "$sandbox"
modern_ime_archive_source "$source_dir" "modern-ime_${upstream}.orig.tar.xz" "$SOURCE_DATE_EPOCH"
cd "$source_dir"
sed -i "1s/([^)]*)/($version)/" debian/changelog
[[ $(dpkg-parsechangelog -SVersion) == "$version" ]]
dpkg-buildpackage --no-sign --build=full --jobs="$jobs"
cd "$sandbox"
files=("modern-ime_${version}_${arch}.deb" "modern-ime_${upstream}.orig.tar.xz"
       "modern-ime_${version}.debian.tar.xz" "modern-ime_${version}.dsc"
       "modern-ime_${version}_${arch}.buildinfo")
install -m 0644 "${files[@]}" "$output_dir/"
cd "$output_dir"
sha256sum "${files[@]}" > SHA256SUMS
printf 'Built Modern IME %s in %s\n' "$version" "$output_dir"
