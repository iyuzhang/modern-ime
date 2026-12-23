#!/usr/bin/env bash
set -euo pipefail

[[ $# == 1 && $1 == small ]] || exit 4
printf 'Mock offline voice model installed.\n'
