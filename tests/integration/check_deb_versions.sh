#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/../.."
# shellcheck source=tools/source-common.sh
source tools/source-common.sh

unset MODERN_IME_PREVIEW
base_version=0.5.0~rc1-1
head=0123456789abcdef0123456789abcdef01234567
tag_24=$(modern_ime_deb_version "$base_version" u2404)
tag_26=$(modern_ime_deb_version "$base_version" u2604)
stable_24=$(modern_ime_deb_version 0.5.0-1 u2404)
[[ $tag_24 == "$base_version~u2404r1" ]]

preview_24=$(MODERN_IME_PREVIEW=10.g$head modern_ime_deb_version "$base_version" u2404)
preview_26=$(MODERN_IME_PREVIEW=9.g$head modern_ime_deb_version "$base_version" u2604)
[[ $preview_24 == "$tag_24~ci.10.g${head:0:12}" ]]
dpkg --compare-versions "$(MODERN_IME_PREVIEW=9.g$head modern_ime_deb_version "$base_version" u2404)" lt "$preview_24"
dpkg --compare-versions "$preview_24" lt "$tag_24"
dpkg --compare-versions "$preview_24" lt "$preview_26"
dpkg --compare-versions "$preview_26" lt "$tag_26"
dpkg --compare-versions "$tag_24" lt "$tag_26"
dpkg --compare-versions "$tag_26" lt "$stable_24"

for invalid in "0.g$head" "01.g$head" "2~.g$head" "2.g" "2.g${head:0:12}" "2.g${head}/"; do
  if MODERN_IME_PREVIEW=$invalid modern_ime_deb_version "$base_version" u2404 >/dev/null 2>&1; then
    printf 'Accepted invalid preview metadata %s.\n' "$invalid" >&2
    exit 1
  fi
done
