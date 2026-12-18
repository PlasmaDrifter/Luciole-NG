#include "ui/palette_file.h"

#include "fs/xdg_dirs.h"
#include "render/core/color.h"

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <sstream>
#include <toml++/toml.hpp>
#include <utility>

namespace {
  constexpr std::array<std::pair<ColorRole, Color Palette::*>, 28> kSlots{{
      {ColorRole::Primary, &Palette::primary},
      {ColorRole::OnPrimary, &Palette::onPrimary},
      {ColorRole::PrimaryContainer, &Palette::primaryContainer},
      {ColorRole::OnPrimaryContainer, &Palette::onPrimaryContainer},
      {ColorRole::Secondary, &Palette::secondary},
      {ColorRole::OnSecondary, &Palette::onSecondary},
      {ColorRole::SecondaryContainer, &Palette::secondaryContainer},
      {ColorRole::OnSecondaryContainer, &Palette::onSecondaryContainer},
      {ColorRole::Tertiary, &Palette::tertiary},
      {ColorRole::OnTertiary, &Palette::onTertiary},
      {ColorRole::TertiaryContainer, &Palette::tertiaryContainer},
      {ColorRole::OnTertiaryContainer, &Palette::onTertiaryContainer},
      {ColorRole::Error, &Palette::error},
      {ColorRole::OnError, &Palette::onError},
      {ColorRole::ErrorContainer, &Palette::errorContainer},
      {ColorRole::OnErrorContainer, &Palette::onErrorContainer},
      {ColorRole::Surface, &Palette::surface},
      {ColorRole::OnSurface, &Palette::onSurface},
      {ColorRole::OnSurfaceVariant, &Palette::onSurfaceVariant},
      {ColorRole::SurfaceContainerLow, &Palette::surfaceContainerLow},
      {ColorRole::SurfaceContainer, &Palette::surfaceContainer},
      {ColorRole::SurfaceContainerHigh, &Palette::surfaceContainerHigh},
      {ColorRole::SurfaceContainerHighest, &Palette::surfaceContainerHighest},
      {ColorRole::OutlineVariant, &Palette::outlineVariant},
      {ColorRole::Shadow, &Palette::shadow},
      {ColorRole::Scrim, &Palette::scrim},
      {ColorRole::Hover, &Palette::hover},
      {ColorRole::OnHover, &Palette::onHover},
  }};

  Color& slot(Palette& palette, ColorRole role) {
    for (const auto& [candidate, member] : kSlots) {
      if (candidate == role) {
        return palette.*member;
      }
    }
    std::unreachable();
  }
  float contrastRatio(const Color& a, const Color& b) {
    const float la = relativeLuminance(a);
    const float lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05F) / (std::min(la, lb) + 0.05F);
  }
  Color compositeOver(const Color& fg, const Color& bg) {
    const float a = std::clamp(fg.a, 0.0F, 1.0F);
    return rgba(
        fg.r * a + bg.r * (1.0F - a),
        fg.g * a + bg.g * (1.0F - a),
        fg.b * a + bg.b * (1.0F - a),
        1.0F
    );
  }
  Color pickReadable(const Color& bg, const Color& preferred, const Color& fallback) {
    const float cp = contrastRatio(preferred, bg);
    const float cf = contrastRatio(fallback, bg);
    if (std::max(cp, cf) >= 4.5F) {
      return cp >= cf ? preferred : fallback;
    }
    const Color bw = readableTextColorForBackground(bg);
    const float cbw = contrastRatio(bw, bg);
    if (cbw > std::max(cp, cf)) {
      return bw;
    }
    return cp >= cf ? preferred : fallback;
  }
} // namespace

