#!/usr/bin/env bash
set -euo pipefail

model=wenetspeech-zipformer-small
punctuation=sherpa-onnx-punct-ct-transformer-zh-en-vocab272727-2024-04-12-int8
runtime=sherpa-onnx-v2.0.4

run_isolated() {
  local script_dir assets
  script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
  assets=$(realpath -e -- "$1")
  # All mutations are inside tmpfs, even when the installer is killed during a download.
  exec bwrap --unshare-all --die-with-parent --new-session --clearenv \
    --ro-bind /usr /usr --ro-bind /etc /etc --symlink usr/lib /lib --symlink usr/lib64 /lib64 --symlink usr/bin /bin \
    --dev /dev --proc /proc --tmpfs /tmp --dir /tmp/home --dir /tmp/bin \
    --setenv HOME /tmp/home --setenv XDG_DATA_HOME '/tmp/model data' \
    --setenv PATH /tmp/bin:/usr/bin:/bin --setenv LC_ALL C.UTF-8 \
    --ro-bind "$assets/runtime/$runtime" "/fixtures/runtime/$runtime" \
    --ro-bind "$assets/models/$model" "/fixtures/models/$model" \
    --ro-bind "$assets/models/$punctuation" "/fixtures/models/$punctuation" \
    --ro-bind "$assets/models/silero-vad" /fixtures/models/silero-vad \
    --ro-bind "$script_dir/../../tools/install-voice-model.sh" /tmp/install.sh \
    --ro-bind "$script_dir/run_voice_installer_smoke.sh" /tmp/test.sh --chdir /tmp \
    /usr/bin/bash /tmp/test.sh --isolated
}

mock_downloads() {
  cat > /tmp/bin/curl <<'CURL'
#!/usr/bin/env bash
set -euo pipefail
printf '%s\n' "${!#}" >> /tmp/requests
while [[ $1 != --output ]]; do shift; done
case "${CURL_MODE:-offline}" in
  offline) exit 7 ;;
  disk-full) exit 23 ;;
  corrupt) printf 'broken download' > "$2" ;;
  valid) cp /fixtures/models/silero-vad/silero_vad.onnx "$2" ;;
  tokens) cp /fixtures/models/wenetspeech-zipformer-small/tokens.txt "$2" ;;
  blocked) echo "$$" > /tmp/pending; exec sleep 60 ;;
esac
CURL
  chmod +x /tmp/bin/curl
}

expect_exit() {
  local code=$1 mode=${2:-offline} result=0
  CURL_MODE=$mode bash /tmp/install.sh "${3:-small}" > /tmp/output 2>&1 || result=$?
  if (( result != code )); then
    cat /tmp/output >&2
    printf 'Expected exit %d, got %d during %s\n' "$code" "$result" "$mode" >&2
    exit 1
  fi
  [[ -z $(find "$base" -maxdepth 1 -name '.voice-install.*' -print -quit) ]]
}

check_interruption() {
  local pid status=0
  CURL_MODE=blocked bash /tmp/install.sh small > /tmp/output 2>&1 &
  pid=$!
  for _ in {1..150}; do
    if [[ -s /tmp/pending ]]; then break; fi
    sleep 0.04
  done
  [[ -s /tmp/pending ]]
  kill -TERM "$pid"
  wait "$pid" || status=$?
  [[ $status == 130 ]]
  if kill -0 "$(cat /tmp/pending)" 2>/dev/null; then
    printf 'The download was still running after cancellation.\n' >&2
    exit 1
  fi
  [[ -z $(find "$base" -maxdepth 1 -name '.voice-install.*' -print -quit) ]]
}

check_rollback() {
  cat > /tmp/bin/mv <<'MOVE'
#!/usr/bin/env bash
set -euo pipefail
# Fail while publishing VAD, after the new ASR manifest has already been published.
if [[ ${@: -2:1} == */.voice-install.*/vad && ${@: -1} == */models/silero-vad ]]; then exit 1; fi
exec /usr/bin/mv "$@"
MOVE
  chmod +x /tmp/bin/mv
  expect_exit 5 valid
  rm /tmp/bin/mv
}

