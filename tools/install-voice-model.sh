#!/usr/bin/env bash
set -euo pipefail
umask 077

runtime_id=sherpa-onnx-v1.13.2
model_id=sherpa-onnx-streaming-zipformer-zh-int8-2025-06-30
model_sha256=5a2832047ea1f97dd0dc595b816c230c4bafad65cfc0341fa57517cadc50afd0
vad_sha256=9e2449e1087496d8d4caba907f23e0bd3f78d91fa552479bb9c23ac09cbb1fd6
punctuation_id=sherpa-onnx-punct-ct-transformer-zh-en-vocab272727-2024-04-12-int8
punctuation_sha256=c0d5aa5f8eeb686032345e180bedf39319dc2e0556781c6264bcadba8328a6e1
download_root=https://github.com/k2-fsa/sherpa-onnx/releases/download
data_home="${XDG_DATA_HOME:-}"
if [[ $data_home != /* ]]; then data_home="$HOME/.local/share"; fi
data_home="$data_home/modern-ime"
model_root="$data_home/models"
runtime_root="$data_home/runtime"
temp_root=
previous_root=
operation_pid=
staged=()
targets=()
touched=0

main() {
  select_runtime
  prepare_directories
  write_manifests
  stage_component '1/4 语音运行时' "$runtime_root/$runtime_id" runtime runtime.json \
    "v1.13.2/$runtime_archive" "$runtime_sha256" "$runtime_bytes"
  stage_component '2/4 普通话识别模型' "$model_root/$model_id" asr model.json \
    "asr-models/$model_id.tar.bz2" "$model_sha256" 132634597
  stage_component '3/4 语音活动检测模型' "$model_root/silero-vad" vad model.json \
    'asr-models/silero_vad.onnx' "$vad_sha256" 643854
  stage_component '4/4 中英文标点模型' "$model_root/$punctuation_id" punctuation model.json \
    "punctuation-models/$punctuation_id.tar.bz2" "$punctuation_sha256" 64717756
  publish_components
  printf '离线语音组件已安装并通过校验。\n'
}

select_runtime() {
  case $(uname -m) in
    x86_64)
      runtime_archive="$runtime_id-linux-x64-shared-no-tts-lib.tar.bz2"
      runtime_bytes=8522001
      runtime_sha256=1c66f4ec57cbf6a608f09e373796346943702251f75d08c45e8f47345a960ee6
      onnx_sha256=88468d42d3381c18a7bd3f99a01f07293ff8c9e38f71fd5bcc5fa08c101d31bf
      c_sha256=33e09c24dabb94f749cae7f97d9dd3317944695dd68a6c09d316a863b81ea011
      cxx_sha256=9150abeaa8916b0fa82874413ae021dc39682edf8e66fbc3fb6c12d3ff51de46
      ;;
    aarch64)
      runtime_archive="$runtime_id-linux-aarch64-shared-cpu-lib.tar.bz2"
      runtime_bytes=11688458
      runtime_sha256=44449a83f19649b2466c97b4d2df57c158dbede6e1e044f6519cf297df17585c
      onnx_sha256=7b31d696ba5020ae72c967e499e802af8123778f1540237bff155db15fe0d7d7
      c_sha256=a216b4031a0e0c8b89ddcf0899dac11b9619ae1f89463da705fd9c68d298bdd6
      cxx_sha256=8f3ae48680b82623cca522b7a30ca55b0dca0581c1d52a50408cf0293e109014
      ;;
    *)
      printf '当前语音运行时只支持 x86_64 和 ARM64。\n' >&2
      exit 2
      ;;
  esac
}

prepare_directories() {
  local dir
  for dir in "$data_home" "$model_root" "$runtime_root"; do
    [[ ! -L $dir ]] && mkdir -p -- "$dir" && [[ -O $dir ]] && chmod 700 -- "$dir" || exit 5
  done
  exec 9<"$data_home"
  flock -n 9 || exit 3
  temp_root=$(mktemp -d "$data_home/.voice-install.XXXXXXXX") || exit 5
  trap cleanup EXIT
  trap 'exit 130' INT TERM HUP
}

cleanup() {
  local i previous
  if [[ -n $operation_pid ]]; then
    kill "$operation_pid" 2>/dev/null || true
    wait "$operation_pid" 2>/dev/null || true
  fi
  for ((i = touched - 1; i >= 0; --i)); do
    previous="$previous_root/${staged[i]##*/}"
    if [[ ! -e ${staged[i]} ]]; then
      mv -T -- "${targets[i]}" "${staged[i]}" || continue
    fi
    if [[ -e $previous || -L $previous ]]; then
      mv -T -- "$previous" "${targets[i]}" || true
    fi
  done
  if [[ -n $previous_root ]]; then rmdir -- "$previous_root" 2>/dev/null || true; fi
  rm -rf -- "$temp_root"
}