Palette luciole::defaultPalette(ColorScheme scheme) {
  if (scheme == ColorScheme::Light) {
    return {
        .primary = hex("#373f97"),
        .onPrimary = hex("#ffffff"),
        .primaryContainer = hex("#5058b1"),
        .onPrimaryContainer = hex("#d8d9ff"),
        .secondary = hex("#595c80"),
        .onSecondary = hex("#ffffff"),
        .secondaryContainer = hex("#d2d4fe"),
        .onSecondaryContainer = hex("#585a7f"),
        .tertiary = hex("#732b70"),
        .onTertiary = hex("#ffffff"),
        .tertiaryContainer = hex("#8f448a"),
        .onTertiaryContainer = hex("#ffcdf5"),
        .error = hex("#ba1a1a"),
        .onError = hex("#ffffff"),
        .errorContainer = hex("#ffdad6"),
        .onErrorContainer = hex("#93000a"),
        .surface = hex("#fbf8ff"),
        .onSurface = hex("#1b1b21"),
        .onSurfaceVariant = hex("#464652"),
        .surfaceContainerLow = hex("#f5f2fb"),
        .surfaceContainer = hex("#efecf5"),
        .surfaceContainerHigh = hex("#eae7ef"),
        .surfaceContainerHighest = hex("#e4e1e9"),
        .outlineVariant = hex("#c6c5d3"),
        .shadow = hex("#000000"),
        .scrim = hex("#000000"),
        .hover = hex("#732b70"),
        .onHover = hex("#ffffff"),
    };
  }
  return {
      .primary = hex("#bec2ff"),
      .onPrimary = hex("#1c247e"),
      .primaryContainer = hex("#5058b1"),
      .onPrimaryContainer = hex("#d8d9ff"),
      .secondary = hex("#c1c3ed"),
      .onSecondary = hex("#2b2e4f"),
      .secondaryContainer = hex("#414467"),
      .onSecondaryContainer = hex("#b0b2db"),
      .tertiary = hex("#ffaaf4"),
      .onTertiary = hex("#560f56"),
      .tertiaryContainer = hex("#8f448a"),
      .onTertiaryContainer = hex("#ffcdf5"),
      .error = hex("#ffb4ab"),
      .onError = hex("#690005"),
      .errorContainer = hex("#93000a"),
      .onErrorContainer = hex("#ffdad6"),
      .surface = hex("#131319"),
      .onSurface = hex("#e4e1e9"),
      .onSurfaceVariant = hex("#c6c5d3"),
      .surfaceContainerLow = hex("#1b1b21"),
      .surfaceContainer = hex("#1f1f25"),
      .surfaceContainerHigh = hex("#292930"),
      .surfaceContainerHighest = hex("#34343a"),
      .outlineVariant = hex("#464652"),
      .shadow = hex("#000000"),
      .scrim = hex("#000000"),
      .hover = hex("#8f448a"),
      .onHover = hex("#ffcdf5"),
  };
}

std::filesystem::path luciole::palettePath() { return configHome() / "luciole" / "colors.toml"; }

std::expected<Palette, std::string>
luciole::parsePalette(std::string_view text, std::string_view source, ColorScheme scheme) {
  toml::table table;
  try {
    table = toml::parse(text, source);
  } catch (const toml::parse_error& error) {
    return std::unexpected(
        std::format("{}:{}: {}", source, error.source().begin.line, std::string_view(error.description()))
    );
  }
  const std::string_view name = scheme == ColorScheme::Dark ? "dark"
      : scheme == ColorScheme::Light                        ? "light"
                                                            : "colors";
  Palette result = defaultPalette(scheme);
  const auto* colors = table[name].as_table();
  if (colors == nullptr) {
    if (scheme == ColorScheme::Auto) {
      return std::unexpected(std::format("{}: missing [colors] table", source)); // check-i18n:ignore-line
    }
    return result;
  }
  for (const auto& [key, node] : *colors) {
    const auto role = colorRoleFromToken(key.str());
    if (!role) {
      continue; // Noctalia exposes more tokens than the toolkit uses.
    }
    const auto* value = node.as_string();
    Color color;
    if (value == nullptr || !tryParseHexColor(value->get(), color)) {
      return std::unexpected(
          std::format(
              "{}: {}.{} must be a hex color such as \"#1a1a39\"", // check-i18n:ignore-line
              source, name, key.str()
          )
      );
    }
    slot(result, *role) = color;
  }
  return result;
}

