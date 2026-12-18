#include "thumbnails/folder_thumbnail.h"

#include "core/log.h"
#include "fs/custom_icons.h"
#include "fs/gio_ptr.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <memory>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace {
  namespace fs = std::filesystem;

  constexpr std::size_t kMaxDirectEntries = 256;
  constexpr std::size_t kMaxSubdirs = 8;
  constexpr std::size_t kMaxSubdirEntries = 64;

  bool isHiddenOrBackup(std::string_view name) {
    return name.empty() || name.front() == '.' || name.back() == '~';
  }

  bool isVisualThumbnailMime(const std::string& mime, const luciole::InstalledThumbnailers& thumbnailers) {
    if (mime.empty()) {
      return false;
    }
    if (mime.starts_with("image/") || mime.starts_with("video/") || mime == "application/pdf") {
      return true;
    }
    return !mime.starts_with("audio/") && thumbnailers.contains(mime);
  }

  std::string guessMimeForName(const char* name) {
    const luciole::GString guessed(g_content_type_guess(name, nullptr, 0, nullptr));
    if (!guessed) {
      return {};
    }
    const luciole::GString mime(g_content_type_get_mime_type(guessed.get()));
    return mime ? std::string(mime.get()) : std::string{};
  }

  std::string joinChild(const std::string& folder, std::string_view name) {
    std::string path = folder;
    if (!path.ends_with('/')) {
      path.push_back('/');
    }
    path.append(name);
    return path;
  }

  struct DirCloser {
    void operator()(DIR* dir) const {
      if (dir != nullptr) {
        ::closedir(dir);
      }
    }
  };

  void scanDirectory(
      const std::string& folderPath, const luciole::InstalledThumbnailers& thumbnailers, GCancellable* cancel,
      std::size_t maxEntries, std::vector<luciole::FolderThumbnailCandidate>& files,
      std::vector<std::string>* subdirs
  ) {
    const int rawFd = ::open(folderPath.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (rawFd < 0) {
      return;
    }
    const std::unique_ptr<DIR, DirCloser> dir(::fdopendir(rawFd));
    if (!dir) {
      ::close(rawFd);
      return;
    }
    const int dirfdNum = ::dirfd(dir.get());
    std::size_t seen = 0;
    while (seen < maxEntries && !g_cancellable_is_cancelled(cancel)) {
      const dirent* entry = ::readdir(dir.get());
      if (entry == nullptr) {
        break;
      }
      const std::string_view name(entry->d_name);
      if (isHiddenOrBackup(name)) {
        continue;
      }
      ++seen;
      unsigned char kind = entry->d_type;
      if (kind == DT_UNKNOWN) {
        struct stat st{};
        if (::fstatat(dirfdNum, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
          continue;
        }
        if (S_ISREG(st.st_mode)) {
          kind = DT_REG;
        } else if (S_ISDIR(st.st_mode)) {
          kind = DT_DIR;
        }
      }
      if (kind == DT_REG) {
        auto mime = guessMimeForName(entry->d_name);
        if (isVisualThumbnailMime(mime, thumbnailers)) {
          files.push_back({.path = joinChild(folderPath, name), .mime = std::move(mime)});
        }
      } else if (kind == DT_DIR && subdirs != nullptr) {
        subdirs->push_back(joinChild(folderPath, name));
      }
    }
  }

  struct SlotRect {
    float x;
    float y;
    float w;
    float h;
  };

  std::array<float, 4> sampleBilinear(const LoadedImageFile& src, float sx, float sy) {
    const float clampedX = std::clamp(sx, 0.0F, static_cast<float>(src.width - 1));
    const float clampedY = std::clamp(sy, 0.0F, static_cast<float>(src.height - 1));
    const int x0 = static_cast<int>(std::floor(clampedX));
    const int y0 = static_cast<int>(std::floor(clampedY));
    const int x1 = std::min(x0 + 1, src.width - 1);
    const int y1 = std::min(y0 + 1, src.height - 1);
    const float fx = clampedX - static_cast<float>(x0);
    const float fy = clampedY - static_cast<float>(y0);
    const auto pixel = [&](int x, int y) -> std::array<float, 4> {
      const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(src.width) + x) * 4U;
      const float a = static_cast<float>(src.rgba[idx + 3]) / 255.0F;
      return {
          (static_cast<float>(src.rgba[idx]) / 255.0F) * a,
          (static_cast<float>(src.rgba[idx + 1]) / 255.0F) * a,
          (static_cast<float>(src.rgba[idx + 2]) / 255.0F) * a,
          a
      };
    };
    const auto p00 = pixel(x0, y0);
    const auto p10 = pixel(x1, y0);
    const auto p01 = pixel(x0, y1);
    const auto p11 = pixel(x1, y1);
    std::array<float, 4> out{};
    for (std::size_t c = 0; c < 4; ++c) {
      const float top = p00[c] + (p10[c] - p00[c]) * fx;
      const float bot = p01[c] + (p11[c] - p01[c]) * fx;
      out[c] = top + (bot - top) * fy;
    }
    return out;
  }

  float roundedRectSdf(float px, float py, float halfW, float halfH, float radius) {
    const float qx = std::abs(px) - (halfW - radius);
    const float qy = std::abs(py) - (halfH - radius);
    const float outside = std::hypot(std::max(qx, 0.0F), std::max(qy, 0.0F));
    const float inside = std::min(std::max(qx, qy), 0.0F);
    return outside + inside - radius;
  }

  void drawSlot(LoadedImageFile& dst, const LoadedImageFile& src, SlotRect slot) {
    if (src.width <= 0 || src.height <= 0 || src.rgba.size() < static_cast<std::size_t>(src.width) * src.height * 4) {
      return;
    }
    const float radius = std::clamp(std::min(slot.w, slot.h) * 0.12F, 1.5F, 6.0F);
    const float halfW = slot.w * 0.5F;
    const float halfH = slot.h * 0.5F;
    const float centerX = slot.x + halfW;
    const float centerY = slot.y + halfH;
    // Cover-fit: scale so the slot is filled completely and center-crop overflow.
    const float scale = std::max(slot.w / static_cast<float>(src.width), slot.h / static_cast<float>(src.height));
    const float invScale = 1.0F / scale;
    const float srcCenterX = (static_cast<float>(src.width) - 1.0F) * 0.5F;
    const float srcCenterY = (static_cast<float>(src.height) - 1.0F) * 0.5F;
    const int minX = std::max(0, static_cast<int>(std::floor(slot.x)));
    const int maxX = std::min(dst.width - 1, static_cast<int>(std::ceil(slot.x + slot.w)));
    const int minY = std::max(0, static_cast<int>(std::floor(slot.y)));
    const int maxY = std::min(dst.height - 1, static_cast<int>(std::ceil(slot.y + slot.h)));
    const float step = invScale * 0.25F;
    for (int y = minY; y <= maxY; ++y) {
      for (int x = minX; x <= maxX; ++x) {
        const float px = (static_cast<float>(x) + 0.5F) - centerX;
        const float py = (static_cast<float>(y) + 0.5F) - centerY;
        const float dist = roundedRectSdf(px, py, halfW, halfH, radius);
        const float coverage = std::clamp(0.5F - dist, 0.0F, 1.0F);
        if (coverage <= 0.0F) {
          continue;
        }
        const float sx = srcCenterX + px * invScale;
        const float sy = srcCenterY + py * invScale;
        // 2x2 axis-aligned supersampling avoids shimmer when downscaling sharp photos into mini tiles.
        std::array<float, 4> premul{};
        for (const auto& [ox, oy] :
             {std::pair{-step, -step}, std::pair{step, -step}, std::pair{-step, step}, std::pair{step, step}}) {
          const auto sample = sampleBilinear(src, sx + ox, sy + oy);
          for (std::size_t c = 0; c < 4; ++c) {
            premul[c] += sample[c] * 0.25F;
          }
        }
        // Subtle neutral backing behind transparent regions so alpha artwork remains legible over folder colors.
        constexpr float kBackdropAlpha = 0.20F;
        constexpr float kBackdropChannel = 0.50F * kBackdropAlpha;
        const float invSrcA = 1.0F - premul[3];
        float outR = premul[0] + kBackdropChannel * invSrcA;
        float outG = premul[1] + kBackdropChannel * invSrcA;
        float outB = premul[2] + kBackdropChannel * invSrcA;
        float outA = premul[3] + kBackdropAlpha * invSrcA;
        // Subtle 1px dark rim inside the rounded edge to separate adjacent tiles and bright edges.
        const float borderMask = std::clamp(1.0F - std::max(0.0F, -dist), 0.0F, 1.0F) * 0.28F;
        outR *= 1.0F - borderMask;
        outG *= 1.0F - borderMask;
        outB *= 1.0F - borderMask;
        outA = outA + (1.0F - outA) * borderMask;

        const float finalA = std::clamp(outA * coverage, 0.0F, 1.0F);
        if (finalA <= 0.0F) {
          continue;
        }
        const float unpremul = coverage / finalA;
        const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(dst.width) + x) * 4U;
        dst.rgba[idx] = static_cast<std::uint8_t>(std::lround(std::clamp(outR * unpremul, 0.0F, 1.0F) * 255.0F));
        dst.rgba[idx + 1] = static_cast<std::uint8_t>(std::lround(std::clamp(outG * unpremul, 0.0F, 1.0F) * 255.0F));
        dst.rgba[idx + 2] = static_cast<std::uint8_t>(std::lround(std::clamp(outB * unpremul, 0.0F, 1.0F) * 255.0F));
        dst.rgba[idx + 3] = static_cast<std::uint8_t>(std::lround(finalA * 255.0F));
      }
    }
  }
} // namespace

