#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
# shellcheck source=tools/user-install-common.sh
source "$project_root/tools/user-install-common.sh"
build_dir=${1:-"$project_root/build-user"}
staging=
backup=
pending=
changed=()

main() {
  modern_ime_user_paths
  check_package
  modern_ime_lock_deployment
  build_and_test
  staging=$(mktemp -d)
  trap cleanup EXIT
  trap 'exit 130' INT TERM HUP
  DESTDIR="$staging" cmake --install "$build_dir"
  check_package
  deploy
  changed=()
  modern_ime_refresh_desktop
  exec 8<&-
  printf 'Installed Modern IME for this user.\n'
  printf 'On GNOME Wayland, open "%s/bin/modern-ime-settings" before signing out.\n' "$prefix"
  printf 'To keep your keyboard layouts and input methods, choose Diagnostics → Keep GNOME input sources if available.\n'
  printf 'Sign out and back in to load the Fcitx 5 add-on.\n'
  if [[ -n $backup ]]; then printf 'Previous program files are in %s.\n' "$backup"; fi
  if [[ ${MODERN_IME_INSTALL_MODEL:-0} == 1 ]]; then "$project_root/tools/install-voice-model.sh"; fi
}

check_package() {
  if modern_ime_package_present; then
    printf 'Modern IME is installed by the system package manager. Remove the package before switching to a user installation.\n' >&2
    exit 1
  fi
}

build_and_test() {
  cmake -S "$project_root" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX:PATH="$prefix" -DCMAKE_INSTALL_LIBDIR:STRING=lib \
    -DCMAKE_INSTALL_BINDIR:STRING=bin -DCMAKE_INSTALL_DATADIR:PATH="$data_home" \
    -DCMAKE_INSTALL_MANDIR:PATH="$data_home/man" \
    -DMODERN_IME_SYSTEMD_USER_UNIT_DIR:STRING="$data_home/systemd/user" \
    -DMODERN_IME_USER_INSTALL=ON -DMODERN_IME_ENABLE_DOWNLOADS=ON -DMODERN_IME_INSTALL_DOCS=OFF \
    -DMODERN_IME_INSTALL_TEST_TOOLS=OFF -DBUILD_TESTING=ON
  cmake --build "$build_dir" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-$(nproc)}"
  ctest --test-dir "$build_dir" --output-on-failure --no-tests=error
}

deploy() {
  local target dir
  local -a files
  mapfile -t files < <(modern_ime_user_files)
  for target in "${files[@]}"; do
    if [[ ! -f $staging$target || -L $target || ( -e $target && ! -f $target ) ]]; then
      printf 'Cannot safely replace %s.\n' "$target" >&2
      exit 1
    fi
  done
  umask 077
  dir="$data_home/modern-ime"
  [[ ! -L $dir ]] && mkdir -p -- "$dir" && [[ -O $dir ]] && chmod 700 -- "$dir" || exit 1
  for target in "${files[@]}"; do
    dir=$(dirname "$target")
    mkdir -p -- "$dir"
    if [[ -f $target ]]; then
      if [[ -z $backup ]]; then backup=$(mktemp -d "$state_home/modern-ime/previous.XXXXXXXX"); fi
      mkdir -p -- "$backup$dir"
      cp -p -- "$target" "$backup$target"
    fi
    pending=$(mktemp "$dir/.modern-ime.XXXXXXXX")
    cp -p -- "$staging$target" "$pending"
    changed+=("$target")
    mv -fT -- "$pending" "$target"
    pending=
  done
}

cleanup() {
  local target
  if [[ -n $pending ]]; then rm -f -- "$pending"; fi
  for target in "${changed[@]}"; do
    if [[ -n $backup && -f $backup$target ]]; then
      cp -p --remove-destination -- "$backup$target" "$target" || true
    else
      rm -f -- "$target"
    fi
  done
  rm -rf -- "$staging"
}

main