Palette luciole::presetPalette(ThemePreset preset, ColorScheme scheme) {
  const bool light = scheme == ColorScheme::Light;
  switch (preset) {
  case ThemePreset::Noctalia:
    return defaultPalette(scheme);
  case ThemePreset::Catppuccin:
    if (light) {
      return {
          .primary = hex("#7287fd"),
          .onPrimary = hex("#eff1f5"),
          .primaryContainer = hex("#bcc0cc"),
          .onPrimaryContainer = hex("#4c4f69"),
          .secondary = hex("#1e66f5"),
          .onSecondary = hex("#eff1f5"),
          .secondaryContainer = hex("#ccd0da"),
          .onSecondaryContainer = hex("#4c4f69"),
          .tertiary = hex("#ea76cb"),
          .onTertiary = hex("#eff1f5"),
          .tertiaryContainer = hex("#e6cce0"),
          .onTertiaryContainer = hex("#4c4f69"),
          .error = hex("#d20f39"),
          .onError = hex("#eff1f5"),
          .errorContainer = hex("#f4cad2"),
          .onErrorContainer = hex("#4c4f69"),
          .surface = hex("#eff1f5"),
          .onSurface = hex("#4c4f69"),
          .onSurfaceVariant = hex("#6c6f85"),
          .surfaceContainerLow = hex("#e6e9ef"),
          .surfaceContainer = hex("#dce0e8"),
          .surfaceContainerHigh = hex("#ccd0da"),
          .surfaceContainerHighest = hex("#bcc0cc"),
          .outlineVariant = hex("#acb0be"),
          .shadow = hex("#11111b"),
          .scrim = hex("#11111b"),
          .hover = hex("#7287fd"),
          .onHover = hex("#eff1f5"),
      };
    }
    return {
        .primary = hex("#b4befe"),
        .onPrimary = hex("#11111b"),
        .primaryContainer = hex("#45475a"),
        .onPrimaryContainer = hex("#cdd6f4"),
        .secondary = hex("#89b4fa"),
        .onSecondary = hex("#11111b"),
        .secondaryContainer = hex("#313244"),
        .onSecondaryContainer = hex("#cdd6f4"),
        .tertiary = hex("#f5c2e7"),
        .onTertiary = hex("#11111b"),
        .tertiaryContainer = hex("#4c374b"),
        .onTertiaryContainer = hex("#f5c2e7"),
        .error = hex("#f38ba8"),
        .onError = hex("#11111b"),
        .errorContainer = hex("#5b2c3b"),
        .onErrorContainer = hex("#f38ba8"),
        .surface = hex("#1e1e2e"),
        .onSurface = hex("#cdd6f4"),
        .onSurfaceVariant = hex("#a6adc8"),
        .surfaceContainerLow = hex("#181825"),
        .surfaceContainer = hex("#242538"),
        .surfaceContainerHigh = hex("#313244"),
        .surfaceContainerHighest = hex("#45475a"),
        .outlineVariant = hex("#585b70"),
        .shadow = hex("#11111b"),
        .scrim = hex("#11111b"),
        .hover = hex("#b4befe"),
        .onHover = hex("#11111b"),
    };
  case ThemePreset::Nord:
    if (light) {
      return {
          .primary = hex("#5e81ac"),
          .onPrimary = hex("#eceff4"),
          .primaryContainer = hex("#cbd2df"),
          .onPrimaryContainer = hex("#2e3440"),
          .secondary = hex("#81a1c1"),
          .onSecondary = hex("#2e3440"),
          .secondaryContainer = hex("#d8dee9"),
          .onSecondaryContainer = hex("#2e3440"),
          .tertiary = hex("#b48ead"),
          .onTertiary = hex("#eceff4"),
          .tertiaryContainer = hex("#ddd1dc"),
          .onTertiaryContainer = hex("#2e3440"),
          .error = hex("#bf616a"),
          .onError = hex("#eceff4"),
          .errorContainer = hex("#ebd1d4"),
          .onErrorContainer = hex("#2e3440"),
          .surface = hex("#eceff4"),
          .onSurface = hex("#2e3440"),
          .onSurfaceVariant = hex("#4c566a"),
          .surfaceContainerLow = hex("#e5e9f0"),
          .surfaceContainer = hex("#dfe4ec"),
          .surfaceContainerHigh = hex("#d8dee9"),
          .surfaceContainerHighest = hex("#cbd2df"),
          .outlineVariant = hex("#c0c7d4"),
          .shadow = hex("#2e3440"),
          .scrim = hex("#2e3440"),
          .hover = hex("#5e81ac"),
          .onHover = hex("#eceff4"),
      };
    }
    return {
        .primary = hex("#88c0d0"),
        .onPrimary = hex("#2e3440"),
        .primaryContainer = hex("#434c5e"),
        .onPrimaryContainer = hex("#eceff4"),
        .secondary = hex("#81a1c1"),
        .onSecondary = hex("#2e3440"),
        .secondaryContainer = hex("#3b4252"),
        .onSecondaryContainer = hex("#d8dee9"),
        .tertiary = hex("#b48ead"),
        .onTertiary = hex("#2e3440"),
        .tertiaryContainer = hex("#4d3f4d"),
        .onTertiaryContainer = hex("#eceff4"),
        .error = hex("#bf616a"),
        .onError = hex("#eceff4"),
        .errorContainer = hex("#58353b"),
        .onErrorContainer = hex("#eceff4"),
        .surface = hex("#2e3440"),
        .onSurface = hex("#eceff4"),
        .onSurfaceVariant = hex("#d8dee9"),
        .surfaceContainerLow = hex("#272c36"),
        .surfaceContainer = hex("#353c4a"),
        .surfaceContainerHigh = hex("#3b4252"),
        .surfaceContainerHighest = hex("#434c5e"),
        .outlineVariant = hex("#4c566a"),
        .shadow = hex("#1b1f26"),
        .scrim = hex("#1b1f26"),
        .hover = hex("#88c0d0"),
        .onHover = hex("#2e3440"),
    };
  case ThemePreset::Dracula:
    if (light) {
      return {
          .primary = hex("#7c52c9"),
          .onPrimary = hex("#f8f8f2"),
          .primaryContainer = hex("#dcd4f2"),
          .onPrimaryContainer = hex("#282a36"),
          .secondary = hex("#c74b93"),
          .onSecondary = hex("#f8f8f2"),
          .secondaryContainer = hex("#ecd8e5"),
          .onSecondaryContainer = hex("#282a36"),
          .tertiary = hex("#1f8fa8"),
          .onTertiary = hex("#f8f8f2"),
          .tertiaryContainer = hex("#cde6ec"),
          .onTertiaryContainer = hex("#282a36"),
          .error = hex("#cb3838"),
          .onError = hex("#f8f8f2"),
          .errorContainer = hex("#f2d0d0"),
          .onErrorContainer = hex("#282a36"),
          .surface = hex("#f8f8f2"),
          .onSurface = hex("#282a36"),
          .onSurfaceVariant = hex("#44475a"),
          .surfaceContainerLow = hex("#efefea"),
          .surfaceContainer = hex("#e7e7e0"),
          .surfaceContainerHigh = hex("#dfdfd8"),
          .surfaceContainerHighest = hex("#d4d4cc"),
          .outlineVariant = hex("#c5c5bd"),
          .shadow = hex("#1e1f29"),
          .scrim = hex("#1e1f29"),
          .hover = hex("#7c52c9"),
          .onHover = hex("#f8f8f2"),
      };
    }
    return {
        .primary = hex("#bd93f9"),
        .onPrimary = hex("#1e1f29"),
        .primaryContainer = hex("#44475a"),
        .onPrimaryContainer = hex("#f8f8f2"),
        .secondary = hex("#ff79c6"),
        .onSecondary = hex("#1e1f29"),
        .secondaryContainer = hex("#3b3e52"),
        .onSecondaryContainer = hex("#f8f8f2"),
        .tertiary = hex("#8be9fd"),
        .onTertiary = hex("#1e1f29"),
        .tertiaryContainer = hex("#2f4c59"),
        .onTertiaryContainer = hex("#f8f8f2"),
        .error = hex("#ff5555"),
        .onError = hex("#1e1f29"),
        .errorContainer = hex("#5e2830"),
        .onErrorContainer = hex("#f8f8f2"),
        .surface = hex("#282a36"),
        .onSurface = hex("#f8f8f2"),
        .onSurfaceVariant = hex("#c5c8d9"),
        .surfaceContainerLow = hex("#21222c"),
        .surfaceContainer = hex("#2e303e"),
        .surfaceContainerHigh = hex("#343746"),
        .surfaceContainerHighest = hex("#44475a"),
        .outlineVariant = hex("#6272a4"),
        .shadow = hex("#191a21"),
        .scrim = hex("#191a21"),
        .hover = hex("#bd93f9"),
        .onHover = hex("#1e1f29"),
    };
  case ThemePreset::TokyoNight:
    if (light) {
      return {
          .primary = hex("#2e7de9"),
          .onPrimary = hex("#e1e2e7"),
          .primaryContainer = hex("#b6c4e6"),
          .onPrimaryContainer = hex("#1f2f5c"),
          .secondary = hex("#7847bd"),
          .onSecondary = hex("#e1e2e7"),
          .secondaryContainer = hex("#c4c8da"),
          .onSecondaryContainer = hex("#343b58"),
          .tertiary = hex("#007197"),
          .onTertiary = hex("#e1e2e7"),
          .tertiaryContainer = hex("#bad4de"),
          .onTertiaryContainer = hex("#1c3642"),
          .error = hex("#f52a65"),
          .onError = hex("#e1e2e7"),
          .errorContainer = hex("#ecc0cc"),
          .onErrorContainer = hex("#5c162b"),
          .surface = hex("#e1e2e7"),
          .onSurface = hex("#343b58"),
          .onSurfaceVariant = hex("#565a6e"),
          .surfaceContainerLow = hex("#d5d6db"),
          .surfaceContainer = hex("#cfd0d7"),
          .surfaceContainerHigh = hex("#c4c8da"),
          .surfaceContainerHighest = hex("#b6bacd"),
          .outlineVariant = hex("#a8aecb"),
          .shadow = hex("#15161e"),
          .scrim = hex("#15161e"),
          .hover = hex("#2e7de9"),
          .onHover = hex("#e1e2e7"),
      };
    }
    return {
        .primary = hex("#7aa2f7"),
        .onPrimary = hex("#15161e"),
        .primaryContainer = hex("#283457"),
        .onPrimaryContainer = hex("#c0caf5"),
        .secondary = hex("#bb9af7"),
        .onSecondary = hex("#15161e"),
        .secondaryContainer = hex("#292e42"),
        .onSecondaryContainer = hex("#c0caf5"),
        .tertiary = hex("#7dcfff"),
        .onTertiary = hex("#15161e"),
        .tertiaryContainer = hex("#264359"),
        .onTertiaryContainer = hex("#c0caf5"),
        .error = hex("#f7768e"),
        .onError = hex("#15161e"),
        .errorContainer = hex("#5c2836"),
        .onErrorContainer = hex("#f7768e"),
        .surface = hex("#1a1b26"),
        .onSurface = hex("#c0caf5"),
        .onSurfaceVariant = hex("#a9b1d6"),
        .surfaceContainerLow = hex("#16161e"),
        .surfaceContainer = hex("#1f2335"),
        .surfaceContainerHigh = hex("#292e42"),
        .surfaceContainerHighest = hex("#3b4261"),
        .outlineVariant = hex("#414868"),
        .shadow = hex("#101016"),
        .scrim = hex("#101016"),
        .hover = hex("#7aa2f7"),
        .onHover = hex("#15161e"),
    };
  case ThemePreset::Gruvbox:
    if (light) {
      return {
          .primary = hex("#af3a03"),
          .onPrimary = hex("#fbf1c7"),
          .primaryContainer = hex("#dfd0aa"),
          .onPrimaryContainer = hex("#282828"),
          .secondary = hex("#b57614"),
          .onSecondary = hex("#fbf1c7"),
          .secondaryContainer = hex("#ebdbb2"),
          .onSecondaryContainer = hex("#3c3836"),
          .tertiary = hex("#076678"),
          .onTertiary = hex("#fbf1c7"),
          .tertiaryContainer = hex("#cde0df"),
          .onTertiaryContainer = hex("#282828"),
          .error = hex("#9d0006"),
          .onError = hex("#fbf1c7"),
          .errorContainer = hex("#ebc7c5"),
          .onErrorContainer = hex("#282828"),
          .surface = hex("#fbf1c7"),
          .onSurface = hex("#3c3836"),
          .onSurfaceVariant = hex("#665c54"),
          .surfaceContainerLow = hex("#f2e5bc"),
          .surfaceContainer = hex("#ebdbb2"),
          .surfaceContainerHigh = hex("#e2d2a7"),
          .surfaceContainerHighest = hex("#d5c4a1"),
          .outlineVariant = hex("#bdae93"),
          .shadow = hex("#1d2021"),
          .scrim = hex("#1d2021"),
          .hover = hex("#af3a03"),
          .onHover = hex("#fbf1c7"),
      };
    }
    return {
        .primary = hex("#fe8019"),
        .onPrimary = hex("#1d2021"),
        .primaryContainer = hex("#504945"),
        .onPrimaryContainer = hex("#fbf1c7"),
        .secondary = hex("#fabd2f"),
        .onSecondary = hex("#1d2021"),
        .secondaryContainer = hex("#3c3836"),
        .onSecondaryContainer = hex("#ebdbb2"),
        .tertiary = hex("#83a598"),
        .onTertiary = hex("#1d2021"),
        .tertiaryContainer = hex("#394842"),
        .onTertiaryContainer = hex("#fbf1c7"),
        .error = hex("#fb4934"),
        .onError = hex("#1d2021"),
        .errorContainer = hex("#612622"),
        .onErrorContainer = hex("#fbf1c7"),
        .surface = hex("#282828"),
        .onSurface = hex("#ebdbb2"),
        .onSurfaceVariant = hex("#d5c4a1"),
        .surfaceContainerLow = hex("#1d2021"),
        .surfaceContainer = hex("#32302f"),
        .surfaceContainerHigh = hex("#3c3836"),
        .surfaceContainerHighest = hex("#504945"),
        .outlineVariant = hex("#665c54"),
        .shadow = hex("#141617"),
        .scrim = hex("#141617"),
        .hover = hex("#fe8019"),
        .onHover = hex("#1d2021"),
    };
  case ThemePreset::RosePine:
    if (light) {
      return {
          .primary = hex("#907aa9"),
          .onPrimary = hex("#faf4ed"),
          .primaryContainer = hex("#dfd6e8"),
          .onPrimaryContainer = hex("#575279"),
          .secondary = hex("#d7827e"),
          .onSecondary = hex("#faf4ed"),
          .secondaryContainer = hex("#efe2de"),
          .onSecondaryContainer = hex("#575279"),
          .tertiary = hex("#56949f"),
          .onTertiary = hex("#faf4ed"),
          .tertiaryContainer = hex("#d7e7ea"),
          .onTertiaryContainer = hex("#575279"),
          .error = hex("#b4637a"),
          .onError = hex("#faf4ed"),
          .errorContainer = hex("#ecd5dc"),
          .onErrorContainer = hex("#575279"),
          .surface = hex("#faf4ed"),
          .onSurface = hex("#575279"),
          .onSurfaceVariant = hex("#797593"),
          .surfaceContainerLow = hex("#fffaf3"),
          .surfaceContainer = hex("#f2e9e1"),
          .surfaceContainerHigh = hex("#ebe2d9"),
          .surfaceContainerHighest = hex("#dfdad9"),
          .outlineVariant = hex("#cecacd"),
          .shadow = hex("#191724"),
          .scrim = hex("#191724"),
          .hover = hex("#907aa9"),
          .onHover = hex("#faf4ed"),
      };
    }
    return {
        .primary = hex("#c4a7e7"),
        .onPrimary = hex("#191724"),
        .primaryContainer = hex("#393552"),
        .onPrimaryContainer = hex("#e0def4"),
        .secondary = hex("#ebbcba"),
        .onSecondary = hex("#191724"),
        .secondaryContainer = hex("#2a283e"),
        .onSecondaryContainer = hex("#e0def4"),
        .tertiary = hex("#9ccfd8"),
        .onTertiary = hex("#191724"),
        .tertiaryContainer = hex("#2e444b"),
        .onTertiaryContainer = hex("#e0def4"),
        .error = hex("#eb6f92"),
        .onError = hex("#191724"),
        .errorContainer = hex("#542838"),
        .onErrorContainer = hex("#e0def4"),
        .surface = hex("#191724"),
        .onSurface = hex("#e0def4"),
        .onSurfaceVariant = hex("#908caa"),
        .surfaceContainerLow = hex("#1f1d2e"),
        .surfaceContainer = hex("#26233a"),
        .surfaceContainerHigh = hex("#2e2b44"),
        .surfaceContainerHighest = hex("#403d52"),
        .outlineVariant = hex("#524f67"),
        .shadow = hex("#111019"),
        .scrim = hex("#111019"),
        .hover = hex("#c4a7e7"),
        .onHover = hex("#191724"),
    };
  }
  return defaultPalette(scheme);
}