std::vector<luciole::FolderThumbnailCandidate> luciole::discoverFolderCandidates(
    const std::string& folderPath, const std::function<bool(const std::string&)>& networkFilesystem,
    ThumbnailPolicy policy, const InstalledThumbnailers& thumbnailers, GCancellable* cancel,
    std::size_t maxCandidates
) {
  if (policy == ThumbnailPolicy::Never || g_cancellable_is_cancelled(cancel)) {
    return {};
  }
  if (policy == ThumbnailPolicy::Local && networkFilesystem && networkFilesystem(folderPath)) {
    return {};
  }
  if (const auto custom = customFolderIcon(folderPath)) {
    // Only suppress folder collages when an actual local custom image file is set on the folder.
    if (!custom->filePath.empty()
        && !(policy == ThumbnailPolicy::Local && networkFilesystem && networkFilesystem(custom->filePath))) {
      struct stat customStat{};
      if (::lstat(custom->filePath.c_str(), &customStat) == 0 && S_ISREG(customStat.st_mode)
          && ::access(custom->filePath.c_str(), R_OK) == 0) {
        logDebug("[thumbnail] skipping folder collage for custom image icon: {}", folderPath);
        return {};
      }
    }
  }
  std::vector<FolderThumbnailCandidate> direct;
  std::vector<std::string> subdirs;
  scanDirectory(folderPath, thumbnailers, cancel, kMaxDirectEntries, direct, &subdirs);
  std::ranges::sort(direct, {}, &FolderThumbnailCandidate::path);
  if (direct.size() > maxCandidates) {
    direct.resize(maxCandidates);
  }
  if (direct.size() < 4 && !subdirs.empty() && !g_cancellable_is_cancelled(cancel)) {
    std::ranges::sort(subdirs);
    if (subdirs.size() > kMaxSubdirs) {
      subdirs.resize(kMaxSubdirs);
    }
    for (const auto& subdir : subdirs) {
      if (direct.size() >= maxCandidates || g_cancellable_is_cancelled(cancel)) {
        break;
      }
      if (policy == ThumbnailPolicy::Local && networkFilesystem && networkFilesystem(subdir)) {
        continue;
      }
      std::vector<FolderThumbnailCandidate> nested;
      scanDirectory(subdir, thumbnailers, cancel, kMaxSubdirEntries, nested, nullptr);
      std::ranges::sort(nested, {}, &FolderThumbnailCandidate::path);
      for (auto& candidate : nested) {
        direct.push_back(std::move(candidate));
        if (direct.size() >= maxCandidates) {
          break;
        }
      }
    }
  }
  return direct;
}

