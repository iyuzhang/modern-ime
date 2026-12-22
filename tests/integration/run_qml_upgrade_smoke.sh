#!/usr/bin/env bash
set -euo pipefail

project=$(cd "$(dirname "$0")/../.." && pwd)
root=$(mktemp -d)
trap 'rm -rf -- "$root"' EXIT
export HOME="$root/home" XDG_RUNTIME_DIR="$root/run" XDG_CACHE_HOME="$root/cache"
export XDG_DATA_HOME="$root/data" XDG_CONFIG_HOME="$root/config"
export SOURCE_DATE_EPOCH=1700000000 QT_QPA_PLATFORM=offscreen
unset QML_DISABLE_DISK_CACHE QML_DISK_CACHE_PATH QML_DISK_CACHE DISPLAY WAYLAND_DISPLAY
mkdir -m 700 "$HOME" "$XDG_RUNTIME_DIR" "$root/source"
(cd "$project" && cp -R CMakeLists.txt assets cmake data src "$root/source/")

# Keep the entry point, embedded timestamps and cache directory identical.
# Only a child component changes between two builds of the settings application.
qml="$root/source/src/settings/qml"
cat > "$qml/SettingsWindow.qml" <<'QML'
import QtQuick 2.15
Rectangle {
    CandidatePreview { anchors.fill: parent }
}
QML
touch -d "@$SOURCE_DATE_EPOCH" "$qml/SettingsWindow.qml"
for revision in first second; do
  cat > "$qml/CandidatePreview.qml" <<QML
import QtQuick 2.15
Item {
    Component.onCompleted: console.info("loaded-$revision")
}
QML
  touch -d "@$SOURCE_DATE_EPOCH" "$qml/CandidatePreview.qml"
  cmake -S "$root/source" -B "$root/build-$revision" -G Ninja -DBUILD_TESTING=OFF
  cmake --build "$root/build-$revision" --target modern-ime-settings --parallel 3
  log="$root/$revision.log"
  dbus-run-session --config-file="$project/tests/fixtures/dbus-session-isolated.conf" -- \
    "$root/build-$revision/modern-ime-settings" --smoke-test > "$log" 2>&1 || { cat "$log"; exit 1; }
  cat "$log"
  grep -q "loaded-$revision" "$log"
done
