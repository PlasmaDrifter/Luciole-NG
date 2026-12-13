#pragma once

#include "model/directory_options.h"

#include <filesystem>
#include <glib.h>
#include <memory>

namespace luciole {
  class DirectoryWatch;

  // Applies the color scheme's table of $XDG_CONFIG_HOME/luciole/colors.toml and re-applies it whenever it is
  // written, so a Noctalia template keeps the window in sync with the desktop theme. A missing file restores the
  // scheme's built-in palette; an invalid one is logged and leaves the current palette in place. Built-in theme
  // presets override colors.toml, and highlight/hover opacity scaling applies over any resolved palette.
  class PaletteWatcher {
  public:
    PaletteWatcher(
        ColorScheme scheme, ThemePreset preset = ThemePreset::Noctalia, double highlightOpacity = 1.0,
        double hoverOpacity = 1.0
    );
    ~PaletteWatcher();
    PaletteWatcher(const PaletteWatcher&) = delete;
    PaletteWatcher& operator=(const PaletteWatcher&) = delete;
    // Re-applies colors.toml when the scheme changes.
    void setScheme(ColorScheme scheme);
    // Updates theme scheme, built-in preset, and highlight/hover opacity scaling.
    void setTheme(ColorScheme scheme, ThemePreset preset, double highlightOpacity, double hoverOpacity);

  private:
    void reload();
    void scheduleReload();
    // Watches the config folder, or its parent until the folder exists.
    void watch();

    std::filesystem::path m_path;
    ColorScheme m_scheme;
    ThemePreset m_preset = ThemePreset::Noctalia;
    double m_highlightOpacity = 1.0;
    double m_hoverOpacity = 1.0;
    std::filesystem::path m_watched;
    std::unique_ptr<DirectoryWatch> m_monitor;
    GSource* m_debounce = nullptr;
  };
} // namespace luciole
