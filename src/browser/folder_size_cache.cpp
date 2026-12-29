#include "browser/folder_size_cache.h"

#include "fs/atomic_file.h"
#include "fs/background_job.h"
#include "fs/xdg_dirs.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <glib.h>
#include <limits>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace {
  constexpr std::string_view kHeader = "LUCIOLE_FOLDER_SIZES 1";
  constexpr guint kSaveDebounceMs = 5000;
  constexpr std::uint32_t kFlagLimited = 1U << 0;
  constexpr std::uint32_t kFlagOverflow = 1U << 1;

  bool safeField(std::string_view text) {
    return !text.contains('\t') && !text.contains('\n') && !text.contains('\r') && !text.contains('\0');
  }

  std::int64_t nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
  }

  template <class Int> bool parseInt(std::string_view field, Int& out) {
    if (field.empty()) {
      return false;
    }
    const auto [end, ec] = std::from_chars(field.data(), field.data() + field.size(), out);
    return ec == std::errc{} && end == field.data() + field.size();
  }

  bool splitTab(std::string_view& rest, std::string_view& field) {
    const auto pos = rest.find('\t');
    if (pos == std::string_view::npos) {
      return false;
    }
    field = rest.substr(0, pos);
    rest.remove_prefix(pos + 1);
    return true;
  }

  struct StoredRecord {
    std::string uri;
    luciole::FolderSizeCache::Entry entry;
    std::uint64_t tick = 0;
  };

  std::vector<StoredRecord> parseRecords(const std::string& text) {
    std::vector<StoredRecord> records;
    std::string_view remaining(text);
    const auto firstEnd = remaining.find('\n');
    const auto header = remaining.substr(0, firstEnd);
    if (header != kHeader) {
      return records;
    }
    if (firstEnd == std::string_view::npos) {
      return records;
    }
    remaining.remove_prefix(firstEnd + 1);
    std::uint64_t nextTick = 1;
    while (!remaining.empty() && records.size() < luciole::FolderSizeCache::entryLimit) {
      const auto end = remaining.find('\n');
      auto line = remaining.substr(0, end);
      remaining.remove_prefix(end == std::string_view::npos ? remaining.size() : end + 1);
      if (line.empty()) {
        continue;
      }
      std::string_view fLimit, fBytes, fFiles, fFolders, fLinks, fOther, fUnavail, fUnsupp, fChanged, fFlags, fUpdated,
          fEtag;
      if (!splitTab(line, fLimit)
          || !splitTab(line, fBytes)
          || !splitTab(line, fFiles)
          || !splitTab(line, fFolders)
          || !splitTab(line, fLinks)
          || !splitTab(line, fOther)
          || !splitTab(line, fUnavail)
          || !splitTab(line, fUnsupp)
          || !splitTab(line, fChanged)
          || !splitTab(line, fFlags)
          || !splitTab(line, fUpdated)
          || !splitTab(line, fEtag)) {
        continue;
      }
      const std::string_view uri = line;
      if (uri.empty() || uri.size() > 64 * 1024 || !safeField(uri) || !safeField(fEtag)) {
        continue;
      }
      StoredRecord record;
      std::uint32_t flags = 0;
      if (!parseInt(fLimit, record.entry.itemLimit)
          || !parseInt(fBytes, record.entry.totals.bytes)
          || !parseInt(fFiles, record.entry.totals.files)
          || !parseInt(fFolders, record.entry.totals.folders)
          || !parseInt(fLinks, record.entry.totals.links)
          || !parseInt(fOther, record.entry.totals.other)
          || !parseInt(fUnavail, record.entry.totals.unavailable)
          || !parseInt(fUnsupp, record.entry.totals.unsupported)
          || !parseInt(fChanged, record.entry.totals.changed)
          || !parseInt(fFlags, flags)
          || !parseInt(fUpdated, record.entry.updatedAt)) {
        continue;
      }
      record.entry.totals.phase = luciole::FolderTotalsPhase::Complete;
      record.entry.totals.limited = (flags & kFlagLimited) != 0;
      record.entry.totals.overflow = (flags & kFlagOverflow) != 0;
      if (!fEtag.empty()) {
        record.entry.etag = std::string(fEtag);
      }
      record.uri = std::string(uri);
      record.tick = nextTick++;
      records.push_back(std::move(record));
    }
    return records;
  }

  std::string formatRecords(std::vector<StoredRecord> records) {
    // Oldest first on disk; newest entries stay when truncated by byte cap.
    std::ranges::sort(records, {}, &StoredRecord::tick);
    std::vector<std::string> lines;
    lines.reserve(records.size());
    std::size_t totalBytes = kHeader.size() + 1;
    for (auto it = records.rbegin(); it != records.rend(); ++it) {
      const auto& r = *it;
      if (r.entry.dirty || r.entry.totals.phase != luciole::FolderTotalsPhase::Complete || r.uri.empty()
          || !safeField(r.uri)) {
        continue;
      }
      const std::string_view etag = r.entry.etag && safeField(*r.entry.etag) ? std::string_view(*r.entry.etag) : "";
      const std::uint32_t flags =
          (r.entry.totals.limited ? kFlagLimited : 0U) | (r.entry.totals.overflow ? kFlagOverflow : 0U);
      std::string line = std::format(
          "{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\n", r.entry.itemLimit, r.entry.totals.bytes,
          r.entry.totals.files, r.entry.totals.folders, r.entry.totals.links, r.entry.totals.other,
          r.entry.totals.unavailable, r.entry.totals.unsupported, r.entry.totals.changed, flags, r.entry.updatedAt,
          etag, r.uri
      );
      if (totalBytes + line.size() > luciole::FolderSizeCache::maxBytes) {
        break;
      }
      totalBytes += line.size();
      lines.push_back(std::move(line));
    }
    std::string out;
    out.reserve(totalBytes);
    out.append(kHeader);
    out.push_back('\n');
    for (auto it = lines.rbegin(); it != lines.rend(); ++it) {
      out.append(*it);
    }
    return out;
  }

  std::optional<std::string> parentUri(std::string_view uri) {
    const auto schemeEnd = uri.find("://");
    if (schemeEnd == std::string_view::npos) {
      return std::nullopt;
    }
    const auto pathStart = uri.find('/', schemeEnd + 3);
    if (pathStart == std::string_view::npos) {
      return std::nullopt;
    }
    auto trimmed = uri;
    while (trimmed.size() > pathStart + 1 && trimmed.ends_with('/')) {
      trimmed.remove_suffix(1);
    }
    if (trimmed.size() <= pathStart + 1) {
      return std::nullopt;
    }
    const auto slash = trimmed.rfind('/');
    if (slash == std::string_view::npos || slash < pathStart) {
      return std::nullopt;
    }
    return std::string(trimmed.substr(0, slash == pathStart ? pathStart + 1 : slash));
  }
} // namespace

