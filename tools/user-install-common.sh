modern_ime_deb_present() {
  local status
  command -v dpkg-query >/dev/null 2>&1 || return 1
  status=$(dpkg-query --show --showformat='${db:Status-Status}' modern-ime 2>/dev/null) || return 1
  case "$status" in
    unpacked|half-configured|half-installed|triggers-awaited|triggers-pending|installed) return 0 ;;
    *) return 1 ;;
  esac
}
