#pragma once

#include "operations/archive_support.h"

#include <span>

namespace luciole::archive_work {
  // One seekable compressed input, optionally assembled from numbered ZIP parts.
  // Descriptors and all discovery/validation stay on the archive worker.
  class Input {
  public:
    Input(const Location& source, Work& work);
    std::size_t read(std::span<char> buffer);
    std::int64_t seek(std::int64_t offset, int whence);
    std::size_t readPart(std::size_t index, std::span<char> buffer);
    std::int64_t seekPart(std::size_t index, std::int64_t offset, int whence);
    void unchanged() const;
    Fd duplicateSingle() const;
    const std::string& fingerprint() const { return m_fingerprint; }
    // All captured input paths, including every numbered ZIP/RAR part; no further I/O.
    std::vector<std::filesystem::path> sourcePaths() const;
    std::size_t partCount() const { return m_parts.size(); }
    bool split() const { return !m_prefix.empty(); }
    bool splitRar() const { return m_splitRar; }

  private:
    struct Part {
      std::string name, original;
      Fd fd;
      std::uint64_t start, size, position = 0;
    };
    std::vector<std::string> discover() const;
    std::vector<std::string> discoverRar() const;
    Work& m_work;
    std::string m_parentPath, m_prefix, m_rarPrefix, m_fingerprint;
    Fd m_parent;
    struct stat m_parentIdentity;
    std::vector<Part> m_parts;
    std::uint64_t m_size = 0, m_position = 0, m_readBytes = 0;
    std::size_t m_rarWidth = 1;
    bool m_splitRar = false;
  };
} // namespace luciole::archive_work