write_manifests() {
  cat > "$temp_root/runtime.json" <<EOF
{"format":"modern-ime-runtime","sherpa_onnx_version":"1.13.2","archive_sha256":"$runtime_sha256","source":"https://github.com/k2-fsa/sherpa-onnx/releases/tag/v1.13.2","license":"Apache-2.0","onnxruntime_license":"MIT"}
EOF
  cat > "$temp_root/asr.json" <<EOF
{"format":"modern-ime-model","id":"$model_id","kind":"transducer","modeling_unit":"cjkchar","supports_hotwords":true,"files":{"encoder":"encoder.int8.onnx","decoder":"decoder.onnx","joiner":"joiner.int8.onnx","tokens":"tokens.txt"},"sherpa_onnx_version":"1.13.2","archive_sha256":"$model_sha256","source":"https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models","upstream":"https://huggingface.co/yuekai/icefall-asr-multi-zh-hans-zipformer-large","license":"REVIEW_REQUIRED"}
EOF
  cat > "$temp_root/vad.json" <<EOF
{"format":"modern-ime-model","id":"silero-vad","sha256":"$vad_sha256","source":"https://github.com/k2-fsa/sherpa-onnx/releases/tag/asr-models","upstream":"https://github.com/snakers4/silero-vad","license":"MIT"}
EOF
  cat > "$temp_root/punctuation.json" <<EOF
{"format":"modern-ime-model","id":"$punctuation_id","archive_sha256":"$punctuation_sha256","source":"https://github.com/k2-fsa/sherpa-onnx/releases/tag/punctuation-models","upstream":"https://modelscope.cn/models/iic/punc_ct-transformer_zh-cn-common-vocab272727-pytorch/summary","license":"Apache-2.0"}
EOF
}

# Check unpacked bytes independently of the local manifest, including on offline reruns.
write_checksums() {
  case "$1" in
    runtime)
      cat <<EOF
$onnx_sha256  lib/libonnxruntime.so
$c_sha256  lib/libsherpa-onnx-c-api.so
$cxx_sha256  lib/libsherpa-onnx-cxx-api.so
EOF
      ;;
    asr)
      cat <<'EOF'
06522ad63cec0fdf6809f4e1db9bb4f7d710c34582e3b35db62ac60eccafac7e  decoder.onnx
5ac51e27981bb4dab01bb9be4958453ba50c3b61c063ddda0eab23fd3671aa4f  encoder.int8.onnx
b34584dc6f561089e1d747fedebb3765f2caa72c927ef54d7ca55e5ae40a814b  joiner.int8.onnx
6193c7ea1c96d0d9a1e9652789b40d13a8a913b434a5451e93158f5a09fd6652  tokens.txt
EOF
      ;;
    vad) printf '%s  silero_vad.onnx\n' "$vad_sha256" ;;
    punctuation) printf '%s  model.int8.onnx\n' 65a3fb9f5ad7bfb96bf69e0dc4481df97f6ee60513c1d94ce981ba6effd524b1 ;;
  esac
}

