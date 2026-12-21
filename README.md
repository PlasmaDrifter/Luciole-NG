<p align="center">
  <img src="assets/icons/dev.noctalia.luciole.svg" alt="Luciole-NG Logo" width="192" />
</p>

<p align="center">
  <a href="https://github.com/PlasmaDrifter/Luciole-NG/commits">
    <img src="https://img.shields.io/github/last-commit/PlasmaDrifter/Luciole-NG?style=for-the-badge&labelColor=FFF59B&color=FFF59B&logo=git&logoColor=070722&label=commit" alt="Last commit" />
  </a>
  <a href="https://github.com/PlasmaDrifter/Luciole-NG/stargazers">
    <img src="https://img.shields.io/github/stars/PlasmaDrifter/Luciole-NG?style=for-the-badge&labelColor=FFF59B&color=FFF59B&logo=github&logoColor=070722" alt="GitHub stars" />
  </a>
  <a href="https://docs.noctalia.dev/luciole/">
    <img src="https://img.shields.io/badge/upstream%20docs-FFF59B?style=for-the-badge&logo=gitbook&logoColor=070722&labelColor=FFF59B" alt="Upstream Documentation" />
  </a>
</p>

# Luciole-NG

A personalized fork of [Luciole](https://github.com/noctalia-dev/luciole), a native Wayland file manager built in C++23 with direct Wayland and OpenGL ES rendering (no Qt or GTK).

It keeps upstream's fast startup, GPU-accelerated scrolling, grid/list/Miller column views, tabs, split view, sandboxed thumbnailing, and `xdg-desktop-portal` file picker support, while adding desktop-workflow and visual customizations inspired by Dolphin and customized toolbar/sidebar ergonomics.

<table>
  <tr>
    <td><a href="assets/screenshots/catppuccin-grid.png"><img src="assets/screenshots/catppuccin-grid.png" alt="Catppuccin dark theme in Grid view with 2x2 folder thumbnail collages, colored sidebar icons, aligned tabs, and reordered toolbar" width="440" /></a></td>
    <td><a href="assets/screenshots/tokyo-night-list.png"><img src="assets/screenshots/tokyo-night-list.png" alt="Tokyo Night dark theme in grouped List view with translucent highlights, Show Hidden toggled, and preview pane" width="440" /></a></td>
  </tr>
  <tr>
    <td><a href="assets/screenshots/dracula-split.png"><img src="assets/screenshots/dracula-split.png" alt="Dracula dark theme in Split View with colored sidebar bookmarks and aligned tabs" width="440" /></a></td>
    <td><a href="assets/screenshots/rose-pine-light.png"><img src="assets/screenshots/rose-pine-light.png" alt="Rose Pine light theme in Miller Columns view with soft translucent sidebar and tab highlights" width="440" /></a></td>
  </tr>
</table>

## What's Changed in Luciole-NG

- Built-in theme presets (Noctalia, Catppuccin, Nord, Dracula, Tokyo Night, Gruvbox, Rose Pine)
- Highlight opacity slider
- Hover opacity slider with unified preset hover brightness and text contrast
- Frameless window mode by default (use_ssd = false)
- Location-bar-aligned tabs
- Windowed Settings dialog
- Windowed Properties dialog
- Reset All Settings button moved to bottom of settings sidebar
- Compact horizontal view (Ctrl+4)
- Per-folder view memory (remember_folder_views, separate Grid and List icon sizes)
- Per-folder context menu (Folder View -> This Folder / Folder & Subfolders)
- Landscape Thumbnail Size setting (100%-175%)
- Configurable scroll lines setting (1-12)
- Rubber-band drag selection from empty row and tile areas
- 2x2 folder thumbnail collages
- Per-folder Folder Thumbnails and Show Thumbnails toggles (with ancestor inheritance)
- Background folder thumbnail pre-caching (up to 2500 entries)
- Silent Refresh without thumbnail flickering
- 256 px thumbnail cap and cache reuse at larger grid sizes
- Thumbnail cache limit raised to 16384 MiB (16 GB)
- SAR/DAR-aware video thumbnail aspect ratio
- 10-second initial video thumbnail sampling
- Video filmstrip toggle
- Video extension badge overlay
- File Hover Overlay toggle (show_file_tooltips) across all views and sidebar items
- Reordered toolbar layout
- Show Hidden toolbar button
- Refresh toolbar button
- Split View toolbar button
- Back and Forward toolbar visibility toggles
- Direct Copy Location context menu action
- External Wayland drop Move Here / Copy Here fix
- Hideable Trash entry in Places sidebar
- Custom sidebar bookmark icon colors
- Draggable drive reordering in Places sidebar
- Sidebar density and scale settings
- Remote section above Drives with Show Remote toggle
- Faster local drive opening and delayed loading notice

## Core Features (from Upstream)

- **GPU rendering:** Direct OpenGL ES rendering for smooth scrolling, zooming, and resizing even in large directories.
- **Non-blocking architecture:** Folder enumeration, file operations, and thumbnail decoding run asynchronously with sandboxed helper processes.
- **One process, many windows:** All windows and tabs share a single process.
- **Navigation and search:** Clickable breadcrumbs, path completion, recursive filename search, and instant filtering.
- **Thumbnails and previews:** Images, videos, text, PDF pages, Quick Look previews, and file/media metadata.
- **File operations and archives:** Copy, move, links, batch rename, folder merging, Trash/restore, Undo/Redo, and archive browsing/creation/extraction.
- **Places and portals:** Shared bookmarks, mounted drives, LUKS unlock prompts, optional folder trees, and `xdg-desktop-portal` Open/Save dialogs.
- **Network locations and customization:** SFTP, SMB, WebDAV, Open With, terminal actions, live-reloaded TOML configuration, icon themes, and custom colors.

## Install and Build

### Dependencies

`./install.sh` checks required build tools, libraries, headers (`stb/stb_image_resize2.h`), and install directory permissions before building, and prints the missing items if anything is not installed.

**Arch Linux / Omarchy:**

```sh
sudo pacman -S --needed base-devel meson ninja pkgconf \
  wayland wayland-protocols libglvnd \
  glib2 freetype2 fontconfig cairo pango harfbuzz libxkbcommon \
  gdk-pixbuf2 librsvg libpng libarchive xz acl curl libxml2 \
  tomlplusplus nlohmann-json stb
```

**Fedora:**

```sh
sudo dnf install gcc-c++ meson ninja-build pkgconf-pkg-config \
  wayland-devel wayland-protocols-devel libglvnd-devel \
  glib2-devel freetype-devel fontconfig-devel cairo-devel pango-devel harfbuzz-devel libxkbcommon-devel \
  gdk-pixbuf2-devel librsvg2-devel libpng-devel libarchive-devel xz-devel libacl-devel \
  libcurl-devel libxml2-devel tomlplusplus-devel json-devel stb_image_resize2-devel
```

For Trash, network locations, and media/PDF thumbnails, also install the relevant runtime helpers (such as `gvfs`, `glib-networking`, `ffmpeg`, `ffmpegthumbnailer`, `poppler`, and `7zip`). See [PACKAGING.md](PACKAGING.md#dependencies) for the full dependency list.

You only need **one** of the options below depending on whether you want to install the app or work on the source code.

### Option 1: Install for Desktop Use (Recommended)

Clone the repository and run `./install.sh`. This builds the optimized release version, installs `luciole` to `~/.local/bin/luciole`, installs the application icon, and creates the desktop menu entries:

```sh
git clone https://github.com/PlasmaDrifter/Luciole-NG.git
cd Luciole-NG
./install.sh
```

Afterwards, launch **Luciole-NG** from your application menu or run `luciole`.

To uninstall later (add `--purge-config` to also remove saved settings under `~/.config/luciole/`):

```sh
./uninstall.sh
```

### Option 2: Build and Run Without Installing

If you want to run an optimized build directly from the project folder without installing it to your app menu (uses the `just` command runner):

```sh
git clone https://github.com/PlasmaDrifter/Luciole-NG.git
cd Luciole-NG
just build release
./build-release/luciole
```

### Option 3: Development and Testing

If you are editing the code and want debug symbols or to run the automated test suite:

```sh
just build debug
just test debug
just run debug
```

See the [building guide](docs/user/building.md) and [configuration guide](docs/user/configuration.md) for dependencies and TOML options.

## Configuration

Open Settings with `Ctrl+,` or from the main menu; changes apply immediately. Settings and per-folder views live under `~/.config/luciole/`.

## Upstream Attribution

Luciole-NG is forked from [noctalia-dev/luciole](https://github.com/noctalia-dev/luciole). See [LICENSE](LICENSE) for full license details.

## License

MIT License. See [LICENSE](LICENSE) for details.
