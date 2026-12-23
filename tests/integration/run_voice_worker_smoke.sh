#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 3 || $# -gt 5 || ! ${4:-3} =~ ^[1-9][0-9]*$ || ! ${5:-large} =~ ^(small|large)$ ]]; then
  printf 'usage: %s VOICE_WORKER_EXECUTABLE MODEL_DATA_DIRECTORY SAMPLE_DIRECTORY [REPETITIONS] [large|small]\n' "$0" >&2
  exit 64
fi

for command in bwrap dbus-run-session pipewire wireplumber pw-play pw-link pw-cli pw-dump; do
  if ! command -v "$command" >/dev/null; then
    printf 'Missing test dependency: %s\n' "$command" >&2
    exit 69
  fi
done

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
worker=$(realpath -e -- "$1")
assets=$(realpath -e -- "$2")
samples=$(realpath -e -- "$3")
model=wenetspeech-zipformer-${5:-large}
punctuation=sherpa-onnx-punct-ct-transformer-zh-en-vocab272727-2024-04-12-int8
runtime=sherpa-onnx-v2.0.4

# Expose only the runtime and public models. Never mount a desktop bus, an audio socket,
# hardware devices, user dictionaries, voice hotwords or a writable host data directory.
exec bwrap --unshare-all --die-with-parent --new-session --clearenv \
  --ro-bind /usr /usr --ro-bind /etc /etc --symlink usr/lib /lib --symlink usr/lib64 /lib64 --symlink usr/bin /bin \
  --dev /dev --proc /proc --tmpfs /tmp --dir /tmp/home --dir /tmp/runtime \
  --setenv HOME /tmp/home --setenv XDG_CONFIG_HOME /tmp/home/.config --setenv XDG_RUNTIME_DIR /tmp/runtime \
  --setenv XDG_DATA_HOME /tmp/data --setenv PIPEWIRE_RUNTIME_DIR /tmp/runtime --setenv PIPEWIRE_REMOTE modern-ime-test \
  --setenv PATH /usr/bin:/bin --setenv LC_ALL C.UTF-8 \
  --ro-bind "$assets/runtime/$runtime" "/tmp/data/modern-ime/runtime/$runtime" \
  --ro-bind "$assets/models/$model" "/tmp/data/modern-ime/models/$model" \
  --ro-bind "$assets/models/$punctuation" "/tmp/data/modern-ime/models/$punctuation" \
  --ro-bind "$assets/models/silero-vad" /tmp/data/modern-ime/models/silero-vad \
  --ro-bind "$samples" /tmp/samples \
  --ro-bind "$worker" /tmp/worker --ro-bind "$script_dir/voice_worker_smoke.py" /tmp/test.py \
  --ro-bind "$script_dir/../fixtures/dbus-session-isolated.conf" /tmp/dbus.conf --chdir /tmp \
  /usr/bin/dbus-run-session --config-file=/tmp/dbus.conf -- /usr/bin/python3 -I /tmp/test.py "${4:-3}" "$model"
