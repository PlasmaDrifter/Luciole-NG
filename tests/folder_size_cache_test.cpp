#include "browser/browser_controller.h"
#include "browser/folder_size_cache.h"
#include "fs/folder_totals_walk.h"
#include "test_check.h"

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <glib.h>
#include <print>
#include <ranges>
#include <stdexcept>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {
  struct TempDir {
    fs::path path;
    TempDir() {
      static std::size_t counter = 0;
      path = fs::temp_directory_path() / ("luciole-folder-size-cache-" + std::to_string(::getpid()) + "-" +
                                          std::to_string(++counter));
      fs::remove_all(path);
      fs::create_directories(path);
    }
    ~TempDir() {
      std::error_code ec;
      fs::remove_all(path, ec);
    }
  };

  struct Pump {
    void until(const auto& predicate, std::chrono::milliseconds timeout = 5000ms) const {
      const auto deadline = std::chrono::steady_clock::now() + timeout;
      while (!predicate()) {
        if (std::chrono::steady_clock::now() > deadline) {
          throw std::runtime_error("timed out waiting for folder size condition");
        }
        (void)g_main_context_iteration(nullptr, false);
        g_usleep(1000);
      }
    }
    void drainFor(std::chrono::milliseconds duration) const {
      const auto deadline = std::chrono::steady_clock::now() + duration;
      while (std::chrono::steady_clock::now() < deadline) {
        (void)g_main_context_iteration(nullptr, false);
        g_usleep(1000);
      }
    }
  };

  luciole::EntryId entryId(const luciole::BrowserController& browser, std::string_view name) {
    for (const auto id : browser.model().rows()) {
      const auto* entry = browser.model().entry(id);
      if (entry && entry->name == name) {
        return id;
      }
    }
    throw std::runtime_error("entry not found: " + std::string(name));
  }

  void testPersistenceAndInvalidation() {
    TempDir dir;
    const auto cachePath = dir.path / "folder_sizes.cache";
    const std::string parentUri = luciole::Location::fromPath((dir.path / "media").native()).uri();
    const std::string childUri = luciole::Location::fromPath((dir.path / "media" / "shows").native()).uri();
    const std::string siblingUri = luciole::Location::fromPath((dir.path / "other").native()).uri();
    constexpr std::size_t kLimit = 1000;

    {
      luciole::FolderSizeCache cache(cachePath);
      TEST_CHECK(!cache.loadSync());
      luciole::FolderTotalsSnapshot parentTotals;
      parentTotals.phase = luciole::FolderTotalsPhase::Complete;
      parentTotals.bytes = 5000;
      parentTotals.files = 2;
      parentTotals.folders = 1;
      luciole::FolderTotalsSnapshot childTotals;
      childTotals.phase = luciole::FolderTotalsPhase::Complete;
      childTotals.bytes = 5000;
      childTotals.files = 2;
      childTotals.folders = 0;
      luciole::FolderTotalsSnapshot siblingTotals;
      siblingTotals.phase = luciole::FolderTotalsPhase::Complete;
      siblingTotals.bytes = 42;
      siblingTotals.files = 1;
      siblingTotals.folders = 0;
      siblingTotals.limited = true;
      cache.store(parentUri, kLimit, parentTotals, "10:0:0");
      cache.store(childUri, kLimit, childTotals, "11:0:0");
      cache.store(siblingUri, kLimit, siblingTotals, "12:0:0");
      cache.flush();
      TEST_CHECK(fs::exists(cachePath));
    }

    // Reload across "restart" and verify exact fields + limited flag + item-limit isolation.
    {
      luciole::FolderSizeCache reloaded(cachePath);
      TEST_CHECK(reloaded.loadSync());
      TEST_CHECK(reloaded.size() == 3);
      const auto* parent = reloaded.lookup(parentUri, kLimit);
      TEST_CHECK(parent != nullptr && parent->totals.bytes == 5000 && !parent->stale(std::string("10:0:0")));
      TEST_CHECK(parent->stale(std::string("99:0:0")));
      TEST_CHECK(reloaded.lookup(parentUri, kLimit + 1) == nullptr);
      const auto* sibling = reloaded.lookup(siblingUri, kLimit);
      TEST_CHECK(sibling != nullptr && sibling->totals.bytes == 42 && sibling->totals.limited);

      // Ancestor invalidation marks child and parent dirty while leaving sibling clean.
      const auto deepFile = luciole::Location::fromPath((dir.path / "media" / "shows" / "ep1.mkv").native());
      reloaded.invalidateAncestors(std::array{deepFile});
      TEST_CHECK(reloaded.lookup(childUri, kLimit)->dirty);
      TEST_CHECK(reloaded.lookup(parentUri, kLimit)->dirty);
      TEST_CHECK(!reloaded.lookup(siblingUri, kLimit)->dirty);
      reloaded.flush();
    }

    // Dirty entries are omitted on flush so next session re-walks only mutated folders.
    {
      luciole::FolderSizeCache afterDirtyFlush(cachePath);
      TEST_CHECK(afterDirtyFlush.loadSync());
      TEST_CHECK(afterDirtyFlush.lookup(childUri, kLimit) == nullptr);
      TEST_CHECK(afterDirtyFlush.lookup(parentUri, kLimit) == nullptr);
      TEST_CHECK(afterDirtyFlush.lookup(siblingUri, kLimit) != nullptr);
    }

    // Corrupt cache file loads safely as empty instead of crashing.
    {
      std::ofstream(cachePath) << "NOT_A_VALID_HEADER\ngarbage\n";
      luciole::FolderSizeCache corrupt(cachePath);
      TEST_CHECK(corrupt.loadSync());
      TEST_CHECK(corrupt.size() == 0);
    }
  }

  void testSharedCacheCrossTabRollupAndStaleWhileRevalidate() {
    TempDir dir;
    fs::create_directories(dir.path / "parent" / "subA");
    fs::create_directories(dir.path / "parent" / "subB");
    std::ofstream(dir.path / "parent" / "subA" / "a.bin") << "12345";
    std::ofstream(dir.path / "parent" / "subB" / "b.bin") << "1234567";
    Pump pump;

    luciole::FolderSizeCache shared(dir.path / "folder_sizes.cache");
    TEST_CHECK(!shared.loadSync());

    luciole::BrowserController first({}, false);
    first.setSharedFolderSizeCache(&shared);
    first.open(luciole::Location::fromPath(dir.path.native()));
    pump.until([&] { return first.model().snapshot().status == luciole::DirectoryStatus::Ready; });
    first.setFolderSizeEnabled(true);
    const auto parentId = entryId(first, "parent");
    first.requestFolderSize(parentId);
    pump.until([&] { return first.folderSize(parentId) != nullptr; });
    TEST_CHECK(first.folderSize(parentId)->bytes == 12);

    // Subfolder rollup: subA and subB should already be cached from walking parent.
    const auto subAUri = luciole::Location::fromPath((dir.path / "parent" / "subA").native()).uri();
    const auto subBUri = luciole::Location::fromPath((dir.path / "parent" / "subB").native()).uri();
    const auto* subA = shared.lookup(subAUri, first.folderSizeLimit());
    const auto* subB = shared.lookup(subBUri, first.folderSizeLimit());
    TEST_CHECK(subA != nullptr && subA->totals.bytes == 5);
    TEST_CHECK(subB != nullptr && subB->totals.bytes == 7);

    // Second controller gets an immediate hit with zero delay.
    luciole::BrowserController second({}, false);
    second.setSharedFolderSizeCache(&shared);
    second.setFolderSizeEnabled(true);
    second.open(luciole::Location::fromPath((dir.path / "parent").native()));
    pump.until([&] { return second.model().snapshot().status == luciole::DirectoryStatus::Ready; });
    const auto subAId = entryId(second, "subA");
    TEST_CHECK(second.folderSize(subAId) != nullptr && second.folderSize(subAId)->bytes == 5);
    TEST_CHECK(!subA->stale(second.model().entry(subAId)->etag()));

    // Stale-while-revalidate: mutate subA, mark dirty via refresh(), ensure old size stays visible while re-walking.
    std::ofstream(dir.path / "parent" / "subA" / "c.bin") << "abcd";
    second.refresh();
    pump.until([&] { return second.model().snapshot().status == luciole::DirectoryStatus::Ready; });
    TEST_CHECK(second.folderSize(subAId) != nullptr && second.folderSize(subAId)->bytes == 5);
    second.requestFolderSize(subAId);
    pump.until([&] { return second.folderSize(subAId) != nullptr && second.folderSize(subAId)->bytes == 9; });
    TEST_CHECK(shared.lookup(subAUri, second.folderSizeLimit())->totals.bytes == 9);
    TEST_CHECK(!shared.lookup(subAUri, second.folderSizeLimit())->dirty);
  }

  void testUnsupportedFolderIsNotRewalkedWithSharedCache() {
    TempDir dir;
    fs::create_directories(dir.path / "remote");
    Pump pump;
    std::atomic<int> checks = 0;

    luciole::FolderSizeCache shared(dir.path / "folder_sizes.cache");
    TEST_CHECK(!shared.loadSync());
    luciole::BrowserController browser({}, false, true, [&](const std::string&) {
      ++checks;
      return true;
    });
    browser.setSharedFolderSizeCache(&shared);
    browser.open(luciole::Location::fromPath(dir.path.native()));
    pump.until([&] { return browser.model().snapshot().status == luciole::DirectoryStatus::Ready; });
    browser.setFolderSizeEnabled(true);
    const auto remoteId = entryId(browser, "remote");
    browser.requestFolderSize(remoteId);
    pump.until([&] { return browser.folderSize(remoteId) != nullptr; });
    TEST_CHECK(browser.folderSize(remoteId)->phase == luciole::FolderTotalsPhase::Unsupported);
    const int afterFirst = checks.load();
    browser.requestFolderSize(remoteId);
    pump.drainFor(50ms);
    TEST_CHECK(checks.load() == afterFirst);
  }
} // namespace

int main() {
  try {
    testPersistenceAndInvalidation();
    testSharedCacheCrossTabRollupAndStaleWhileRevalidate();
    testUnsupportedFolderIsNotRewalkedWithSharedCache();
    std::println("folder size cache checks passed");
  } catch (const std::exception& error) {
    std::println(stderr, "folder size cache test: {}", error.what());
    return 1;
  }
}
