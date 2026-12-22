#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build_dir=${1:-"$project_root/build-package"}
output_dir=${2:-"$project_root/dist"}
if [[ $(dpkg --print-architecture) != amd64 ]]; then
  printf 'Modern IME packages currently target amd64.\n' >&2
  exit 2
fi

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
    ubuntu) printf 'ubuntu%s' "${VERSION_ID//./}" ;;
    debian) printf 'debian%s' "${VERSION_ID:-${VERSION_CODENAME:-sid}}" ;;
    *) version_id=${VERSION_ID:-}; printf '%s%s' "$ID" "${version_id//./}" ;;
  esac
)
if [[ ! "$suite" =~ ^[a-z][a-z0-9]+$ ]]; then
  printf 'Cannot identify build distribution.\n' >&2
  exit 2
fi
version="$base_version~${suite}r1"
source_dir="modern-ime-$upstream"
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(dpkg-parsechangelog -STimestamp)}
jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}
if [[ ! "$jobs" =~ ^[1-9][0-9]*$ ]]; then
  printf 'CMAKE_BUILD_PARALLEL_LEVEL must be a positive integer.\n' >&2
  exit 2
fi

# Keep local notes, credentials and build products out of source packages.
# Git selects tracked paths while tar reads the current working copies.
snapshot=(CMakeLists.txt LICENSE LICENSES CHANGELOG.md CONTRIBUTING.md README.md README.en.md
          THIRD_PARTY.md assets cmake data docs src tests tools debian)
for note in PRIVACY.md SECURITY.md; do
  if [[ -f $note ]]; then snapshot+=("$note"); fi
done
mkdir "$sandbox/$source_dir"
if [[ -e .git ]]; then
  git -c safe.directory="$project_root" ls-files --cached -z -- "${snapshot[@]}" \
      | tar -cf - --null -T - | tar -xf - -C "$sandbox/$source_dir"
else
  tar --exclude-vcs --exclude='__pycache__' --exclude='*.pyc' --exclude='debian/build' \
      --exclude='debian/modern-ime' --exclude='debian/.debhelper' -cf - "${snapshot[@]}" \
      | tar -xf - -C "$sandbox/$source_dir"
fi
cd "$sandbox"
# XZ switched to multithreaded output by default in 5.6. All suites need
# the same upstream archive to use the same filename in a release.
tar --sort=name --mtime="@$SOURCE_DATE_EPOCH" --owner=0 --group=0 --numeric-owner \
    --mode=u+rwX,go+rX,go-w --exclude="$source_dir/debian" -cf - "$source_dir" \
    | xz --threads=1 --check=crc64 -6 > "modern-ime_${upstream}.orig.tar.xz"
cd "$source_dir"
sed -i "1s/([^)]*)/($version)/" debian/changelog
[[ $(dpkg-parsechangelog -SVersion) == "$version" ]]
dpkg-buildpackage --no-sign --build=full --jobs="$jobs"
cd "$sandbox"
files=("modern-ime_${version}_amd64.deb" "modern-ime_${upstream}.orig.tar.xz"
       "modern-ime_${version}.debian.tar.xz" "modern-ime_${version}.dsc"
       "modern-ime_${version}_amd64.buildinfo")
install -m 0644 "${files[@]}" "$output_dir/"
cd "$output_dir"
sha256sum "${files[@]}" > SHA256SUMS
printf 'Built Modern IME %s in %s\n' "$version" "$output_dir"