struct luciole::FolderSizeCache::State : std::enable_shared_from_this<State> {
  struct Slot {
    Entry entry;
    mutable std::uint64_t tick = 0;
  };
  std::filesystem::path path;
  std::unordered_map<std::string, Slot> entries;
  std::unordered_map<std::uint64_t, StorageKind> deviceKinds;
  mutable std::uint64_t nextTick = 1;
  std::uint64_t nextGeneration = 1;
  mutable std::mutex writeMutex;
  mutable std::uint64_t lastWrittenGeneration = 0;
  std::function<void()> changed;
  GSource* saveTimer = nullptr;
  bool loaded = false;
  bool loading = false;
  bool saving = false;
  bool dirtyDisk = false;

  explicit State(std::filesystem::path cachePath) : path(std::move(cachePath)) {}

  void stopTimer() {
    if (auto* source = std::exchange(saveTimer, nullptr)) {
      g_source_destroy(source);
      g_source_unref(source);
    }
  }

  void notify() const {
    const auto callback = changed;
    if (callback) {
      callback();
    }
  }

  void evictIfNeeded() {
    if (entries.size() <= entryLimit) {
      return;
    }
    std::vector<std::pair<std::uint64_t, std::unordered_map<std::string, Slot>::iterator>> ordered;
    ordered.reserve(entries.size());
    for (auto it = entries.begin(); it != entries.end(); ++it) {
      ordered.emplace_back(it->second.tick, it);
    }
    const std::size_t removeCount = entries.size() - entryLimit;
    std::ranges::nth_element(ordered, ordered.begin() + static_cast<std::ptrdiff_t>(removeCount), {},
                             [](const auto& pair) { return pair.first; });
    for (std::size_t i = 0; i < removeCount; ++i) {
      entries.erase(ordered[i].second);
    }
  }

