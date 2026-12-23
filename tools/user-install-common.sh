#!/usr/bin/env bash

modern_ime_user_paths() {
  if (( EUID == 0 )) || [[ $HOME != /* || $HOME == / ]]; then
    printf 'Run the user installer from a regular desktop account without sudo.\n' >&2
    return 1
  fi
  prefix="$HOME/.local"
  data_home="${XDG_DATA_HOME:-}"
  if [[ $data_home != /* ]]; then data_home="$prefix/share"; fi
  config_home="${XDG_CONFIG_HOME:-}"
  if [[ $config_home != /* ]]; then config_home="$HOME/.config"; fi
  state_home="${XDG_STATE_HOME:-}"
  if [[ $state_home != /* ]]; then state_home="$prefix/state"; fi
  # These paths are used in D-Bus, Fcitx, desktop and systemd configuration.
  for path in "$prefix" "$data_home" "$config_home" "$state_home"; do
    if [[ $path == *[$'\n\r;"`$%\\']* || $path == /usr/* || $path == /etc/* ]]; then
      printf 'Unsupported user installation path. Check HOME and the XDG directories.\n' >&2
      return 1
    fi
  done
}

modern_ime_package_present() {
  local status
  if command -v rpm >/dev/null 2>&1 && rpm -q --quiet modern-ime 2>/dev/null; then return 0; fi
  command -v dpkg-query >/dev/null 2>&1 || return 1
  status=$(dpkg-query --show --showformat='${db:Status-Status}' modern-ime 2>/dev/null) || return 1
  case "$status" in
    unpacked|half-configured|half-installed|triggers-awaited|triggers-pending|installed) return 0 ;;
    *) return 1 ;;
  esac
}

modern_ime_user_files() {
  printf '%s\n' \
    "$prefix/bin/modern-ime-"{candidate-ui,service,settings,voice-worker} \
    "$prefix/lib/fcitx5/libmodernime.so" \
    "$data_home/fcitx5/"{addon,inputmethod}"/modernime.conf" \
    "$data_home/applications/modern-ime-settings.desktop" \
    "$data_home/icons/hicolor/scalable/apps/modern-ime.svg" \
    "$data_home/metainfo/io.github.iyuzhang.modernime.metainfo.xml" \
    "$data_home/modern-ime/dbus/org.modernime.Service1.xml" \
    "$data_home/modern-ime/install-"{dictionary,voice-model}.sh \
    "$data_home/dbus-1/services/org.modernime."{Service1,UI1}.service \
    "$data_home/systemd/user/modern-ime-"{service,ui}.service \
    "$data_home/man/man1/modern-ime-"{candidate-ui,service,settings,voice-worker}.1
}

modern_ime_refresh_desktop() {
  if command -v update-desktop-database >/dev/null 2>&1 && [[ -d $data_home/applications ]]; then
    update-desktop-database "$data_home/applications" || true
  fi
}

modern_ime_lock_deployment() {
  local state="$state_home/modern-ime"
  if [[ -L $state ]] || ! mkdir -p -- "$state" || [[ ! -O $state ]]; then
    printf 'Cannot open the Modern IME user state directory.\n' >&2
    return 1
  fi
  chmod 700 -- "$state"
  exec 8<"$state"
  if ! flock -n 8; then
    printf 'Another Modern IME installation is using this account.\n' >&2
    return 1
  fi
}

# Reconstructs the 0.4 unit so customized per-user overrides survive migration.
modern_ime_legacy_unit() {
  case "$1" in
    modern-ime-service.service)
      cat <<UNIT
[Unit]
Description=Modern IME control service
After=graphical-session.target

[Service]
Type=simple
ExecStart=$prefix/bin/modern-ime-service
Restart=on-failure
RestartSec=1

[Install]
WantedBy=default.target
UNIT
      ;;
    modern-ime-ui.service)
      cat <<UNIT
[Unit]
Description=Modern IME candidate window
After=graphical-session.target modern-ime-service.service
PartOf=graphical-session.target

[Service]
Type=simple
ExecStart=$prefix/bin/modern-ime-candidate-ui
Restart=on-failure
RestartSec=1

[Install]
WantedBy=graphical-session.target
UNIT
      ;;
  esac
}

modern_ime_legacy_environment() {
  printf '%s\n' '# Allow the per-user Fcitx5 addon and input-method metadata installed by Modern IME.' \
    "XDG_DATA_DIRS=$HOME/.local/share:/usr/share/plasma:/usr/share/gnome:$HOME/.local/share/flatpak/exports/share:/var/lib/flatpak/exports/share:/usr/local/share:/usr/share:/var/lib/snapd/desktop"
}

modern_ime_cleanup_legacy() {
  local environment="$HOME/.config/environment.d/90-modern-ime.conf" unit file link
  if [[ -f $environment && ! -L $environment ]] && cmp -s -- "$environment" <(modern_ime_legacy_environment); then
    rm -f -- "$environment"
  fi
  for unit in modern-ime-service.service modern-ime-ui.service; do
    file="$HOME/.config/systemd/user/$unit"
    if [[ -f $file && ! -L $file ]] && cmp -s -- "$file" <(modern_ime_legacy_unit "$unit"); then
      for link in "$HOME/.config/systemd/user/"{default,graphical-session}".target.wants/$unit"; do
        if [[ -L $link && $link -ef $file ]]; then rm -f -- "$link"; fi
      done
      rm -f -- "$file"
    fi
  done
  rm -f -- "$prefix/lib/fcitx5/libmodernimeui.so" "$prefix/share/fcitx5/addon/modernimeui.conf" \
    "$prefix/lib/systemd/user/modern-ime-"{service,ui,voice-worker}.service
}
