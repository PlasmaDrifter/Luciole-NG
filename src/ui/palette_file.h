#pragma once

#include "model/directory_options.h"
#include "ui/controls/button.h"
#include "ui/palette.h"

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace luciole {
  // Opacity threshold where strong Primary/Hover fills switch to OnPrimary/OnHover text.
  inline constexpr double kHighlightStrongThreshold = 0.55;
  // Noctalia's built-in palette: light for ColorScheme::Light, dark otherwise.
  Palette defaultPalette(ColorScheme scheme);
  // Built-in preset palette: light variant for ColorScheme::Light, dark variant otherwise.
  Palette presetPalette(ThemePreset preset, ColorScheme scheme);
  // Scales selection/highlight container and hover fills while preserving foreground text legibility.
  void applyHighlightOpacities(Palette& target, double highlightOpacity, double hoverOpacity);
  // Ghost button palette whose selected/hover fills respect highlightOpacity and hoverOpacity.
  Button::ButtonPalette ghostHighlightPalette(
      double highlightOpacity, double hoverOpacity, ColorRole hoverRole = ColorRole::Hover
  );
  // Tab button palette whose selected fill/label respect highlightOpacity.
  Button::ButtonPalette tabHighlightPalette(double highlightOpacity);
  // $XDG_CONFIG_HOME/luciole/colors.toml
  std::filesystem::path palettePath();
  // Reads `[colors]` (Auto), `[dark]` or `[light]` with Noctalia template token keys and "#rrggbb"/"#rrggbbaa"
  // values over defaultPalette(scheme). Unknown keys are ignored. Dark and Light fall back to the built-in palette
  // when their table is absent, as in files from Noctalia versions that only wrote [colors].
  std::expected<Palette, std::string> parsePalette(std::string_view text, std::string_view source, ColorScheme scheme);
  // A missing file yields defaultPalette(scheme).
  std::expected<Palette, std::string> loadPalette(const std::filesystem::path& path, ColorScheme scheme);
} // namespace luciole
