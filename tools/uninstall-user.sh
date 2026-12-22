#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=tools/user-install-common.sh
source "$script_dir/user-install-common.sh"
modern_ime_user_paths
if [[ -d $state_home/modern-ime ]]; then modern_ime_lock_deployment; fi

while IFS= read -r file; do rm -f -- "$file"; done < <(modern_ime_user_files)
modern_ime_cleanup_legacy

# Older source installations also copied test programs and upstream documentation.
rm -f -- "$prefix/bin/modern-ime-"{asr-smoke,latency-benchmark}
docs="$prefix/share/doc/modern-ime"
rm -f -- "$docs"/{README.md,README.en.md,CONTRIBUTING.md,CHANGELOG.md,LICENSE,copyright}
rm -f -- "$docs/docs"/{architecture.md,development.md,status.md,usage.md}
rm -f -- "$docs/docs/images"/{appearance.png,candidate-motion.gif,mixed-input.gif,mixed-input.png,pinyin-candidates.jpg,starlight-theme.jpg,themes-showcase.png,voice-recognition.jpg}
modern_ime_refresh_desktop
printf 'Removed user programs. Your Fcitx profile, dictionaries, settings and system packages are unchanged.\n'
printf 'Sign out and back in to finish unloading the previous version.\n'
