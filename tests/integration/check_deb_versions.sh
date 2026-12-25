#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/../.."
# shellcheck source=tools/source-common.sh
source tools/source-common.sh

check_invalid_metadata() {
  local run_number=$1 sha=$2
  if GITHUB_RUN_NUMBER=$run_number GITHUB_SHA=$sha modern_ime_deb_version "$base_version" u2404 >/dev/null 2>&1; then
    printf 'Accepted invalid preview metadata (run: %s, SHA: %s).\n' "$run_number" "$sha" >&2
    return 1
  fi
}

base_version=0.5.0~rc1-1
head=$(git rev-parse --verify HEAD)
tag_24=$(GITHUB_ACTIONS=true GITHUB_REF_TYPE=tag GITHUB_RUN_NUMBER=10 GITHUB_SHA=$head \
  modern_ime_deb_version "$base_version" u2404)
tag_26=$(GITHUB_ACTIONS=true GITHUB_REF_TYPE=tag modern_ime_deb_version "$base_version" u2604)
stable_24=$(GITHUB_ACTIONS=true GITHUB_REF_TYPE=tag modern_ime_deb_version 0.5.0-1 u2404)
local_24=$(GITHUB_ACTIONS=false modern_ime_deb_version "$base_version" u2404)
[[ $tag_24 == "$base_version~u2404r1" && $local_24 == "$tag_24" ]]

export GITHUB_ACTIONS=true GITHUB_REF_TYPE=branch GITHUB_SHA=$head
preview_24=$(GITHUB_RUN_NUMBER=10 modern_ime_deb_version "$base_version" u2404)
preview_26=$(GITHUB_RUN_NUMBER=9 modern_ime_deb_version "$base_version" u2604)
rebuild=$(GITHUB_RUN_NUMBER=10 GITHUB_RUN_ATTEMPT=2 modern_ime_deb_version "$base_version" u2404)
[[ $preview_24 == "$tag_24~ci.10.g${head:0:12}" && $rebuild == "$preview_24" ]]
dpkg --compare-versions "$(GITHUB_RUN_NUMBER=9 modern_ime_deb_version "$base_version" u2404)" lt "$preview_24"
dpkg --compare-versions "$preview_24" lt "$tag_24"
dpkg --compare-versions "$preview_24" lt "$preview_26"
dpkg --compare-versions "$preview_26" lt "$tag_26"
dpkg --compare-versions "$tag_24" lt "$tag_26"
dpkg --compare-versions "$tag_26" lt "$stable_24"

check_invalid_metadata '' "$head"
check_invalid_metadata 0 "$head"
check_invalid_metadata 01 "$head"
check_invalid_metadata '2~' "$head"
check_invalid_metadata 2 ''
check_invalid_metadata 2 "${head:0:12}"
check_invalid_metadata 2 0000000000000000000000000000000000000000
