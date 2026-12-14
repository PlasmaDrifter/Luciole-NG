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

- **Built-in theme presets:** Choose from Noctalia (default, follows `colors.toml`), Catppuccin, Nord, Dracula, Tokyo Night, Gruvbox, and Rose Pine in Dark or Light mode (`Settings -> Appearance -> Theme`).
- **Highlight and hover opacity sliders:** Adjust selection highlight opacity across folders, sidebar rows, and tabs alongside hover highlight opacity (`Settings -> Appearance -> Theme`).
- **Per-folder view memory:** View mode, sort settings, and separate `grid_icon_size` / `list_icon_size` preferences can be saved per folder in `folder_views.toml` (`Settings -> Appearance -> Remember folder views`, enabled by default).
- **Frameless client-side tab bar by default:** Starts without a system titlebar (`use_ssd = false` default) using Luciole's integrated tab strip and window controls.
- **Dolphin-style folder preview collages:** Folder icons render up to 4 nested file thumbnails in a 2x2 collage (`Settings -> Thumbnails -> Folder Thumbnails`, enabled by default), while still respecting explicit existing custom folder icon files.
- **Location-bar-aligned tabs:** Aligns the left edge of tabs in the top tab strip with the left edge of the Location bar (`Settings -> Appearance -> Align tabs to location bar`, enabled by default).
- **Hideable Trash entry in sidebar:** Toggle Trash visibility from `Settings -> Appearance -> Show Trash` or directly via right-click -> **Hide Trash** in the Places sidebar.
- **Custom sidebar folder icon colors:** Assign preset hex colors to pinned Places bookmarks via right-click -> **Icon Color** or the color swatches in **Change Icon...**, persisted in `state.toml`.
- **Dolphin-style Compact view:** Switch between Grid, Compact (`Ctrl+4`), List, and Columns views from the toolbar or keyboard; Compact view flows items top-to-bottom across horizontally scrolling variable-width columns sized to filenames with vertical wheel horizontal scrolling.
- **Per-folder recursive view menu:** Right-click any folder (or empty view background) and use **Folder View -> This Folder** or **Folder & Subfolders** to apply Grid, Compact, or List view to a folder or recursively across its subtree.
- **Drag-to-reorder sidebar drives:** Drag drives within their Places sidebar sections (`Devices`, `Removable`, `Remote`) to customize display order, persisted in `config.toml` (`drive_order`).
- **Configurable scroll lines:** Set mouse-wheel lines scrolled per notch (`1` to `12`, default `2`) under `Settings -> Views`.
- **Reordered toolbar with Show Hidden toggle:** Action buttons (`New Folder`, `Empty Trash`, `Sort`, `View` switch including Compact, `Show Hidden`) sit to the left of the Location bar, keeping `Search`, `Operations`, and the application menu button (`...`) on the right.
- **Ocean Teal folder icon:** Custom minimalist folder icon (`assets/icons/dev.noctalia.luciole.svg`) with local `./install.sh` release installer.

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
