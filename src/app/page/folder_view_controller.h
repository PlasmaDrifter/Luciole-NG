#pragma once

#include "fs/location.h"
#include "model/directory_options.h"

#include <memory>
#include <optional>
#include <span>

class PageContext;

namespace luciole {
  class BrowserController;
  class FolderViewService;
  class MillerColumns;
} // namespace luciole

// Per-folder sort and view mode: while they are on, the page's sort and Grid/List changes go to the current folder
// instead of the defaults, and every controller of the page follows the folder's settings when they change. File
// pickers pass no service: they keep their own sort and view mode.
class FolderViewController {
public:
  FolderViewController(
      PageContext& page, luciole::FolderViewService* views, luciole::BrowserController& browser,
      luciole::MillerColumns& miller
  );

  bool enabled() const;
  // The current folder has its own sort or view mode.
  bool customized() const;
  bool sortCustomized() const;
  std::optional<luciole::ViewMode> modeFor(const luciole::Location& folder) const;
  bool showThumbnailsFor(const luciole::Location& folder) const;
  void setShowThumbnails(const luciole::Location& folder, bool show);
  std::optional<bool> folderThumbnailOverrideFor(const luciole::Location& folder) const;
  bool folderThumbnailsFor(const luciole::Location& folder) const;
  void setFolderThumbnails(const luciole::Location& folder, bool show);
  void setFolderThumbnailsBatch(std::span<const luciole::Location> folders, bool show);
  void applyModeToFolder(const luciole::Location& folder, luciole::ViewMode mode, bool recursive);
  // Saves `sort` as the current folder's. False when per-folder views are off or no folder is open: the change is
  // then the default's.
  bool saveSort(const luciole::SortOptions& sort);
  // Saves `mode` as the current folder's. False when it changes the default instead: per-folder views are off, or
  // the change enters or leaves column view, which is window-wide.
  bool saveViewMode(luciole::ViewMode mode);
  // Saves the current folder's grid or list icon size when per-folder views are on.
  bool saveGridIconSize(int size);
  bool saveListIconSize(int size);
  void reset(const luciole::Location& folder);
  // The service loaded, was switched on or off, or changed in any page: apply the current folder's settings again.
  void apply();

private:
  std::optional<luciole::Location> target() const;

  PageContext& m_page;
  luciole::FolderViewService* m_views;
  luciole::BrowserController& m_browser;
  luciole::MillerColumns& m_miller;
  std::shared_ptr<int> m_lifetime = std::make_shared<int>(0);
};
