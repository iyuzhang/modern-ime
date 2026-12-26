#!/usr/bin/env bash
set -euo pipefail
umask 077

runtime_id=sherpa-onnx-v2.0.4
tokens_sha256=8b294db9045d6e5f94647f4c1eec1af4da143a75053c399611444b378ff966ac
vad_sha256=9e2449e1087496d8d4caba907f23e0bd3f78d91fa552479bb9c23ac09cbb1fd6
punctuation_id=sherpa-onnx-punct-ct-transformer-zh-en-vocab272727-2024-04-12-int8
punctuation_sha256=c0d5aa5f8eeb686032345e180bedf39319dc2e0556781c6264bcadba8328a6e1
download_root=https://github.com/k2-fsa/sherpa-onnx/releases/download
data_home="${XDG_DATA_HOME:-}"
if [[ $data_home != /* ]]; then data_home="$HOME/.local/share"; fi
data_home="$data_home/modern-ime"
model_root=
runtime_root=
import_dir=
export_dir=
transfer_root=
temp_root=
previous_root=
operation_pid=
staged=()
targets=()
touched=0

main() {
  parse_options "$@"
  prepare_directories
  write_manifests
  stage_component '1/4 语音运行时' "$runtime_root/$runtime_id" runtime runtime.json \
    "$download_root/v2.0.4/$runtime_archive" "$runtime_sha256" "$runtime_bytes"
  stage_component '2/4 普通话识别模型' "$model_root/$model_id" asr model.json
  stage_component '3/4 语音活动检测模型' "$model_root/silero-vad" vad model.json \
    "$download_root/asr-models/silero_vad.onnx" "$vad_sha256" 643854
  stage_component '4/4 中英文标点模型' "$model_root/$punctuation_id" punctuation model.json \
    "$download_root/punctuation-models/$punctuation_id.tar.bz2" "$punctuation_sha256" 64717756
  publish_components
  if [[ -n $export_dir ]]; then
    mv -nT -- "$data_home" "$export_dir" && [[ ! -e $data_home ]] || exit 5
    printf '已准备好语音组件。请在目标电脑上使用 --from-dir 导入。\n'
    return
  fi
  printf '离线语音组件已安装并通过校验。\n'
}

parse_options() {
  local arch
  arch=$(uname -m)
  if [[ ${1-} == --help || ${1-} == -h ]]; then usage 0; fi
  select_model "${1-large}"
  if (( $# > 1 )); then
    [[ -n ${3-} ]] || usage
    case "$2" in
      --from-dir)
        (( $# == 3 )) || usage
        [[ -d $3 && ! -L $3 ]] || exit 4
        import_dir=$(realpath -e -- "$3") || exit 4
        ;;
      --prepare)
        (( $# <= 4 )) || usage
        export_dir=${3%/}
        [[ -n $export_dir ]] || usage
        arch=${4-$arch}
        ;;
      *) usage ;;
    esac
  fi
  select_runtime "$arch"
}

select_model() {
  local size=$1
  case "$size" in
    small)
      revision=26e0e0501af3b8b32da2e2a600ae350e114111d2
      encoder_bytes=26246290
      encoder_sha256=da5009f42dd5af5a26cca798cd9365aafcd5fd85e377df1fcc8a75624ebc2108
      decoder_sha256=53aee85802b4d57237457382aa92ceb18811b3333650ef008e3864be59abf7ff
      joiner_sha256=478a56c0d7bc25eaee4f70af5909f836a910da1bae19d41c669a0863e5fee05a
      ;;
    large)
      revision=1fceb9230a3d8e25103a7952db4cdb0b3eb7f988
      encoder_bytes=154921677
      encoder_sha256=3db7066751abc6550f4720d983751eea967c58dfc9d63a28f83ee2aba79fccba
      decoder_sha256=42cd6ca00529e2e5318e041274b91e38ecc3d8a6c1dd047eae81dce20aabf027
      joiner_sha256=fc77c72fdecfe4df6a54be31f1927ea38b76a3476047477cad1afe713cbfec55
      ;;
    *) usage ;;
  esac
  model_id="wenetspeech-zipformer-$size"
  model_repo="https://huggingface.co/k2-fsa/icefall-asr-zipformer-wenetspeech-streaming-$size"
}

usage() {
  printf 'Usage: %s [large|small] [--prepare NEW_DIR [x86_64|aarch64] | --from-dir DIR]\n' "$0" >&2
  printf '  --prepare    Download and verify components in a new folder without installing.\n' >&2
  printf '  --from-dir   Install verified files from a prepared folder without network access.\n' >&2
  exit "${1:-64}"
}

select_runtime() {
  case "$1" in
    x86_64)
      runtime_archive="$runtime_id-linux-x64-shared-no-tts-lib.tar.bz2"
      runtime_bytes=10496079
      runtime_sha256=dcf27991f0c4becbc631087df6bb7459ebd9a87cbf7d92d5fbd4c77a7ba61293
      onnx_sha256=4b3607aebd1784b26b6f9b20e4bd974c7ab8287043e4d095cb7d2cb40b5e566e
      c_sha256=a01f09f095921f3c920d4ab9034d91a8517970741eac6e818fbb8385ce921a3f
      cxx_sha256=31da55b5482009104eb615db7d5f19a9736adf354288a804ae6b29e540c02b94
      ;;
    aarch64)
      runtime_archive="$runtime_id-linux-aarch64-shared-cpu-lib.tar.bz2"
      runtime_bytes=13572156
      runtime_sha256=1d2aa0aa974438cca101bb7cbf54995bf305ac0f6992d058f2b3fe29b5c2008c
      onnx_sha256=cfc800d4438f15e8d9017521326776ca7117d8783cb847ccccc2fc61ac4d540f
      c_sha256=4bf81b30ff6d09d789bda03adb2aee16a00bcf80af258ff1715cb1d5557d7be0
      cxx_sha256=26cf892b67aec0a0abdce7b841c990ce4ef8cc7a99d587d476df57f65d3e4ca8
      ;;
    *)
      printf '当前语音运行时只支持 x86_64 和 ARM64。\n' >&2
      exit 2
      ;;
  esac
}

prepare_directories() {
  local dir
  trap cleanup EXIT
  trap 'exit 130' INT TERM HUP
  if [[ -n $export_dir ]]; then
    if [[ -e $export_dir || -L $export_dir ]]; then
      printf '准备目录已存在，请指定一个新目录。\n' >&2
      exit 5
    fi
    if [[ $export_dir != /* ]]; then export_dir="$PWD/$export_dir"; fi
    transfer_root=$(mktemp -d -- "$export_dir.partial.XXXXXXXX") || exit 5
    data_home="$transfer_root/components"
  fi
  model_root="$data_home/models"
  runtime_root="$data_home/runtime"
  for dir in "$data_home" "$model_root" "$runtime_root"; do
    [[ ! -L $dir ]] && mkdir -p -- "$dir" && [[ -O $dir ]] && chmod 700 -- "$dir" || exit 5
  done
  exec 9<"$data_home"
  flock -n 9 || exit 3
  if [[ -n $transfer_root ]]; then
    temp_root=$transfer_root/staging
    mkdir -- "$temp_root" || exit 5
  else
    temp_root=$(mktemp -d "$data_home/.voice-install.XXXXXXXX") || exit 5
  fi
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
  if [[ -n $temp_root ]]; then rm -rf -- "$temp_root"; fi
  if [[ -n $transfer_root ]]; then rm -rf -- "$transfer_root"; fi
}

write_manifests() {
  cat > "$temp_root/runtime.json" <<EOF
{"format":"modern-ime-runtime","sherpa_onnx_version":"2.0.4","archive_sha256":"$runtime_sha256","source":"https://github.com/k2-fsa/sherpa-onnx/releases/tag/v2.0.4","sherpa_onnx_license":"Apache-2.0","onnxruntime_license":"MIT","third_party_notices":"https://github.com/k2-fsa/sherpa-onnx/tree/v2.0.4"}
EOF
  cat > "$temp_root/asr.json" <<EOF
{"format":"modern-ime-model","id":"$model_id","kind":"transducer","modeling_unit":"cjkchar","supports_hotwords":true,"files":{"encoder":"encoder.int8.onnx","decoder":"decoder.onnx","joiner":"joiner.int8.onnx","tokens":"tokens.txt"},"sherpa_onnx_version":"2.0.4","sha256":{"encoder":"$encoder_sha256","decoder":"$decoder_sha256","joiner":"$joiner_sha256","tokens":"$tokens_sha256"},"source":"$model_repo/tree/$revision","license":"Apache-2.0"}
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
      cat <<EOF
$encoder_sha256  encoder.int8.onnx
$decoder_sha256  decoder.onnx
$joiner_sha256  joiner.int8.onnx
$tokens_sha256  tokens.txt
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
  local label=$1 target=$2 key=$3 manifest=$4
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
  if [[ -n $import_dir ]]; then
    import_component "$key" "$import_dir/${target#"$data_home"/}" "$stage"
  elif [[ $key == asr ]]; then
    stage_asr "$label" "$target" "$stage"
  elif [[ $key == vad ]]; then
    download "$label" "$5" "$6" "$7" "$stage/silero_vad.onnx"
  else
    download "$label" "$5" "$6" "$7" "$archive"
    printf '%s · 正在解压…\n' "$label"
    extract_archive "$archive" "$stage" "$key"
    rm -- "$archive"
  fi
  verify_component "$stage" "$key" || exit 4
  mv -T -- "$temp_root/$key.json" "$stage/$manifest" || exit 5
  staged+=("$stage")
  targets+=("$target")
}

import_component() {
  local key=$1 source=$2 stage=$3 file
  # Read only the pinned files. Never copy executable extras or trust an external manifest.
  if [[ -L ${source%/*} ]] || ! verify_component "$source" "$key"; then
    printf '离线文件与所选模型、系统架构或版本不符，请检查准备目录。\n' >&2
    exit 4
  fi
  if [[ $key == runtime ]]; then mkdir -- "$stage/lib" || exit 5; fi
  while read -r _ file; do
    cp --reflink=auto --no-preserve=mode -- "$source/$file" "$stage/$file" || exit 5
  done < "$temp_root/$key.sha256"
}

stage_asr() {
  local label=$1 target=$2 stage=$3
  local base="$model_repo/resolve/$revision" suffix=epoch-12-avg-2-chunk-16-left-256
  local hash file remote bytes
  while read -r hash file; do
    # Reuse verified parts when repairing a single damaged file.
    if [[ ! -L $target && -f $target/$file && ! -L $target/$file ]] &&
       [[ $(sha256sum < "$target/$file") == "$hash  -" ]]; then
      cp --reflink=auto -- "$target/$file" "$stage/$file" || exit 5
      continue
    fi
    case "$file" in
      encoder.int8.onnx) remote="exp/encoder-$suffix.int8.onnx"; bytes=$encoder_bytes ;;
      decoder.onnx) remote="exp/decoder-$suffix.onnx"; bytes=12408860 ;;
      joiner.int8.onnx) remote="exp/joiner-$suffix.int8.onnx"; bytes=2858478 ;;
      tokens.txt) remote="data/lang_char/tokens.txt"; bytes=48697 ;;
      *) exit 4 ;;
    esac
    download "$label · $file" "$base/$remote" "$hash" "$bytes" "$stage/$file"
  done < "$temp_root/asr.sha256"
}

extract_archive() {
  local status=0 file
  local -a members=()
  while read -r _ file; do members+=("*/$file"); done < "$temp_root/$3.sha256"
  # Keep Bash responsive to termination when the settings window closes mid-extraction.
  tar -xjf "$1" -C "$2" --strip-components=1 --no-same-owner --no-same-permissions \
    --wildcards --no-wildcards-match-slash -- "${members[@]}" 9<&- &
  operation_pid=$!
  wait "$operation_pid" || status=$?
  operation_pid=
  if (( status != 0 )); then exit 5; fi
}

download() {
  local label=$1 remote=$2 hash=$3 bytes=$4 file=$5 progress=-1 current=0 status=0
  curl --disable --fail --silent --show-error --location --proto '=https' --proto-redir '=https' \
    --connect-timeout 15 --speed-limit 1024 --speed-time 45 --max-time 1200 \
    --retry 3 --retry-delay 2 --retry-all-errors --max-filesize "$bytes" --output "$file" "$remote" 9<&- &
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
  if (( status == 63 )); then exit 4; fi
  if (( status != 0 )); then exit 6; fi
  printf '%s · 正在校验下载内容…\n' "$label"
  [[ $(sha256sum < "$file") == "$hash  -" ]] || exit 4
}

publish_components() {
  local i
  if (( ${#targets[@]} == 0 )); then return; fi
  previous_root=$(mktemp -d "${transfer_root:-$data_home}/.voice-previous.XXXXXXXX") || exit 5
  for i in "${!targets[@]}"; do
    touched=$((i+1))
    if [[ -e ${targets[i]} || -L ${targets[i]} ]]; then
      mv -T -- "${targets[i]}" "$previous_root/${staged[i]##*/}" || exit 5
    fi
    mv -T -- "${staged[i]}" "${targets[i]}" || exit 5
  done
  touched=0
}

main "$@"