void luciole::applyHighlightOpacities(Palette& target, double highlightOpacity, double hoverOpacity) {
  const float hi = std::clamp(static_cast<float>(highlightOpacity), 0.0F, 1.0F);
  const float ho = std::clamp(static_cast<float>(hoverOpacity), 0.0F, 1.0F);
  target.primaryContainer.a *= hi;
  target.secondaryContainer.a *= hi;
  target.onPrimaryContainer =
      pickReadable(compositeOver(target.primaryContainer, target.surface), target.onPrimaryContainer, target.onSurface);
  target.onSecondaryContainer = pickReadable(
      compositeOver(target.secondaryContainer, target.surface), target.onSecondaryContainer, target.onSurface
  );
  target.hover.a *= ho;
  target.onHover = pickReadable(compositeOver(target.hover, target.surface), target.onHover, target.onSurface);
}

Button::ButtonPalette luciole::ghostHighlightPalette(
    double highlightOpacity, double hoverOpacity, ColorRole hoverRole
) {
  const float hi = std::clamp(static_cast<float>(highlightOpacity), 0.0F, 1.0F);
  const float ho = std::clamp(static_cast<float>(hoverOpacity), 0.0F, 1.0F);
  auto palette = Button::defaultPalette(ButtonVariant::Ghost);
  // ColorRole::Hover already carries hoverOpacity via applyHighlightOpacities; other roles (e.g. tabs) scale here.
  if (hoverRole != ColorRole::Hover) {
    palette.hover.bg = scaleAlpha(colorSpecFromRole(hoverRole), ho);
    palette.hover.label = colorSpecFromRole(ColorRole::OnSurface);
  }
  const auto strongLabel = colorSpecFromRole(hi < kHighlightStrongThreshold ? ColorRole::OnSurface : ColorRole::OnPrimary);
  palette.pressed.bg = scaleAlpha(colorSpecFromRole(ColorRole::Primary), hi);
  palette.pressed.border = scaleAlpha(colorSpecFromRole(ColorRole::Primary), hi);
  palette.pressed.label = strongLabel;
  palette.selected = Button::ButtonStateColors{
      .bg = scaleAlpha(colorSpecFromRole(ColorRole::Primary), hi),
      .border = scaleAlpha(colorSpecFromRole(ColorRole::Primary), hi),
      .label = strongLabel,
  };
  return palette;
}

