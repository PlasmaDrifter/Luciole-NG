#pragma once

#include "ui/style.h"

#include <algorithm>

namespace luciole {
  // Side-list metrics: panel padding, scroll viewport padding, row height, row padding and gap.
  inline constexpr float kSideListPadding = Style::spaceXs;
  inline constexpr float kSideListViewportPaddingV = Style::spaceMd;
  // Rows match the tab strip's tabs (controlHeightSm).
  inline constexpr float kSideListRowHeight = Style::controlHeightSm;
  inline constexpr float kSideListRowPaddingH = Style::spaceSm;
  inline constexpr float kSideListRowGap = Style::spaceSm;
  // Row icons at GTK's 16 px symbolic size (GNOME Files' sidebar); the Glyph default is the 14 px body size.
  inline constexpr float kSideListGlyphSize = Style::baseGlyphSize;

  struct SideListMetrics {
    float rowHeight = kSideListRowHeight;
    float rowPaddingH = kSideListRowPaddingH;
    float rowGap = kSideListRowGap;
    float glyphSize = kSideListGlyphSize;
    float fontSize = Style::fontSizeBody;
    float headingFontSize = Style::fontSizeCaption;
    float headingHeight = 24.0F;
    float viewportPaddingV = kSideListViewportPaddingV;
    float listGap = Style::spaceXs;
    float separatorHeight = 13.0F;
    float treeArrowSize = 14.0F;
  };

  inline constexpr SideListMetrics sideListMetrics(bool compact, int scalePercent = 100) noexcept {
    const SideListMetrics base = compact
        ? SideListMetrics{
              .rowHeight = 24.0F,
              .rowPaddingH = 6.0F,
              .rowGap = 6.0F,
              .glyphSize = 14.0F,
              .fontSize = Style::fontSizeCaption,
              .headingFontSize = 12.0F,
              .headingHeight = 20.0F,
              .viewportPaddingV = Style::spaceSm,
              .listGap = 2.0F,
              .separatorHeight = 9.0F,
              .treeArrowSize = 12.0F,
          }
        : SideListMetrics{};
    if (scalePercent == 100) {
      return base;
    }
    const float scale = static_cast<float>(std::clamp(scalePercent, 75, 200)) / 100.0F;
    const auto scaled = [scale](float value) constexpr noexcept {
      return static_cast<float>(static_cast<int>(value * scale + 0.5F));
    };
    return {
        .rowHeight = scaled(base.rowHeight),
        .rowPaddingH = base.rowPaddingH,
        .rowGap = scaled(base.rowGap),
        .glyphSize = scaled(base.glyphSize),
        .fontSize = scaled(base.fontSize),
        .headingFontSize = scaled(base.headingFontSize),
        .headingHeight = scaled(base.headingHeight),
        .viewportPaddingV = base.viewportPaddingV,
        .listGap = base.listGap,
        .separatorHeight = base.separatorHeight,
        .treeArrowSize = scaled(base.treeArrowSize),
    };
  }
} // namespace luciole
