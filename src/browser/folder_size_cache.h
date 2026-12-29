#pragma once

#include "fs/folder_totals.h"
#include "fs/location.h"
#include "fs/storage_kind.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace luciole {
  // Process-wide URI-keyed cache of folder size totals with LRU eviction, ancestor dirty tracking,
  // per-device StorageKind memoization, and bounded atomic disk persistence.
  // Single owning UI thread; disk load and debounced saves run on background workers.
  class FolderSizeCache {
  public:
    static constexpr std::size_t entryLimit = 8192;
    static constexpr std::size_t maxBytes = 2 * 1024 * 1024;

    struct Entry {
      FolderTotalsSnapshot totals;
      std::optional<std::string> etag;
      std::size_t itemLimit = 0;
      std::int64_t updatedAt = 0;
      bool dirty = false;
      bool stale(const std::optional<std::string>& currentEtag) const {
        if (dirty) {
          return true;
        }
        if (etag && (!currentEtag || *etag != *currentEtag)) {
          return true;
        }
        return false;
      }
    };

    struct Update {
      std::string uri;
      FolderTotalsSnapshot totals;
      std::optional<std::string> etag;
    };

    explicit FolderSizeCache(std::filesystem::path path);
    ~FolderSizeCache();
    FolderSizeCache(const FolderSizeCache&) = delete;
    FolderSizeCache& operator=(const FolderSizeCache&) = delete;

    static std::filesystem::path pathFromEnvironment();

    // Starts the asynchronous initial load from disk. Safe to call once on startup.
    void loadAsync();
    // Loads synchronously (intended for tests or tools).
    bool loadSync();

    // Returns nullptr on cache miss or when cached under a different item limit.
    const Entry* lookup(std::string_view uri, std::size_t itemLimit) const;
    // Records one or more completed totals, updates LRU order, schedules a debounced save, and notifies observers once.
    void storeMany(std::span<const Update> updates, std::size_t itemLimit);
    void store(std::string uri, std::size_t itemLimit, FolderTotalsSnapshot totals, std::optional<std::string> etag);

    // Marks each location and its cached ancestor directories dirty without erasing the last known size.
    void invalidateAncestors(std::span<const Location> locations);
    // Marks one cached URI dirty (for example on explicit Refresh / F5).
    void markDirty(std::string_view uri);
    void clear();

    // Synchronously writes pending changes to disk when dirty (called on clean shutdown).
    void flush();

    // Remembers StorageKind discovered on a worker thread for a block device number.
    void setDeviceKind(std::uint64_t device, StorageKind kind);
    StorageKind deviceKind(std::uint64_t device) const;

    std::size_t size() const;
    bool loaded() const;
    void setChangedCallback(std::function<void()> callback);

  private:
    struct State;
    std::shared_ptr<State> m_state;
  };
} // namespace luciole
