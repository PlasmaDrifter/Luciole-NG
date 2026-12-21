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

check_meson_version() {
  local ver major minor
  ver="$(meson --version 2>/dev/null || true)"
  if [[ -z "${ver}" ]]; then
    return 1
  fi
  IFS='.' read -r major minor _ <<<"${ver}"
  if [[ ! "${major}" =~ ^[0-9]+$ || ! "${minor}" =~ ^[0-9]+$ ]]; then
    return 0
  fi
  if ((major < 1 || (major == 1 && minor < 1))); then
    return 1
  fi
  return 0
}

find_cxx() {
  local candidate
  for candidate in "${CXX:-}" c++ g++ clang++; do
    if [[ -n "${candidate}" ]] && command -v "${candidate}" >/dev/null 2>&1; then
      printf '%s\n' "${candidate}"
      return 0
    fi
  done
  return 1
}

check_dependencies() {
  local missing_tools=()
  local missing_pkgs=()
  local missing_headers=()
  local cxx=""

  if ! command -v meson >/dev/null 2>&1; then
    missing_tools+=("meson (>= 1.1)")
  elif ! check_meson_version; then
    missing_tools+=("meson >= 1.1 (found $(meson --version 2>/dev/null || echo unknown))")
  fi

  if ! command -v ninja >/dev/null 2>&1; then
    missing_tools+=("ninja")
  fi

  if ! command -v pkg-config >/dev/null 2>&1; then
    missing_tools+=("pkg-config")
  fi

  if ! command -v wayland-scanner >/dev/null 2>&1; then
    missing_tools+=("wayland-scanner")
  fi

  if ! command -v "${CC:-cc}" >/dev/null 2>&1 && ! command -v gcc >/dev/null 2>&1 && ! command -v clang >/dev/null 2>&1; then
    missing_tools+=("C compiler (gcc or clang)")
  fi

  if cxx="$(find_cxx)"; then
    :
  else
    missing_tools+=("C++23 compiler (g++ or clang++)")
  fi

  if command -v pkg-config >/dev/null 2>&1; then
    local spec
    local required_pc=(
      "wayland-protocols >= 1.49"
      "wayland-client"
      "wayland-egl"
      "wayland-cursor"
      "gio-2.0 >= 2.76"
      "gio-unix-2.0 >= 2.76"
      "glib-2.0"
      "libcurl >= 7.85"
      "libxml-2.0 >= 2.9"
      "freetype2"
      "fontconfig"
      "cairo"
      "cairo-ft"
      "pango >= 1.50"
      "pangocairo"
      "pangoft2"
      "harfbuzz"
      "xkbcommon"
      "gdk-pixbuf-2.0 >= 2.42"
      "librsvg-2.0"
      "libpng"
      "libarchive"
      "liblzma"
      "libacl"
      "tomlplusplus >= 3.4"
      "nlohmann_json"
    )
    for spec in "${required_pc[@]}"; do
      if ! pkg-config --exists "${spec}" 2>/dev/null; then
        missing_pkgs+=("${spec}")
      fi
    done

    if ! pkg-config --exists egl 2>/dev/null \
      && ! pkg-config --exists wayland-egl 2>/dev/null \
      && ! pkg-config --exists epoxy 2>/dev/null; then
      missing_pkgs+=("egl (or wayland-egl / epoxy)")
    fi
    if ! pkg-config --exists glesv2 2>/dev/null \
      && ! pkg-config --exists epoxy 2>/dev/null; then
      missing_pkgs+=("glesv2 (or epoxy)")
    fi
  fi

  if [[ -n "${cxx}" ]]; then
    if ! printf '#include <stb/stb_image_resize2.h>\n' | "${cxx}" -fsyntax-only -x c++ - >/dev/null 2>&1; then
      missing_headers+=("stb/stb_image_resize2.h")
    fi
  elif [[ ! -f /usr/include/stb/stb_image_resize2.h && ! -f /usr/local/include/stb/stb_image_resize2.h ]]; then
    missing_headers+=("stb/stb_image_resize2.h")
  fi

  if ((${#missing_tools[@]} == 0 && ${#missing_pkgs[@]} == 0 && ${#missing_headers[@]} == 0)); then
    return 0
  fi

  echo "error: missing required build dependencies for Luciole-NG:" >&2
  if ((${#missing_tools[@]} > 0)); then
    echo "  Tools:" >&2
    printf '    - %s\n' "${missing_tools[@]}" >&2
  fi
  if ((${#missing_pkgs[@]} > 0)); then
    echo "  pkg-config modules:" >&2
    printf '    - %s\n' "${missing_pkgs[@]}" >&2
  fi
  if ((${#missing_headers[@]} > 0)); then
    echo "  Headers:" >&2
    printf '    - %s\n' "${missing_headers[@]}" >&2
  fi
  echo "" >&2

  if command -v pacman >/dev/null 2>&1; then
    cat >&2 <<'EOF'
Install missing build dependencies on Arch Linux / Omarchy with:
  sudo pacman -S --needed base-devel meson ninja pkgconf \
    wayland wayland-protocols libglvnd \
    glib2 freetype2 fontconfig cairo pango harfbuzz libxkbcommon \
    gdk-pixbuf2 librsvg libpng libarchive xz acl curl libxml2 \
    tomlplusplus nlohmann-json stb
EOF
  elif command -v dnf >/dev/null 2>&1; then
    cat >&2 <<'EOF'
Install missing build dependencies on Fedora with:
  sudo dnf install gcc-c++ meson ninja-build pkgconf-pkg-config \
    wayland-devel wayland-protocols-devel libglvnd-devel \
    glib2-devel freetype-devel fontconfig-devel cairo-devel pango-devel harfbuzz-devel libxkbcommon-devel \
    gdk-pixbuf2-devel librsvg2-devel libpng-devel libarchive-devel xz-devel libacl-devel \
    libcurl-devel libxml2-devel tomlplusplus-devel json-devel stb_image_resize2-devel
EOF
  else
    echo "See ${SCRIPT_DIR}/PACKAGING.md#dependencies for the full dependency list." >&2
  fi
  return 1
}

check_writable_install_dir() {
  local dir="$1"
  local probe="${dir}"
  while [[ ! -e "${probe}" && "${probe}" != "/" ]]; do
    probe="$(dirname -- "${probe}")"
  done
  if [[ ! -w "${probe}" ]]; then
    echo "error: install directory is not writable by $(id -un): ${probe}" >&2
    echo "Fix ownership before running ./install.sh, for example:" >&2
    echo "  sudo chown -R \"\$(id -un):\$(id -gn)\" \"${probe}\"" >&2
    return 1
  fi
  return 0
}

check_dependencies

if [[ "${PREFIX}" == "${DEFAULT_PREFIX}" ]]; then
  check_writable_install_dir "${PREFIX}/bin"
  check_writable_install_dir "${APP_DIR}"
  check_writable_install_dir "${ICON_DIR}"
fi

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
