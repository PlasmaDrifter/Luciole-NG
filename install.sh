#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"

usage() {
  cat <<'EOF'
Usage: ./install.sh [--prefix <dir>] [prefix]

Builds Luciole-NG in release mode, installs the binary, assets, icons, and
creates the desktop menu entries under XDG data directories.

Options:
  --prefix <dir>  Install prefix (default: "$HOME/.local")
  -h, --help      Show this help message
EOF
}

PREFIX="${HOME}/.local"
while (($# > 0)); do
  case "$1" in
    -h|--help)
      usage
      exit 0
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
BUILD_DIR="${SCRIPT_DIR}/build-release"
DATA_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}"
DEFAULT_PREFIX="${HOME}/.local"
DEFAULT_PREFIX="${DEFAULT_PREFIX%/}"
APP_DIR="${DATA_DIR}/applications"
ICON_DIR="${DATA_DIR}/icons/hicolor/scalable/apps"
BIN_PATH="${PREFIX}/bin/luciole"

setup_args=("${BUILD_DIR}" "${SCRIPT_DIR}" --buildtype=release -Db_lto=true --prefix "${PREFIX}")
if [[ -f "${BUILD_DIR}/meson-private/coredata.dat" ]]; then
  setup_args+=(--reconfigure)
fi
meson setup "${setup_args[@]}"

meson compile -C "${BUILD_DIR}" luciole
meson install --no-rebuild -C "${BUILD_DIR}"

if [[ "${PREFIX}" == "${DEFAULT_PREFIX}" ]]; then
  mkdir -p "${APP_DIR}" "${ICON_DIR}"
  install -m 644 "${SCRIPT_DIR}/assets/icons/dev.noctalia.luciole.svg" "${ICON_DIR}/dev.noctalia.luciole.svg"
  escaped_bin="${BIN_PATH//\\/\\\\}"
  escaped_bin="${escaped_bin//\"/\\\"}"
  escaped_bin="${escaped_bin//$/\\$}"
  escaped_bin="${escaped_bin//\`/\\\`}"
  escaped_bin="${escaped_bin//%/%%}"
  cat > "${APP_DIR}/dev.noctalia.luciole.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Luciole-NG
GenericName=File Manager
Comment=Browse and manage files
Exec="${escaped_bin}" %U
Icon=dev.noctalia.luciole
Terminal=false
Categories=System;FileTools;FileManager;
MimeType=inode/directory;x-scheme-handler/trash;application/zip;application/x-tar;application/x-7z-compressed;application/vnd.rar;application/x-rar;application/x-rar-compressed;application/x-compressed-tar;application/x-bzip2-compressed-tar;application/x-bzip-compressed-tar;application/x-xz-compressed-tar;application/x-zstd-compressed-tar;application/gzip;application/x-bzip2;application/x-xz;application/zstd;
StartupNotify=true
StartupWMClass=dev.noctalia.luciole
EOF

  cat > "${APP_DIR}/dev.noctalia.luciole-chooser.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Luciole-NG File Chooser
Exec="${escaped_bin}" --file-chooser-service
Icon=dev.noctalia.luciole
Terminal=false
NoDisplay=true
EOF

  if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${APP_DIR}" >/dev/null 2>&1 || true
  fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "${DATA_DIR}/icons/hicolor" >/dev/null 2>&1 || true
  fi
  if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 --noincremental >/dev/null 2>&1 || true
  fi
  echo "Created desktop entries in ${APP_DIR}"
fi

echo "Installed Luciole-NG to ${BIN_PATH}"
