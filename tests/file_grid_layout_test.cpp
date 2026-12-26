#include "core/input/key_modifiers.h"
#include "render/animation/animation_manager.h"
#include "render/scene/input_dispatcher.h"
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
#include <string>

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

  void testLiveInsertion() {
    const auto file = [](luciole::EntryId id, const std::string& name) {
      return luciole::DirectoryEntry{
          .id = id,
          .place = luciole::Location::fromPath("/fixture/" + name),
          .name = name,
          .type = luciole::FileType::Regular,
          .size = {},
          .modifiedSeconds = {}
      };
    };
    for (const auto mode : {luciole::ViewMode::List, luciole::ViewMode::Grid}) {
      luciole::BrowserController browser({}, false);
      luciole::FileIconCache icons;
      luciole::ThumbnailService thumbnails;
      luciole::FileViewAdapter adapter(browser, icons, thumbnails, mode, [] { return 0U; }, [] { return false; });
      AnimationManager animations;
      auto tile = adapter.createTile();
      tile->setAnimationManager(&animations);
      const auto bind = [&](std::size_t index) {
        adapter.setTileVisible(*tile, true);
        adapter.bindTile(*tile, index, false, false);
      };
      luciole::DirectorySnapshot listing{
          .generation = 1,
          .location = luciole::Location::fromPath("/fixture"),
          .status = luciole::DirectoryStatus::Ready,
          .entries = {file(1, "b"), file(2, "c"), file(4, "d")},
          .error = {},
          .monitorError = {}
      };
      browser.model().applySnapshot(listing);
      bind(0);
      adapter.finishLayout();
      TEST_CHECK(animations.hasActive());
      animations.reduceMotion();
      animations.tick(0);

      // A new file sorts ahead of the visible entry, reusing its slot in the same viewport.
      ++listing.generation;
      listing.entries = {file(3, "a"), file(1, "b"), file(2, "c"), file(4, "d")};
      browser.model().applySnapshot(listing);
      bind(0);
      TEST_CHECK(tile->opacity() == 1.0F);
      TEST_CHECK(tile->translateY() == 0.0F);
      TEST_CHECK(!animations.hasActive());

      // Scrolling an older file into view in the same layout still starts its reveal.
      bind(2);
      TEST_CHECK(animations.hasActive());
      adapter.finishLayout();
      bind(0);
      TEST_CHECK(!animations.hasActive());

      // A metadata publication can share a frame with a scroll. Only arrivals skip the reveal.
      ++listing.generation;
      auto updated = file(1, "b");
      updated.size = 42;
      listing.entries = {file(3, "a"), updated, file(2, "c"), file(4, "d")};
      browser.model().applySnapshot(listing);
      bind(3);
      TEST_CHECK(animations.hasActive());
    }
  }

  void testCatalogueRowMovesWhileRefreshing() {
    luciole::BrowserController browser({}, false);
    luciole::FileIconCache icons;
    luciole::ThumbnailService thumbnails;
    luciole::FileViewAdapter adapter(
        browser, icons, thumbnails, luciole::ViewMode::List, [] { return 0U; }, [] { return false; }
    );
    auto first = adapter.createTile();
    auto second = adapter.createTile();
    luciole::BrowseCatalogue catalogue;
    catalogue.folder = std::make_shared<const luciole::Location>(luciole::Location::fromPath("/fixture"));
    catalogue.names = "b";
    catalogue.items.push_back({.id = 1, .length = 1, .type = luciole::FileType::Regular});
    luciole::DirectoryEntry file{
        .id = 1,
        .place = catalogue.folder->child("b"),
        .name = "b",
        .type = luciole::FileType::Regular,
        .size = 123,
        .modifiedSeconds = {}
    };
    luciole::DirectorySnapshot listing{
        .generation = 1,
        .location = *catalogue.folder,
        .status = luciole::DirectoryStatus::Ready,
        .entries = luciole::DirectoryEntries(catalogue).withFacts({{0, file}}),
        .error = {},
        .monitorError = {}
    };
    const auto hasSize = [](this const auto& self, const Node& node) -> bool {
      if (const auto* label = dynamic_cast<const Label*>(&node); label && label->text().contains("123")) {
        return true;
      }
      return std::ranges::any_of(node.children(), [&](const auto& child) { return self(*child); });
    };
    browser.model().applySnapshot(listing);
    adapter.setTileVisible(*first, true);
    adapter.bindTile(*first, 0, false, false);
    adapter.finishLayout();
    TEST_CHECK(hasSize(*first));

    catalogue.names += 'a';
    catalogue.items.push_back({.id = 2, .offset = 1, .length = 1, .type = luciole::FileType::Regular});
    const auto refresh = [&] {
      ++listing.generation;
      listing.entries = luciole::DirectoryEntries(catalogue);
      browser.model().applySnapshot(listing);
      adapter.setTileVisible(*first, true);
      adapter.bindTile(*first, 0, false, false);
      adapter.setTileVisible(*second, true);
      adapter.bindTile(*second, 1, false, false);
      adapter.finishLayout();
    };
    refresh();
    TEST_CHECK(browser.model().entry(1)->metadataPending);
    TEST_CHECK(!hasSize(*first));
    TEST_CHECK(hasSize(*second));

    // Switching views destroys the old pool. A later visit must not resurrect its cached details.
    adapter.destroyTile(*first);
    adapter.destroyTile(*second);
    first = adapter.createTile();
    second = adapter.createTile();
    refresh();
    TEST_CHECK(!hasSize(*second));

    // Rebind a known entry to exercise replacement independently of the view switch.
    listing.entries = listing.entries.withFacts({{0, file}});
    browser.model().applySnapshot(listing);
    adapter.bindTile(*second, 1, false, false);
    adapter.finishLayout();
    TEST_CHECK(hasSize(*second));

    // Replacing b with another file at the same path must retire its presentation.
    catalogue.items.front().id = 3;
    refresh();
    TEST_CHECK(!hasSize(*second));
  }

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

  void testListDragSelection() {
    struct HeadlessListAdapter final : VirtualGridAdapter {
      luciole::FileViewAdapter& inner;
      explicit HeadlessListAdapter(luciole::FileViewAdapter& adapter) : inner(adapter) {}
      std::size_t itemCount() const override { return inner.itemCount(); }
      [[nodiscard]] std::unique_ptr<Node> createTile() override { return inner.createTile(); }
      void setTileVisible(Node& tile, bool visible) override { inner.setTileVisible(tile, visible); }
      void releaseTile(Node& tile, Renderer& renderer) override { inner.releaseTile(tile, renderer); }
      void destroyTile(Node& tile) override { inner.destroyTile(tile); }
      void bindTile(Node& tile, std::size_t index, bool selected, bool hovered) override {
        inner.bindTile(tile, index, selected, hovered);
      }
      bool onPointerPress(std::size_t index, float x, float y, float w, float h) override {
        return inner.onPointerPress(index, x, y, w, h);
      }
      bool onPointerDrag(std::optional<std::size_t> index, float x, float y, float w, float h) override {
        return inner.onPointerDrag(index, x, y, w, h);
      }
      PointerReleaseResult onPointerRelease(std::optional<std::size_t> index) override {
        return inner.onPointerRelease(index);
      }
      void onPointerCancel() override { inner.onPointerCancel(); }
      bool onBackgroundPointerPress() override { return inner.onBackgroundPointerPress(); }
      bool onAreaSelection(const std::vector<std::size_t>& indices) override { return inner.onAreaSelection(indices); }
      bool areaSelectionCurrent() const override { return inner.areaSelectionCurrent(); }
      bool itemHitTest(std::size_t index, float x, float y, float w, float h) const override {
        return inner.itemHitTest(index, x, y, w, h);
      }
      void onActivate(std::size_t index) override { inner.onActivate(index); }
    };
    TextRenderer renderer;
    luciole::BrowserController browser({}, false);
    luciole::FileIconCache icons;
    luciole::ThumbnailService thumbnails;
    std::uint32_t modifiers = 0;
    luciole::FileViewAdapter fileAdapter(
        browser, icons, thumbnails, luciole::ViewMode::List, [&] { return modifiers; }, [] { return true; }
    );
    luciole::DetailsColumns columns{};
    columns.showType = true;
    columns.showSize = true;
    columns.showModified = false;
    columns.nameWidth = 220.0F;
    columns.typeWidth = 180.0F;
    columns.sizeWidth = 120.0F;
    fileAdapter.setDetailsColumns(columns);
    fileAdapter.setActivationMode(luciole::ActivationMode::SingleClick);
    std::vector<luciole::EntryId> activated;
    std::vector<luciole::EntryId> dragged;
    fileAdapter.setActivateCallback([&](luciole::EntryId id) { activated.push_back(id); });
    fileAdapter.setDragCallback([&](const auto& ids) { dragged = ids; }, [] {});
    HeadlessListAdapter adapter(fileAdapter);

    std::vector<luciole::DirectoryEntry> entries;
    for (luciole::EntryId id = 1; id <= 4; ++id) {
      entries.push_back(
          {.id = id,
           .place = luciole::Location::fromPath("/fixture/f" + std::to_string(id)),
           .name = "f" + std::to_string(id),
           .type = luciole::FileType::Regular,
           .size = 100,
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
    view.setColumns(1);
    view.setSquareCells(false);
    view.setCellHeight(36.0F);
    view.setRowGap(2.0F);
    view.setColumnGap(0.0F);
    view.setSize(600.0F, 240.0F);
    view.setAdapter(&adapter);
    view.layout(renderer);

    InputDispatcher input;
    input.setSceneRoot(&view);
    const auto r0 = view.itemRect(0);
    const auto r1 = view.itemRect(1);
    const auto r2 = view.itemRect(2);
    const auto r3 = view.itemRect(3);
    TEST_CHECK(r0.has_value() && r1.has_value() && r2.has_value() && r3.has_value());
    const float emptyNameX = 180.0F;
    const float emptySizeX = 500.0F;

    // 1. Clicking (no drag) in empty horizontal area of row 1 still activates it.
    input.pointerEnter(emptyNameX, r1->y + r1->height * 0.5F, 1);
    input.pointerButton(emptyNameX, r1->y + r1->height * 0.5F, BTN_LEFT, true, 2, 10, false);
    input.pointerButton(emptyNameX, r1->y + r1->height * 0.5F, BTN_LEFT, false, 3, 20, false);
    TEST_CHECK(dragged.empty());
    TEST_CHECK(activated == std::vector<luciole::EntryId>{2});

    // 2. Dragging in empty Name column area across rows 0..2 rubber-band selects rows 1..3 without a file drag.
    activated.clear();
    dragged.clear();
    view.layout(renderer);
    input.pointerMotion(emptyNameX, r0->y + r0->height * 0.5F, 4);
    input.pointerButton(emptyNameX, r0->y + r0->height * 0.5F, BTN_LEFT, true, 5, 30, false);
    input.pointerMotion(emptyNameX, r2->y + r2->height * 0.5F, 6);
    input.pointerButton(emptyNameX, r2->y + r2->height * 0.5F, BTN_LEFT, false, 7, 40, false);
    TEST_CHECK(dragged.empty());
    TEST_CHECK(activated.empty());
    TEST_CHECK(
        browser.model().selection().selected.size() == 3
        && browser.model().selection().selected.contains(1)
        && browser.model().selection().selected.contains(2)
        && browser.model().selection().selected.contains(3)
    );

    // 3. Ctrl-dragging in empty Size column whitespace preserves selection and adds row 4.
    modifiers = KeyMod::Ctrl;
    view.layout(renderer);
    input.pointerMotion(emptySizeX, r3->y + r3->height * 0.5F, 8);
    input.pointerButton(emptySizeX, r3->y + r3->height * 0.5F, BTN_LEFT, true, 9, 50, false);
    input.pointerMotion(emptySizeX - 20.0F, r3->y + r3->height * 0.5F, 10);
    input.pointerButton(emptySizeX - 20.0F, r3->y + r3->height * 0.5F, BTN_LEFT, false, 11, 60, false);
    modifiers = 0;
    TEST_CHECK(dragged.empty());
    TEST_CHECK(
        browser.model().selection().selected.size() == 4
        && browser.model().selection().selected.contains(4)
    );

    // 4. Dragging directly on the item's icon/name starts a file drag instead of area selection.
    browser.model().clearSelection();
    view.layout(renderer);
    input.pointerMotion(r0->x + 20.0F, r0->y + r0->height * 0.5F, 12);
    input.pointerButton(r0->x + 20.0F, r0->y + r0->height * 0.5F, BTN_LEFT, true, 13, 70, false);
    input.pointerMotion(r2->x + 20.0F, r2->y + r2->height * 0.5F, 14);
    input.pointerButton(r2->x + 20.0F, r2->y + r2->height * 0.5F, BTN_LEFT, false, 15, 80, false);
    TEST_CHECK(dragged == std::vector<luciole::EntryId>{1});
    TEST_CHECK(activated.empty());
  }
} // namespace

int main() {
  testLiveInsertion();
  testCatalogueRowMovesWhileRefreshing();
  testTextInsideHighlight();
  testCompactColumnMajorLayout();
  testListDragSelection();
  std::println("file grid layout checks passed");
}