Button::ButtonPalette luciole::tabHighlightPalette(double highlightOpacity) {
  const float hi = std::clamp(static_cast<float>(highlightOpacity), 0.0F, 1.0F);
  const auto bg = scaleAlpha(colorSpecFromRole(ColorRole::Primary), hi);
  const auto label = colorSpecFromRole(hi < kHighlightStrongThreshold ? ColorRole::OnSurface : ColorRole::OnPrimary);
  const auto disabledBg = scaleAlpha(colorSpecFromRole(ColorRole::Primary), hi * Style::disabledAlpha);
  return Button::ButtonPalette{
      .borderWidth = 0.0F,
      .normal = {.bg = bg, .border = clearColorSpec(), .label = label},
      .hover = {.bg = bg, .border = clearColorSpec(), .label = label},
      .pressed = {.bg = bg, .border = clearColorSpec(), .label = label},
      .disabled = {.bg = disabledBg, .border = clearColorSpec(), .label = label},
      .selected = std::nullopt,
  };
}

std::expected<Palette, std::string> luciole::loadPalette(const std::filesystem::path& path, ColorScheme scheme) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
      return defaultPalette(scheme);
    }
    return std::unexpected(std::format("{}: cannot be read", path.string())); // check-i18n:ignore-line
  }
  std::ostringstream text;
  text << file.rdbuf();
  return parsePalette(text.str(), path.string(), scheme);
}
