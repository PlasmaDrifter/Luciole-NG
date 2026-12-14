#include "render/text/cairo_text_renderer.h"
#include "test_check.h"
#include "ui/browser/file_view.h"
#include "ui/browser/file_view_metrics.h"
#include "ui/controls/label.h"
#include "ui/controls/scroll_view.h"
#include "ui/controls/virtual_grid_view.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <print>

namespace {
  // Real Pango measurements without a graphics context; file icons stay outside the viewport.
  class TextRenderer final : public Renderer {
  public:
    TextRenderer() { m_text.initialize(nullptr, nullptr); }
    void setTextScale(float scale) {
      m_scale = scale;
      ++m_generation;
    }
    TextMetrics measureText(
        std::string_view text, float size, const TextFont& font, float width, int lines, TextAlign align,
        TextEllipsize ellipsize, bool markup
    ) override {
      return metrics(m_text.measure(1.0F, text, size * m_scale, font, width, lines, align, ellipsize, markup));
    }
    TextMetrics measureFont(float size, const TextFont& font) override {
      return metrics(m_text.measureFont(1.0F, size * m_scale, font));
    }
    void measureTextCursorStops(
        std::string_view, float, const std::vector<std::size_t>&, std::vector<float>&, const TextFont&
    ) override {}
    void measureTextCursorStopsWrapped(
        std::string_view, float, const std::vector<std::size_t>&, float, std::vector<TextCursorStop>&, const TextFont&
    ) override {}
    TextMetrics measureGlyph(char32_t, float) override { std::abort(); }
    TextureManager& textureManager() override { std::abort(); }
    float renderScale() const noexcept override { return 1.0F; }
    std::uint64_t textMetricsGeneration() const noexcept override { return m_generation; }

  private:
    static TextMetrics metrics(const CairoTextRenderer::TextMetrics& m) {
      return {
          .width = m.width,
          .left = m.left,
          .right = m.right,
          .top = m.top,
          .bottom = m.bottom,
          .inkTop = m.inkTop,
          .inkBottom = m.inkBottom,
          .inkLeft = m.inkLeft,
          .inkRight = m.inkRight,
          .capHeight = m.capHeight,
          .lineCount = m.lineCount,
          .alignOffsetX = m.alignOffsetX
      };
    }
    CairoTextRenderer m_text;
    float m_scale = 1.0F;
    std::uint64_t m_generation = 0;
  };

  void testTextInsideHighlight() {
    TextRenderer renderer;
    luciole::BrowserController browser({}, false);
    luciole::FileIconCache icons;
    luciole::ThumbnailService thumbnails;
    luciole::FileViewAdapter adapter(
        browser, icons, thumbnails, luciole::ViewMode::Grid, [] { return 0U; }, [] { return false; }
    );
    adapter.setGridIconSize(160.0F);
    auto tile = adapter.createTile();
    adapter.setTileVisible(*tile, false);
    auto extra = std::make_shared<luciole::EntryExtra>();
    extra->parentDisplayName = "wallpapers";
    const luciole::DirectoryEntry entry{
        .id = 1,
        .place = luciole::Location::fromPath("/fixture/sculpted_ascent_light.webp"),
        .name = "sculpted_ascent_light.webp",
        .type = luciole::FileType::Regular,
        .size = 4096,
        .modifiedSeconds = 12345,
        .extra = extra
    };
    bool wrapped = false;
    std::uint64_t generation = 0;
    for (const float scale : {1.0F, 16.0F / 14.0F, 24.0F / 14.0F, 2.0F}) {
      renderer.setTextScale(scale);
      for (const auto density : {luciole::ViewDensity::Compact, luciole::ViewDensity::Comfortable}) {
        for (const bool captions : {false, true}) {
          for (const bool context : {false, true}) {
            auto shown = entry;
            if (!context) {
              shown.extra.reset();
            }
            browser.model().applySnapshot(
                {.generation = ++generation,
                 .location = luciole::Location::fromPath("/fixture"),
                 .status = luciole::DirectoryStatus::Ready,
                 .entries = {shown},
                 .error = {},
                 .monitorError = {}}
            );
            for (const bool gutters : {true, false}) {
              const luciole::BrowsePresentation presentation{
                  .density = density,
                  .captions = {.size = captions, .type = captions, .modified = captions},
                  .showEmblems = false,
                  .selectionGutters = gutters
              };
              adapter.setPresentation(presentation, false);
              for (const float width : {200.0F, 204.6F, 242.4F}) {
                const auto grid = luciole::gridMetrics(renderer, 160.0F, presentation, context);
                tile->setSize(width, grid.height);
                adapter.bindTile(*tile, 0, false, true);
                tile->layout(renderer);
                const auto& highlight = *tile->children().front();
                std::vector<const Label*> labels;
                for (const auto& child : tile->children()) {
                  const auto* label = dynamic_cast<const Label*>(child.get());
                  if (label != nullptr && label->visible()) {
                    labels.push_back(label);
                  }
                }
                std::ranges::sort(labels, {}, &Label::y);
                float previousBottom = 0.0F;
                for (const auto* label : labels) {
                  const bool name = label->text() == entry.name;
                  const auto ink = renderer.measureText(
                      label->text(), label->fontSize(), label->font(), label->textWrapWidth(), name ? 2 : 1,
                      label->textAlign(), label->ellipsize(), false
                  );
                  wrapped = wrapped || (name && ink.lineCount == 2);
                  const float top = label->y() + label->baselineOffset() + ink.inkTop;
                  const float bottom = label->y() + label->baselineOffset() + ink.inkBottom;
                  TEST_CHECK(top >= highlight.y() - 1.0F);
                  TEST_CHECK(bottom <= highlight.y() + highlight.height() + 1.0F);
                  TEST_CHECK(label->y() + label->height() <= highlight.y() + highlight.height() + 0.01F);
                  TEST_CHECK(top >= previousBottom - 1.0F);
                  previousBottom = bottom;
                }
              }
            }
          }
        }
      }
    }
    TEST_CHECK(wrapped);
  }

