#!/usr/bin/env bash

# Explains the difference between an upstream tarball and a Debian source package.
modern_ime_require_packaging() {
  if [[ ! -f $1/debian/changelog || ! -f $1/debian/control ]]; then
    printf '%s\n' 'Missing debian/ packaging. Use a Git checkout or extract the Debian source package with dpkg-source -x.' >&2
    return 2
  fi
}

# Keeps suite upgrades ordered and official packages ahead of their previews.
modern_ime_deb_version() {
  local version="$1~${2}r1" head
  if [[ ${GITHUB_ACTIONS:-} == true && ${GITHUB_REF_TYPE:-} != tag ]]; then
    if [[ ! ${GITHUB_RUN_NUMBER:-} =~ ^[1-9][0-9]*$ ]]; then
      printf '%s\n' 'GITHUB_RUN_NUMBER must be a positive integer.' >&2
      return 2
    fi
    if [[ ! ${GITHUB_SHA:-} =~ ^[0-9a-f]{40}$ ]]; then
      printf '%s\n' 'GITHUB_SHA must be a full commit SHA.' >&2
      return 2
    fi
    # Use the checked-out merge commit for pull_request runs.
    if ! head=$(git -c safe.directory="$PWD" rev-parse --verify HEAD) || [[ $head != "$GITHUB_SHA" ]]; then
      printf '%s\n' 'Checked-out HEAD must match GITHUB_SHA.' >&2
      return 2
    fi
    version+="~ci.${GITHUB_RUN_NUMBER}.g${head:0:12}"
  fi
  printf '%s\n' "$version"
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