std::optional<luciole::DirectoryEntry>
luciole::statFolderCandidate(const FolderThumbnailCandidate& candidate, GCancellable* cancel) {
  if (g_cancellable_is_cancelled(cancel)) {
    return std::nullopt;
  }
  struct stat st{};
  if (::lstat(candidate.path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_mtim.tv_sec < 0) {
    return std::nullopt;
  }
  DirectoryEntry entry;
  entry.place = Location::fromPath(candidate.path);
  entry.name = fs::path(candidate.path).filename().string();
  entry.type = FileType::Regular;
  entry.size = static_cast<std::uint64_t>(st.st_size);
  entry.modifiedSeconds = static_cast<std::uint64_t>(st.st_mtim.tv_sec);
  entry.contentType = InternedText(candidate.mime);
  entry.tags.identity = true;
  entry.tags.device = st.st_dev;
  entry.tags.inode = st.st_ino;
  return entry;
}

LoadedImageFile luciole::composeFolderCollage(std::span<const LoadedImageFile> tiles, int width, int height) {
  LoadedImageFile output;
  if (tiles.empty() || width <= 0 || height <= 0) {
    return output;
  }
  output.width = width;
  output.height = height;
  output.rgba.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U, 0);
  const std::size_t count = std::min<std::size_t>(tiles.size(), 4);
  const float fw = static_cast<float>(width);
  const float fh = static_cast<float>(height);
  const float gap = static_cast<float>(std::max(2, std::min(width, height) / 24));
  const float halfW = (fw - gap) * 0.5F;
  const float halfH = (fh - gap) * 0.5F;
  if ((count >= 2 && halfW <= 0.0F) || (count >= 3 && halfH <= 0.0F)) {
    return {};
  }
  if (count == 1) {
    drawSlot(output, tiles[0], {0.0F, 0.0F, fw, fh});
  } else if (count == 2) {
    drawSlot(output, tiles[0], {0.0F, 0.0F, halfW, fh});
    drawSlot(output, tiles[1], {halfW + gap, 0.0F, fw - (halfW + gap), fh});
  } else {
    const std::array<SlotRect, 4> slots{{
        {0.0F, 0.0F, halfW, halfH},
        {halfW + gap, 0.0F, fw - (halfW + gap), halfH},
        {0.0F, halfH + gap, halfW, fh - (halfH + gap)},
        {halfW + gap, halfH + gap, fw - (halfW + gap), fh - (halfH + gap)},
    }};
    for (std::size_t i = 0; i < count; ++i) {
      drawSlot(output, tiles[i], slots[i]);
    }
  }
  return output;
}
