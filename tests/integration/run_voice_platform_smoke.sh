#!/usr/bin/env bash
set -euo pipefail

installer=$(realpath "$1")
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
mkdir -p "$scratch/bin" "$scratch/home"
export HOME="$scratch/home" PATH="$scratch/bin:/usr/bin:/bin"
cat > "$scratch/bin/uname" <<'MOCK'
#!/usr/bin/env bash
[[ $1 == -m ]] || exit 1
printf '%s\n' "$PLATFORM"
MOCK
cat > "$scratch/bin/curl" <<'MOCK'
#!/usr/bin/env bash
printf '%s\n' "${!#}" >> "$HOME/requests"
exit 7
MOCK
chmod +x "$scratch/bin/"*

expect_runtime() {
  local arch=$1 archive=$2 rc=0
  export XDG_DATA_HOME="$scratch/data $arch"
  PLATFORM=$arch bash "$installer" > "$scratch/output" 2>&1 || rc=$?
  if [[ -z $archive ]]; then
    [[ $rc == 2 && ! -e $XDG_DATA_HOME && ! -e $HOME/requests ]]
    return
  fi
  [[ $rc == 6 && ! -e $XDG_DATA_HOME/modern-ime/runtime/sherpa-onnx-v2.0.4 ]]
  local base=https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4
  [[ $(cat "$HOME/requests") == "$base/sherpa-onnx-v2.0.4-linux-$archive-lib.tar.bz2" ]]
  rm "$HOME/requests"
}

invalid_request() {
  local rc=0
  export XDG_DATA_HOME="$scratch/invalid"
  PLATFORM=x86_64 bash "$installer" "$@" > "$scratch/output" 2>&1 || rc=$?
  [[ $rc == 64 && ! -e $XDG_DATA_HOME && ! -e $HOME/requests ]]
}

invalid_request ''
invalid_request '../large'
invalid_request small large
expect_runtime x86_64 x64-shared-no-tts
expect_runtime aarch64 aarch64-shared-cpu
expect_runtime unknown ''
