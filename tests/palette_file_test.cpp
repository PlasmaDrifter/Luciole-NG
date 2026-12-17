#include "render/core/color.h"
#include "test_check.h"
#include "ui/palette_file.h"

#include <print>
#include <string_view>

namespace {
  using luciole::ColorScheme;
  using luciole::defaultPalette;
  using luciole::parsePalette;

  constexpr std::string_view kBothSchemes = "[colors]\nsurface = \"#101010\"\n"
                                            "[dark]\nsurface = \"#202020\"\n"
                                            "[light]\nsurface = \"#e0e0e0\"\n";
  constexpr std::string_view kColorsOnly = "[colors]\nsurface = \"#101010\"\n";

  void testSchemeTables() {
    for (const auto& [scheme, surface] :
         {std::pair{ColorScheme::Auto, "#101010"}, {ColorScheme::Dark, "#202020"}, {ColorScheme::Light, "#e0e0e0"}}) {
      const auto palette = parsePalette(kBothSchemes, "test", scheme);
      TEST_CHECK(palette && palette->surface == hex(surface));
      TEST_CHECK(palette->primary == defaultPalette(scheme).primary);
    }
  }

  void testColorsOnlyFile() {
    const auto automatic = parsePalette(kColorsOnly, "test", ColorScheme::Auto);
    TEST_CHECK(automatic && automatic->surface == hex("#101010"));
    const auto dark = parsePalette(kColorsOnly, "test", ColorScheme::Dark);
    TEST_CHECK(dark && *dark == defaultPalette(ColorScheme::Dark));
    const auto light = parsePalette(kColorsOnly, "test", ColorScheme::Light);
    TEST_CHECK(light && *light == defaultPalette(ColorScheme::Light));
    TEST_CHECK(defaultPalette(ColorScheme::Light) != defaultPalette(ColorScheme::Dark));
  }

  void testErrors() {
    TEST_CHECK(!parsePalette("[dark]\nsurface = \"#000000\"\n", "test", ColorScheme::Auto));
    TEST_CHECK(!parsePalette("[light]\nsurface = \"blue\"\n", "test", ColorScheme::Light));
  }

  void testPresetsAndHighlightOpacity() {
    using luciole::ThemePreset;
    for (const auto preset :
         {ThemePreset::Noctalia, ThemePreset::Catppuccin, ThemePreset::Nord, ThemePreset::Dracula,
          ThemePreset::TokyoNight, ThemePreset::Gruvbox, ThemePreset::RosePine}) {
      const auto dark = luciole::presetPalette(preset, ColorScheme::Dark);
      const auto light = luciole::presetPalette(preset, ColorScheme::Light);
      TEST_CHECK(dark != light);
      TEST_CHECK(dark.surface != dark.onSurface && light.surface != light.onSurface);
      if (preset != ThemePreset::Noctalia) {
        TEST_CHECK(dark.hover == dark.primary && dark.onHover == dark.onPrimary);
        TEST_CHECK(light.hover == light.primary && light.onHover == light.onPrimary);
      }
    }
    auto faded = luciole::presetPalette(ThemePreset::Catppuccin, ColorScheme::Light);
    const auto base = faded;
    luciole::applyHighlightOpacities(faded, 0.25, 0.4);
    TEST_CHECK(faded.primaryContainer.a < 0.26F && faded.primaryContainer.a > 0.24F);
    TEST_CHECK(faded.secondaryContainer.a < 0.26F && faded.secondaryContainer.a > 0.24F);
    TEST_CHECK(faded.hover.a < 0.41F && faded.hover.a > 0.39F);
    TEST_CHECK(faded.onHover == base.onSurface);
    TEST_CHECK(faded.primary == base.primary);
    auto brightHover = luciole::presetPalette(ThemePreset::Dracula, ColorScheme::Dark);
    const auto draculaBase = brightHover;
    luciole::applyHighlightOpacities(brightHover, 0.32, 0.63);
    TEST_CHECK(brightHover.onHover == draculaBase.onPrimary);
    auto clear = base;
    luciole::applyHighlightOpacities(clear, 0.0, 0.0);
    TEST_CHECK(clear.primaryContainer.a == 0.0F && clear.hover.a == 0.0F);
    TEST_CHECK(clear.onPrimaryContainer == base.onSurface && clear.onHover == base.onSurface);
  }
} // namespace

int main() {
  testSchemeTables();
  testColorsOnlyFile();
  testErrors();
  testPresetsAndHighlightOpacity();
  std::println("palette file checks passed");
  return 0;
}
