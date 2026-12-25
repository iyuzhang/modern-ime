#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
umask 022

if [[ $# != 2 || ! -d $1 || -e $2 || -L $2 ]]; then
  printf 'Usage: %s PACKAGES_DIR NEW_RELEASE_DIR\n' "$0" >&2
  exit 2
fi
packages=$(realpath "$1")
destination=$(realpath "$2")
project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
# shellcheck source=tools/source-common.sh
source "$project_root/tools/source-common.sh"
cd "$project_root"
version=$(dpkg-parsechangelog -SVersion)
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(~rc[0-9]+)?-[0-9]+$ ]]
upstream=${version%-*}
base="modern-ime-${upstream/\~/-}"
epoch=$(dpkg-parsechangelog -STimestamp)
work=$(mktemp -d "$(dirname "$destination")/.release.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
release=$work/release
sources=$work/$base-debian-sources
mkdir "$release" "$sources"

assemble() {
  collect_suite ubuntu-24.04 u2404
  collect_suite ubuntu-26.04 u2604
  collect_suite debian-13 debian13
  write_install_guide
  bundle_sources
  (cd "$release" && sha256sum INSTALL.md modern-ime-* > SHA256SUMS)
  mv -T "$release" "$destination"
}

collect_suite() {
  local suite=$1 revision
  revision=$(modern_ime_deb_version "$version" "$2")
  local prefix="modern-ime_$revision" arch
  for arch in amd64 arm64; do
    (cd "$packages/modern-ime-$suite-$arch" && collect_package "$suite" "$arch" "$revision" "$prefix")
  done
}

collect_package() {
  local suite=$1 arch=$2 revision=$3 prefix=$4
  local deb="${prefix}_$arch.deb" info="${prefix}_$arch.buildinfo" file
  local shared=("modern-ime_$upstream.orig.tar.xz" "$prefix.debian.tar.xz" "$prefix.dsc")

  # Match the complete expected file list before trusting the build checksums.
  sha256sum "$deb" "${shared[@]}" "$info" | diff -u SHA256SUMS -
  [[ $(dpkg-deb -f "$deb" Package) == modern-ime ]]
  [[ $(dpkg-deb -f "$deb" Version) == "$revision" ]]
  [[ $(dpkg-deb -f "$deb" Architecture) == "$arch" ]]
  for file in "$deb" "$prefix.dsc"; do
    grep -Fxq " $(sha256sum "$file" | cut -d' ' -f1) $(stat -c %s "$file") $file" "$info"
  done
  for file in "${shared[@]}"; do
    if [[ -f $sources/$file ]]; then
      cmp "$file" "$sources/$file"
    else
      cp "$file" "$sources/"
    fi
  done
  cp "$info" "$sources/"
  cp "$deb" "$release/$base-$suite-$arch.deb"
}

# Reuses the tested installation command in both the archive and the release notes.
write_install_guide() {
  local repo=${GITHUB_REPOSITORY:-iyuzhang/modern-ime} tag="v${base#modern-ime-}"
  [[ $repo =~ ^[[:alnum:]_.-]+/[[:alnum:]_.-]+$ ]]
  local project=https://github.com/$repo downloads=. ref=$tag
  if [[ -n ${MODERN_IME_PREVIEW:-} ]]; then
    ref=${MODERN_IME_PREVIEW#*.g}
  else
    downloads=$project/releases/download/$tag
  fi

  local guide="$release/INSTALL.md" file
  install_command "$project_root/README.md" > "$work/command"
  install_command "$project_root/README.en.md" > "$work/command.en"
  cmp "$work/command" "$work/command.en"
  grep -Fq "file=\"$base-" "$work/command" || {
    printf 'Expected the README install command for %s.\n' "$base" >&2
    return 1
  }

  sed -e "s|@VERSION@|${tag#v}|g" -e "s|@FILES_URL@|$downloads|g" -e "s|@DOCS@|$project/blob/$ref|g" \
      -e "/^@COMMAND@\$/r $work/command" -e '/^@COMMAND@$/d' "$project_root/tools/install-guide.md.in" > "$guide"
  install_command "$guide" | cmp "$work/command" -
  for file in "$release"/*.deb "$release/SHA256SUMS"; do
    grep -Fq "($downloads/${file##*/})" "$guide" || {
      printf 'Missing download link for %s in INSTALL.md.\n' "${file##*/}" >&2
      return 1
    }
  done
}

install_command() {
  awk '/^```bash$/ { printing = 1 } printing { print } printing && /^```$/ { exit }' "$1"
}

bundle_sources() {
  # Keep dpkg's filenames inside the archive. GitHub may rewrite '~' in asset names.
  "$project_root/tools/build-source.sh" "$release"
  tar --sort=name --mtime="@$epoch" --owner=0 --group=0 --numeric-owner \
      --mode=u+rwX,go+rX,go-w -cf "$release/$base-debian-sources.tar" -C "$work" "${sources##*/}"

  mkdir "$work/check"
  cd "$work/check"
  tar -xf "$release/$base-debian-sources.tar"
  cd "${sources##*/}"
  cmp "modern-ime_$upstream.orig.tar.xz" "$release/$base.tar.xz"
  for descriptor in *.dsc; do
    dpkg-source -x "$descriptor" "$work/${descriptor%.dsc}"
  done
}

assemble