verify_component() (
  local target=$1 key=$2 file
  [[ -d $target && ! -L $target ]] || return 1
  cd -- "$target" || return 1
  if [[ $key == runtime && -L lib ]]; then return 1; fi
  while read -r _ file; do
    [[ -f $file && ! -L $file ]] || return 1
  done < "$temp_root/$key.sha256"
  sha256sum --check --status "$temp_root/$key.sha256"
)

stage_component() {
  local label=$1 target=$2 key=$3 manifest=$4 remote=$5 hash=$6 bytes=$7
  local stage="$temp_root/$key" archive="$temp_root/$key.tar.bz2"
  printf '%s · 正在校验本地文件…\n' "$label"
  write_checksums "$key" > "$temp_root/$key.sha256"
  if verify_component "$target" "$key"; then
    if [[ -f $target/$manifest && ! -L $target/$manifest ]] && cmp -s "$temp_root/$key.json" "$target/$manifest"; then
      return
    fi
    staged+=("$temp_root/$key.json")
    targets+=("$target/$manifest")
    return
  fi

  mkdir -- "$stage" || exit 5
  if [[ $key == vad ]]; then
    download "$label" "$remote" "$hash" "$bytes" "$stage/silero_vad.onnx"
  else
    download "$label" "$remote" "$hash" "$bytes" "$archive"
    printf '%s · 正在解压…\n' "$label"
    extract_archive "$archive" "$stage"
    rm -- "$archive"
  fi
  verify_component "$stage" "$key" || exit 4
  mv -T -- "$temp_root/$key.json" "$stage/$manifest" || exit 5
  staged+=("$stage")
  targets+=("$target")
}

extract_archive() {
  local status=0
  # Keep Bash responsive to termination when the settings window closes mid-extraction.
  tar -xjf "$1" -C "$2" --strip-components=1 --no-same-owner --no-same-permissions 9<&- &
  operation_pid=$!
  wait "$operation_pid" || status=$?
  operation_pid=
  if (( status != 0 )); then exit 5; fi
}

download() {
  local label=$1 remote=$2 hash=$3 bytes=$4 file=$5 progress=-1 current=0 status=0
  curl --disable --fail --silent --show-error --location --proto '=https' --proto-redir '=https' \
    --connect-timeout 15 --speed-limit 1024 --speed-time 45 --max-time 1200 \
    --retry 3 --retry-delay 2 --retry-all-errors --output "$file" "$download_root/$remote" 9<&- &
  operation_pid=$!
  while kill -0 "$operation_pid" 2>/dev/null; do
    current=$(stat -c %s -- "$file" 2>/dev/null || printf 0)
    current=$((current * 100 / bytes))
    if (( current != progress && current <= 100 )); then
      printf '%s · 正在下载 %d%%\n' "$label" "$current"
      progress=$current
    fi
    sleep 0.5
  done
  wait "$operation_pid" || status=$?
  operation_pid=
  if (( status == 23 )); then exit 5; fi
  if (( status != 0 )); then exit 6; fi
  printf '%s · 正在校验下载内容…\n' "$label"
  [[ $(sha256sum < "$file") == "$hash  -" ]] || exit 4
}

publish_components() {
  local i
  if (( ${#targets[@]} == 0 )); then return; fi
  previous_root=$(mktemp -d "$data_home/.voice-previous.XXXXXXXX") || exit 5
  for i in "${!targets[@]}"; do
    touched=$((i+1))
    if [[ -e ${targets[i]} || -L ${targets[i]} ]]; then
      mv -T -- "${targets[i]}" "$previous_root/${staged[i]##*/}" || exit 5
    fi
    mv -T -- "${staged[i]}" "${targets[i]}" || exit 5
  done
  touched=0
}

main
