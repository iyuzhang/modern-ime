#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=tools/user-install-common.sh
source "$script_dir/user-install-common.sh"
modern_ime_user_paths
if [[ -d $state_home/modern-ime ]]; then modern_ime_lock_deployment; fi

while IFS= read -r file; do rm -f -- "$file"; done < <(modern_ime_user_files)
modern_ime_refresh_desktop
printf 'Removed user programs. Your Fcitx profile, dictionaries, settings and system packages are unchanged.\n'
printf 'Sign out and back in to finish unloading the input method.\n'
