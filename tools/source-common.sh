#!/usr/bin/env bash

# Explains the difference between an upstream tarball and a Debian source package.
modern_ime_require_packaging() {
  if [[ ! -f $1/debian/changelog || ! -f $1/debian/control ]]; then
    printf '%s\n' 'Missing debian/ packaging. Use a Git checkout or extract the Debian source package with dpkg-source -x.' >&2
    return 2
  fi
}

# Stages tracked files from a checkout or paths from a clean source export.
modern_ime_stage_source() {
  local dest=$1
  local files=(CMakeLists.txt LICENSE LICENSES CITATION.cff CHANGELOG.md CONTRIBUTING.md README.md README.en.md
               PRIVACY.md SECURITY.md THIRD_PARTY.md assets cmake data docs src tests tools)
  local path
  for path in .clang-format packaging/fedora; do
    if [[ -e $path ]]; then files+=("$path"); fi
  done
  if [[ ${2:-} == --with-debian ]]; then files+=(debian); fi
  mkdir "$dest"
  if [[ -e .git ]]; then
    git -c safe.directory="$PWD" ls-files --cached -z -- "${files[@]}" \
        | tar -cf - --null -T - | tar -xf - -C "$dest"
  else
    tar --exclude-vcs --exclude='__pycache__' --exclude='*.pyc' --exclude='debian/build' \
        --exclude='debian/modern-ime' --exclude='debian/.debhelper' -cf - "${files[@]}" \
        | tar -xf - -C "$dest"
  fi
}

# Keeps identical archive metadata and XZ output across build hosts.
modern_ime_archive_source() {
  local source_dir=$1 archive=$2 epoch=$3
  tar --sort=name --mtime="@$epoch" --owner=0 --group=0 --numeric-owner \
      --mode=u+rwX,go+rX,go-w --exclude="$source_dir/debian" -cf - "$source_dir" \
      | xz --threads=1 --check=crc64 -6 > "$archive"
}
