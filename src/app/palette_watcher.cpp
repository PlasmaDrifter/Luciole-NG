#include "app/palette_watcher.h"

#include "core/log.h"
#include "fs/directory_watch.h"
#include "ui/palette_file.h"

#include <glib.h>

namespace {
  constexpr auto kLog = Logger("palette");
}

luciole::PaletteWatcher::PaletteWatcher(
    ColorScheme scheme, ThemePreset preset, double highlightOpacity, double hoverOpacity
)
    : m_path(palettePath()), m_scheme(scheme), m_preset(preset), m_highlightOpacity(highlightOpacity),
      m_hoverOpacity(hoverOpacity) {
  watch();
  reload();
}

luciole::PaletteWatcher::~PaletteWatcher() {
  if (m_debounce) {
    g_source_destroy(m_debounce);
    g_source_unref(m_debounce);
  }
}

void luciole::PaletteWatcher::setScheme(ColorScheme scheme) {
  setTheme(scheme, m_preset, m_highlightOpacity, m_hoverOpacity);
}

void luciole::PaletteWatcher::setTheme(
    ColorScheme scheme, ThemePreset preset, double highlightOpacity, double hoverOpacity
) {
  if (scheme == m_scheme
      && preset == m_preset
      && highlightOpacity == m_highlightOpacity
      && hoverOpacity == m_hoverOpacity) {
    return;
  }
  m_scheme = scheme;
  m_preset = preset;
  m_highlightOpacity = highlightOpacity;
  m_hoverOpacity = hoverOpacity;
  reload();
}

void luciole::PaletteWatcher::reload() {
  Palette resolved;
  if (m_preset == ThemePreset::Noctalia) {
    auto loaded = loadPalette(m_path, m_scheme);
    if (!loaded) {
      kLog.warn("{}", loaded.error());
      return;
    }
    resolved = *loaded;
  } else {
    resolved = presetPalette(m_preset, m_scheme);
  }
  applyHighlightOpacities(resolved, m_highlightOpacity, m_hoverOpacity);
  setPalette(resolved);
}

void luciole::PaletteWatcher::scheduleReload() {
  // Template writers may truncate, write and rename in quick succession; apply the settled file once.
  if (m_debounce) {
    g_source_destroy(m_debounce);
    g_source_unref(m_debounce);
  }
  m_debounce = g_timeout_source_new(100);
  g_source_set_callback(
      m_debounce,
      [](gpointer data) -> gboolean {
        auto* self = static_cast<PaletteWatcher*>(data);
        g_source_unref(std::exchange(self->m_debounce, nullptr));
        self->watch();
        self->reload();
        return G_SOURCE_REMOVE;
      },
      this, nullptr
  );
  g_source_attach(m_debounce, g_main_context_default());
}

void luciole::PaletteWatcher::watch() {
  const auto folder = m_path.parent_path();
  std::error_code error;
  const auto target = std::filesystem::is_directory(folder, error) ? folder : folder.parent_path();
  if (target == m_watched && m_monitor) {
    return;
  }
  m_watched = target;
  m_monitor = DirectoryWatch::start(target, [this, folder](const std::filesystem::path& path) {
    if (path == m_path || path == folder) {
      scheduleReload();
    }
  });
}
