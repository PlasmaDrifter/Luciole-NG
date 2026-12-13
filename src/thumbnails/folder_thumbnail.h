#pragma once

#include "fs/directory_entries.h"
#include "model/thumbnail_options.h"
#include "render/core/image_decoder.h"
#include "thumbnails/installed_thumbnailers.h"

#include <functional>
#include <gio/gio.h>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace luciole {
  struct FolderThumbnailCandidate {
    std::string path;
    std::string mime;
  };

  // Returns up to `maxCandidates` local visual file candidates inside `folderPath` (direct files first, then one
  // level of subdirectories if fewer than 4 direct candidates exist). Returns empty when the folder has a custom
  // icon, is on a network filesystem under Local policy, or contains no thumbnailable items. Blocking: call on worker.
  std::vector<FolderThumbnailCandidate> discoverFolderCandidates(
      const std::string& folderPath, const std::function<bool(const std::string&)>& networkFilesystem,
      ThumbnailPolicy policy, const InstalledThumbnailers& thumbnailers, GCancellable* cancel,
      std::size_t maxCandidates = 8
  );

  // Builds a DirectoryEntry from `candidate` via lstat for thumbnail loading. Blocking: call on worker.
  std::optional<DirectoryEntry> statFolderCandidate(const FolderThumbnailCandidate& candidate, GCancellable* cancel);

  // Renders up to 4 decoded thumbnails into a Dolphin-style collage image (straight RGBA, transparent background).
  LoadedImageFile composeFolderCollage(std::span<const LoadedImageFile> tiles, int width, int height);
} // namespace luciole