check_offline_import() {
  local dir='/tmp/Speech files' installed='/tmp/Offline install' rc=0
  local base="$installed/modern-ime"
  local vad=models/silero-vad/silero_vad.onnx
  cp -a --no-preserve=ownership /fixtures "$dir"
  printf 'ignore' > "$dir/models/$model/model.json"
  printf 'do not copy' > "$dir/runtime/$runtime/lib/extra.so"
  printf 'bad' > "$dir/$vad"
  XDG_DATA_HOME=$installed bash /tmp/install.sh small --from-dir "$dir" > /tmp/output 2>&1 || rc=$?
  [[ $rc == 4 && ! -e $base/runtime/$runtime && ! -e $base/models/$model && ! -e /tmp/requests ]]
  rm "$dir/$vad"
  ln -s "/fixtures/$vad" "$dir/$vad"
  rc=0
  XDG_DATA_HOME=$installed bash /tmp/install.sh small --from-dir "$dir" > /tmp/output 2>&1 || rc=$?
  [[ $rc == 4 && ! -e $base/models/$model && ! -e /tmp/requests ]]
  rm "$dir/$vad"
  cp "/fixtures/$vad" "$dir/$vad"
  XDG_DATA_HOME=$installed bash /tmp/install.sh small --from-dir "$dir" > /tmp/output
  [[ ! -e $base/runtime/$runtime/lib/extra.so && ! -e /tmp/requests ]]
  cmp "$base/models/$model/model.json" /tmp/known-manifest
  cmp "$base/$vad" "/fixtures/$vad"
  XDG_DATA_HOME=$installed bash /tmp/install.sh small > /tmp/output
  [[ ! -e /tmp/requests ]]
}

verify_installer() {
  local base="$XDG_DATA_HOME/modern-ime"
  local manifest="$base/models/$model/model.json" vad="$base/models/silero-vad/silero_vad.onnx"
  mkdir -p "$base"
  cp -a --no-preserve=ownership /fixtures/. "$base"
  mock_downloads
  expect_exit 0
  [[ $(stat -c %a "$base") == 700 ]]
  cp "$manifest" /tmp/known-manifest
  printf 'invalid' > "$manifest"
  expect_exit 0
  cmp /tmp/known-manifest "$manifest"
  [[ ! -e /tmp/requests ]]

  exec 8<"$base"
  flock -n 8
  expect_exit 3
  flock -u 8

  printf 'old manifest' > "$manifest"
  printf 'old VAD' > "$vad"
  expect_exit 6 offline
  expect_exit 5 disk-full
  expect_exit 4 corrupt
  check_interruption
  check_rollback
  [[ $(cat "$manifest") == 'old manifest' && $(cat "$vad") == 'old VAD' ]]
  expect_exit 0 valid
  cmp /tmp/known-manifest "$manifest"
  cmp /fixtures/models/silero-vad/silero_vad.onnx "$vad"
  [[ $(wc -l < /tmp/requests) == 6 ]]
  if grep -Fvxq 'https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/silero_vad.onnx' /tmp/requests; then
    printf 'The installer attempted to fetch an undamaged component.\n' >&2
    exit 1
  fi
  local tokens="$base/models/$model/tokens.txt"
  local small=https://huggingface.co/k2-fsa/icefall-asr-zipformer-wenetspeech-streaming-small
  local large=https://huggingface.co/k2-fsa/icefall-asr-zipformer-wenetspeech-streaming-large
  rm /tmp/requests
  printf 'broken tokens' > "$tokens"
  expect_exit 0 tokens
  cmp "$tokens" "/fixtures/models/$model/tokens.txt"
  [[ $(cat /tmp/requests) == "$small/resolve/26e0e0501af3b8b32da2e2a600ae350e114111d2/data/lang_char/tokens.txt" ]]
  rm /tmp/requests
  local rc=0
  bash /tmp/install.sh > /tmp/output 2>&1 || rc=$?
  [[ $rc == 6 ]]
  [[ $(cat /tmp/requests) == "$large/resolve/1fceb9230a3d8e25103a7952db4cdb0b3eb7f988/exp/encoder-epoch-12-avg-2-chunk-16-left-256.int8.onnx" ]]
  [[ ! -e $base/models/wenetspeech-zipformer-large ]]
  rm /tmp/requests
  expect_exit 0
  [[ ! -e /tmp/requests ]]
  check_offline_import
  printf 'Offline import, verification, lock, repair, cancellation, failure cleanup and rollback passed.\n'
}

if [[ $# != 1 ]]; then
  printf 'usage: %s MODEL_DATA_DIRECTORY\n' "$0" >&2
  exit 64
fi
if [[ $1 != --isolated ]]; then run_isolated "$1"; fi
[[ ${BASH_SOURCE[0]} == /tmp/test.sh && $PWD == /tmp && ${XDG_DATA_HOME:-} == '/tmp/model data' && -d /fixtures ]]
verify_installer