  std::vector<StoredRecord> snapshotRecords() const {
    std::vector<StoredRecord> out;
    out.reserve(entries.size());
    for (const auto& [uri, slot] : entries) {
      if (!slot.entry.dirty && slot.entry.totals.phase == FolderTotalsPhase::Complete) {
        out.push_back({.uri = uri, .entry = slot.entry, .tick = slot.tick});
      }
    }
    return out;
  }

  void writeSnapshotSync(const std::vector<StoredRecord>& records, std::uint64_t generation) const {
    if (!path.is_absolute() || path.native().contains('\0')) {
      return;
    }
    const auto payload = formatRecords(records);
    const std::scoped_lock lock(writeMutex);
    if (generation < lastWrittenGeneration) {
      return;
    }
    lastWrittenGeneration = generation;
    (void)updateTextFileAtomic(path, [&](const std::optional<std::string>&) {
      return std::expected<std::optional<std::string>, std::string>(payload);
    });
  }

  void scheduleSave() {
    dirtyDisk = true;
    if (saveTimer != nullptr || !loaded) {
      return;
    }
    saveTimer = g_timeout_source_new(kSaveDebounceMs);
    g_source_set_callback(
        saveTimer,
        [](gpointer data) -> gboolean {
          const auto owner = static_cast<std::weak_ptr<State>*>(data)->lock();
          if (!owner) {
            return G_SOURCE_REMOVE;
          }
          if (auto* source = std::exchange(owner->saveTimer, nullptr)) {
            g_source_unref(source);
          }
          owner->pumpSave();
          return G_SOURCE_REMOVE;
        },
        new std::weak_ptr<State>(weak_from_this()),
        [](gpointer data) { delete static_cast<std::weak_ptr<State>*>(data); }
    );
    g_source_attach(saveTimer, g_main_context_default());
  }

  void pumpSave() {
    if (saving || !loaded || !dirtyDisk) {
      return;
    }
    dirtyDisk = false;
    saving = true;
    const auto generation = nextGeneration++;
    runJob<int>(
        [owner = shared_from_this(), records = snapshotRecords(), generation] {
          owner->writeSnapshotSync(records, generation);
          return 0;
        },
        [owner = shared_from_this()](JobResult<int>) {
          owner->saving = false;
          if (owner->dirtyDisk) {
            owner->pumpSave();
          }
        }
    );
  }

  void mergeLoaded(std::vector<StoredRecord> loadedRecords) {
    for (auto& record : loadedRecords) {
      if (entries.contains(record.uri)) {
        continue; // Live entries computed before disk load finished always win.
      }
      const auto tick = nextTick++;
      entries.emplace(std::move(record.uri), Slot{.entry = std::move(record.entry), .tick = tick});
    }
    evictIfNeeded();
  }
};

luciole::FolderSizeCache::FolderSizeCache(std::filesystem::path path)
    : m_state(std::make_shared<State>(std::move(path))) {}

luciole::FolderSizeCache::~FolderSizeCache() {
  m_state->changed = {};
  m_state->stopTimer();
}

std::filesystem::path luciole::FolderSizeCache::pathFromEnvironment() {
  return cacheHome() / "luciole/folder_sizes.cache";
}

void luciole::FolderSizeCache::loadAsync() {
  if (m_state->loaded || m_state->loading) {
    return;
  }
  m_state->loading = true;
  runJob<std::vector<StoredRecord>>(
      [path = m_state->path] {
        if (!path.is_absolute() || path.native().contains('\0')) {
          return std::vector<StoredRecord>{};
        }
        const auto text = readPrivateTextFile(path);
        if (!text || !*text) {
          return std::vector<StoredRecord>{};
        }
        return parseRecords(**text);
      },
      [weak = std::weak_ptr(m_state)](JobResult<std::vector<StoredRecord>> result) {
        const auto owner = weak.lock();
        if (!owner) {
          return;
        }
        owner->loading = false;
        owner->loaded = true;
        if (result && !result->empty()) {
          owner->mergeLoaded(std::move(*result));
          owner->notify();
        }
        if (owner->dirtyDisk) {
          owner->pumpSave();
        }
      }
  );
}

bool luciole::FolderSizeCache::loadSync() {
  if (!m_state->path.is_absolute() || m_state->path.native().contains('\0')) {
    m_state->loaded = true;
    return false;
  }
  const auto text = readPrivateTextFile(m_state->path);
  m_state->loaded = true;
  if (!text || !*text) {
    return false;
  }
  m_state->mergeLoaded(parseRecords(**text));
  return true;
}

