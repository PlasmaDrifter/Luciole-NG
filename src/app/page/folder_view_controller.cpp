#include "app/page/folder_view_controller.h"

#include "app/page/page_context.h"
#include "browser/browser_controller.h"
#include "browser/folder_views.h"
#include "browser/miller_columns.h"
#include "config/settings.h"
#include "fs/background_job.h"
#include "i18n/i18n.h"

#include <filesystem>

namespace {
  std::vector<luciole::Location> collectSubtreeLocations(const luciole::Location& folder, const std::filesystem::path& root) {
    std::vector<luciole::Location> locations;
    locations.push_back(folder);
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator
             it(root, std::filesystem::directory_options::skip_permission_denied, ec),
             end;
         !ec && it != end; it.increment(ec)) {
      std::error_code entryEc;
      if (it->is_directory(entryEc) && !entryEc) {
        locations.push_back(luciole::Location::fromPath(it->path().native()));
      }
    }
    return locations;
  }
} // namespace

FolderViewController::FolderViewController(
    PageContext& page, luciole::FolderViewService* views, luciole::BrowserController& browser,
    luciole::MillerColumns& miller
)
    : m_page(page), m_views(views), m_browser(browser), m_miller(miller) {}

bool FolderViewController::enabled() const { return m_views != nullptr && m_views->enabled(); }

bool FolderViewController::customized() const {
  const auto view = m_page.browser().folderView();
  return view && !view->empty();
}

bool FolderViewController::sortCustomized() const {
  const auto view = m_page.browser().folderView();
  return view && view->sort;
}

std::optional<luciole::ViewMode> FolderViewController::modeFor(const luciole::Location& folder) const {
  if (!enabled()) {
    return std::nullopt;
  }
  const auto view = m_views->lookup(folder);
  return view ? view->mode : std::nullopt;
}

bool FolderViewController::showThumbnailsFor(const luciole::Location& folder) const {
  if (!enabled()) {
    return true;
  }
  const auto view = m_views->lookup(folder);
  return view && view->showThumbnails ? *view->showThumbnails : true;
}

void FolderViewController::setShowThumbnails(const luciole::Location& folder, bool show) {
  if (!enabled()) {
    m_page.actionError(i18n::tr("actions.view.per-folder-off"));
    return;
  }
  m_views->setShowThumbnails(folder, show);
}

std::optional<bool> FolderViewController::folderThumbnailOverrideFor(const luciole::Location& folder) const {
  return enabled() ? m_views->lookupFolderThumbnail(folder) : std::nullopt;
}

bool FolderViewController::folderThumbnailsFor(const luciole::Location& folder) const {
  return folderThumbnailOverrideFor(folder).value_or(m_page.settings().thumbnails.folderThumbnails);
}

void FolderViewController::setFolderThumbnails(const luciole::Location& folder, bool show, bool recursive) {
  if (!enabled()) {
    m_page.actionError(i18n::tr("actions.view.per-folder-off"));
    return;
  }
  if (!recursive || !folder.nativePath()) {
    m_views->setFolderThumbnails(folder, show);
    if (recursive) {
      m_page.setActionMessage(i18n::trp("actions.view.applied-subtree", 1L));
    }
    return;
  }
  const std::filesystem::path root(*folder.nativePath());
  const std::weak_ptr<int> lifetime = m_lifetime;
  luciole::runJob<std::vector<luciole::Location>>(
      [folder, root] { return collectSubtreeLocations(folder, root); },
      [this, lifetime, show](luciole::JobResult<std::vector<luciole::Location>> result) {
        if (lifetime.expired()) {
          return;
        }
        if (!result) {
          m_page.actionError(result.error().message);
          return;
        }
        m_views->setFolderThumbnailsBatch(*result, show);
        m_page.setActionMessage(i18n::trp("actions.view.applied-subtree", static_cast<long>(result->size())));
      }
  );
}

void FolderViewController::applyModeToFolder(const luciole::Location& folder, luciole::ViewMode mode, bool recursive) {
  if (mode == luciole::ViewMode::Miller) {
    return;
  }
  const auto current = m_page.browser().model().snapshot().location;
  if (!enabled()) {
    if (!recursive && current && *current == folder) {
      m_page.setViewMode(mode);
      return;
    }
    m_page.actionError(i18n::tr("actions.view.per-folder-off"));
    return;
  }
  const auto applySingle = [this, &folder, &current, mode] {
    if (current && *current == folder && m_page.viewMode() == luciole::ViewMode::Miller) {
      m_page.setViewMode(mode);
    } else {
      m_views->setMode(folder, mode);
    }
  };
  if (!recursive || !folder.nativePath()) {
    applySingle();
    if (recursive) {
      m_page.setActionMessage(i18n::trp("actions.view.applied-subtree", 1L));
    }
    return;
  }
  const std::filesystem::path root(*folder.nativePath());
  const std::weak_ptr<int> lifetime = m_lifetime;
  luciole::runJob<std::vector<luciole::Location>>(
      [folder, root] { return collectSubtreeLocations(folder, root); },
      [this, lifetime, folder, mode](luciole::JobResult<std::vector<luciole::Location>> result) {
        if (lifetime.expired()) {
          return;
        }
        if (!result) {
          m_page.actionError(result.error().message);
          return;
        }
        m_views->setModeBatch(*result, mode);
        if (const auto active = m_page.browser().model().snapshot().location;
            active && *active == folder && m_page.viewMode() == luciole::ViewMode::Miller) {
          m_page.setViewMode(mode);
        }
        m_page.setActionMessage(i18n::trp("actions.view.applied-subtree", static_cast<long>(result->size())));
      }
  );
}

std::optional<luciole::Location> FolderViewController::target() const {
  return enabled() ? m_page.browser().model().snapshot().location : std::nullopt;
}

bool FolderViewController::saveSort(const luciole::SortOptions& sort) {
  const auto folder = target();
  if (!folder) {
    return false;
  }
  // The service's changed callback applies it to every page showing this folder.
  m_views->setSort(*folder, sort);
  return true;
}

bool FolderViewController::saveViewMode(luciole::ViewMode mode) {
  if (mode == luciole::ViewMode::Miller || m_page.viewMode() == luciole::ViewMode::Miller) {
    return false;
  }
  const auto folder = target();
  if (!folder) {
    return false;
  }
  m_views->setMode(*folder, mode);
  return true;
}

bool FolderViewController::saveGridIconSize(int size) {
  const auto folder = target();
  if (!folder) {
    return false;
  }
  m_views->setGridIconSize(*folder, size);
  return true;
}

bool FolderViewController::saveListIconSize(int size) {
  if (m_page.viewMode() == luciole::ViewMode::Miller) {
    return false;
  }
  const auto folder = target();
  if (!folder) {
    return false;
  }
  m_views->setListIconSize(*folder, size);
  return true;
}

void FolderViewController::reset(const luciole::Location& folder) { m_views->reset(folder); }

void FolderViewController::apply() {
  if (m_views == nullptr) {
    return;
  }
  const auto before = m_page.browser().model().sort();
  m_browser.reapplyFolderView();
  for (const auto& column : m_miller.columns()) {
    column->browser->reapplyFolderView();
  }
  if (m_page.browser().model().sort() != before) {
    m_page.sortChanged();
  }
  if (!m_miller.enabled()) {
    m_page.showViewMode(m_page.browser().viewport().mode);
  }
  m_page.requestSync();
}
