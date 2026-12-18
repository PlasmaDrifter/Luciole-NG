#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage: ./uninstall.sh [--prefix <dir>] [--purge-config] [prefix]

Removes Luciole-NG binaries, assets, DBus/portal services, shell completions,
icons, and desktop menu entries installed by ./install.sh or Meson.

Options:
  --prefix <dir>  Install prefix to remove from (default: "$HOME/.local")
  --purge-config  Also remove Luciole configuration and state directories
  -h, --help      Show this help message
EOF
}

PREFIX="${HOME}/.local"
PURGE_CONFIG=0
while (($# > 0)); do
  case "$1" in
    -h|--help)
      usage
      exit 0
      ;;
    --purge-config)
      PURGE_CONFIG=1
      shift
      ;;
    --prefix)
      if (($# < 2)); then
        echo "error: --prefix requires a directory argument" >&2
        exit 1
      fi
      PREFIX="$2"
      shift 2
      ;;
    --prefix=*)
      PREFIX="${1#--prefix=}"
      shift
      ;;
    -*)
      echo "error: unknown option: $1" >&2
      usage >&2
      exit 1
      ;;
    *)
      PREFIX="$1"
      shift
      ;;
  esac
done

PREFIX="${PREFIX%/}"
if [[ -z "${PREFIX}" ]]; then
  echo "error: prefix must not be empty or '/'" >&2
  exit 1
fi
DATA_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}"
DEFAULT_PREFIX="${HOME}/.local"
DEFAULT_PREFIX="${DEFAULT_PREFIX%/}"
APP_DIR="${DATA_DIR}/applications"
ICON_DIR="${DATA_DIR}/icons/hicolor/scalable/apps"

rm -f \
  "${PREFIX}/bin/luciole" \
  "${PREFIX}/share/dbus-1/services/dev.noctalia.luciole.FileManager1.service" \
  "${PREFIX}/share/dbus-1/services/org.freedesktop.impl.portal.desktop.luciole.service" \
  "${PREFIX}/share/xdg-desktop-portal/portals/luciole.portal" \
  "${PREFIX}/share/bash-completion/completions/luciole" \
  "${PREFIX}/share/zsh/site-functions/_luciole" \
  "${PREFIX}/share/fish/vendor_completions.d/luciole.fish" \
  "${PREFIX}/share/applications/dev.noctalia.luciole.desktop" \
  "${PREFIX}/share/applications/dev.noctalia.luciole-chooser.desktop" \
  "${PREFIX}/share/icons/hicolor/scalable/apps/dev.noctalia.luciole.svg"

if [[ "${PREFIX}" == "${DEFAULT_PREFIX}" ]]; then
  rm -f \
    "${APP_DIR}/dev.noctalia.luciole.desktop" \
    "${APP_DIR}/dev.noctalia.luciole-chooser.desktop" \
    "${ICON_DIR}/dev.noctalia.luciole.svg"
fi

rm -rf \
  "${PREFIX}/share/luciole" \
  "${PREFIX}/share/licenses/luciole"

if ((PURGE_CONFIG)); then
  CONFIG_DIR="${XDG_CONFIG_HOME:-${HOME}/.config}/luciole"
  STATE_DIR="${XDG_STATE_HOME:-${HOME}/.local/state}/luciole"
  CACHE_DIR="${XDG_CACHE_HOME:-${HOME}/.cache}/luciole"
  rm -rf "${CONFIG_DIR}" "${STATE_DIR}" "${CACHE_DIR}"
  echo "Removed configuration, state, and cache in ${CONFIG_DIR}, ${STATE_DIR}, and ${CACHE_DIR}"
fi

if [[ "${PREFIX}" == "${DEFAULT_PREFIX}" ]]; then
  if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${APP_DIR}" >/dev/null 2>&1 || true
  fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "${DATA_DIR}/icons/hicolor" >/dev/null 2>&1 || true
  fi
  if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
  fi
fi

echo "Uninstalled Luciole-NG from ${PREFIX}"