const luciole::FolderSizeCache::Entry* luciole::FolderSizeCache::lookup(
    std::string_view uri, std::size_t itemLimit
) const {
  const auto found = m_state->entries.find(std::string(uri));
  if (found == m_state->entries.end() || found->second.entry.itemLimit != itemLimit) {
    return nullptr;
  }
  found->second.tick = m_state->nextTick++;
  return &found->second.entry;
}

void luciole::FolderSizeCache::storeMany(std::span<const Update> updates, std::size_t itemLimit) {
  if (updates.empty()) {
    return;
  }
  const auto timestamp = nowSeconds();
  bool changed = false;
  for (const auto& update : updates) {
    if (update.uri.empty() || update.totals.phase != FolderTotalsPhase::Complete || !safeField(update.uri)) {
      continue;
    }
    const auto it = m_state->entries.find(update.uri);
    const bool same = it != m_state->entries.end()
        && it->second.entry.itemLimit == itemLimit
        && it->second.entry.totals == update.totals
        && it->second.entry.etag == update.etag
        && !it->second.entry.dirty;
    if (same) {
      it->second.tick = m_state->nextTick++;
      continue;
    }
    m_state->entries.insert_or_assign(
        update.uri,
        State::Slot{
            .entry =
                {.totals = update.totals,
                 .etag = update.etag,
                 .itemLimit = itemLimit,
                 .updatedAt = timestamp,
                 .dirty = false},
            .tick = m_state->nextTick++
        }
    );
    changed = true;
  }
  if (!changed) {
    return;
  }
  m_state->evictIfNeeded();
  m_state->scheduleSave();
  m_state->notify();
}

void luciole::FolderSizeCache::store(
    std::string uri, std::size_t itemLimit, FolderTotalsSnapshot totals, std::optional<std::string> etag
) {
  const Update single{.uri = std::move(uri), .totals = std::move(totals), .etag = std::move(etag)};
  storeMany(std::span{&single, 1}, itemLimit);
}

void luciole::FolderSizeCache::invalidateAncestors(std::span<const Location> locations) {
  if (m_state->entries.empty() || locations.empty()) {
    return;
  }
  bool changed = false;
  for (const auto& location : locations) {
    std::optional<std::string> current = location.uri();
    while (current) {
      if (const auto found = m_state->entries.find(*current); found != m_state->entries.end()) {
        if (!found->second.entry.dirty) {
          found->second.entry.dirty = true;
          changed = true;
        }
      }
      current = parentUri(*current);
    }
  }
  if (changed) {
    m_state->scheduleSave();
  }
}

void luciole::FolderSizeCache::markDirty(std::string_view uri) {
  if (const auto found = m_state->entries.find(std::string(uri)); found != m_state->entries.end()) {
    if (!found->second.entry.dirty) {
      found->second.entry.dirty = true;
      m_state->scheduleSave();
    }
  }
}

void luciole::FolderSizeCache::clear() {
  if (m_state->entries.empty()) {
    return;
  }
  m_state->entries.clear();
  m_state->scheduleSave();
  m_state->notify();
}

void luciole::FolderSizeCache::flush() {
  m_state->stopTimer();
  if (m_state->loaded && m_state->dirtyDisk) {
    m_state->dirtyDisk = false;
    m_state->writeSnapshotSync(m_state->snapshotRecords(), m_state->nextGeneration++);
  }
}

void luciole::FolderSizeCache::setDeviceKind(std::uint64_t device, StorageKind kind) {
  if (device != 0 && kind != StorageKind::Unknown) {
    m_state->deviceKinds.insert_or_assign(device, kind);
  }
}

luciole::StorageKind luciole::FolderSizeCache::deviceKind(std::uint64_t device) const {
  const auto found = m_state->deviceKinds.find(device);
  return found == m_state->deviceKinds.end() ? StorageKind::Unknown : found->second;
}

std::size_t luciole::FolderSizeCache::size() const { return m_state->entries.size(); }
bool luciole::FolderSizeCache::loaded() const { return m_state->loaded; }
void luciole::FolderSizeCache::setChangedCallback(std::function<void()> callback) {
  m_state->changed = std::move(callback);
}
