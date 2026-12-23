#!/usr/bin/env bash
set -euo pipefail

[[ $1 == small ]] || exit 4
if (( $# != 1 )); then
  [[ $# == 3 && $2 == --from-dir && $3 == '/tmp/语音文件夹 & test' ]] || exit 4
fi
printf 'Mock offline voice model installed.\n'