  void testCompactColumnMajorLayout() {
    TextRenderer renderer;
    luciole::BrowserController browser({}, false);
    luciole::FileIconCache icons;
    luciole::ThumbnailService thumbnails;
    const auto modifiers = [] { return 0U; };
    const auto showFocus = [] { return false; };
    luciole::FileViewAdapter listAdapter(browser, icons, thumbnails, luciole::ViewMode::List, modifiers, showFocus);
    luciole::FileViewAdapter compactAdapter(browser, icons, thumbnails, luciole::ViewMode::Compact, modifiers, showFocus);
    luciole::FileViewAdapter gridAdapter(browser, icons, thumbnails, luciole::ViewMode::Grid, modifiers, showFocus);

    std::vector<luciole::DirectoryEntry> entries;
    const std::vector<std::string> names = {
        "a.txt", "b.txt", "c.txt", "d.txt", "very_long_document_name_in_second_column.pdf", "f.txt"
    };
    for (std::size_t i = 0; i < names.size(); ++i) {
      entries.push_back(
          {.id = static_cast<luciole::EntryId>(i + 1),
           .place = luciole::Location::fromPath("/fixture/" + names[i]),
           .name = names[i],
           .type = luciole::FileType::Regular,
           .size = 1024,
           .modifiedSeconds = 12345}
      );
    }
    browser.model().applySnapshot(
        {.generation = 1,
         .location = luciole::Location::fromPath("/fixture"),
         .status = luciole::DirectoryStatus::Ready,
         .entries = entries,
         .error = {},
         .monitorError = {}}
    );

    VirtualGridView view;
    view.setSize(400.0F, 130.0F);
    view.setCellHeight(36.0F);
    view.setMinCellWidth(120.0F);
    view.setRowGap(2.0F);
    view.setColumnGap(8.0F);

    // Switching across List -> Compact -> Grid -> Compact adapters must safely retire pooled tiles.
    view.setAdapter(&listAdapter);
    view.layout(renderer);
    view.setFlow(VirtualGridFlow::ColumnMajorHorizontal);
    view.setAdapter(&compactAdapter);
    view.layout(renderer);
    view.setFlow(VirtualGridFlow::RowMajorVertical);
    view.setAdapter(&gridAdapter);
    view.layout(renderer);
    view.setFlow(VirtualGridFlow::ColumnMajorHorizontal);
    view.setAdapter(&compactAdapter);
    view.layout(renderer);

    // 130px height with 36px rows and 2px row gaps fits 3 rows per column -> 2 columns of 3 items.
    const auto r0 = view.itemRect(0);
    const auto r1 = view.itemRect(1);
    const auto r3 = view.itemRect(3);
    const auto r4 = view.itemRect(4);
    TEST_CHECK(r0.has_value() && r1.has_value() && r3.has_value() && r4.has_value());
    TEST_CHECK(r1->x == r0->x && r1->y > r0->y);
    TEST_CHECK(r3->x > r0->x + r0->width);
    TEST_CHECK(r4->x == r3->x && r4->y > r3->y);
    // Second column holds the long filename, so its width must exceed the short first column.
    TEST_CHECK(r4->width > r0->width);
    TEST_CHECK(view.scrollView().orientation() == ScrollOrientation::Horizontal);
    TEST_CHECK(view.verticalIndex(0, 1) == 1);
    TEST_CHECK(view.horizontalIndex(0, 1) == 3);
    TEST_CHECK(view.horizontalIndex(4, -1) == 1);
    TEST_CHECK(view.itemAtScene(r1->x + 12.0F, r1->y + 12.0F) == std::optional<std::size_t>{1});
    TEST_CHECK(!view.itemAtScene(r0->x + 12.0F, r0->y + r0->height + 1.0F).has_value());

    // Re-sorting moves the long filename into column 0 and must invalidate cached compact widths.
    browser.model().setSort({.field = luciole::SortField::Name, .descending = true});
    view.notifyDataChanged();
    view.layout(renderer);
    const auto reversed0 = view.itemRect(0);
    const auto reversed3 = view.itemRect(3);
    TEST_CHECK(reversed0.has_value() && reversed3.has_value());
    TEST_CHECK(reversed0->width > reversed3->width);

    // Font scale changes must invalidate cached compact widths and horizontal column plans.
    renderer.setTextScale(1.5F);
    view.layout(renderer);
    const auto scaled0 = view.itemRect(0);
    TEST_CHECK(scaled0.has_value() && scaled0->width >= reversed0->width);
  }
} // namespace

int main() {
  testTextInsideHighlight();
  testCompactColumnMajorLayout();
  std::println("file grid layout checks passed");
}
