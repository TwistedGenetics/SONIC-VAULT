#pragma once
// A minimal ZIP container for portable collections (.svcollection, doc 10 §5). Written for this
// project from PKWARE's APPNOTE (no third-party code). It writes and reads *stored* entries only (no
// compression), so reading never expands data and every size is bounded by the file's own size.
// Archives are deterministic: entries in the order given, a fixed timestamp (1980-01-01), UTF-8 names.
//
// Reading is strict: the end record must close the file (no comment, no trailing data); every entry
// must be stored, unencrypted, without data descriptors or ZIP64; local and central headers must
// agree; data ranges may not overlap or reach into the directory; every CRC-32 must match; names must
// be valid UTF-8 relative paths without "..", backslashes, NULs or duplicates. Anything else is
// refused with a reason.
#include "sv/virtual/Result.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sv::virt::zip {

struct Entry
{
    std::string name;     // "collection.json", "icons/<sha256>.png"
    std::string data;
};

struct Limits
{
    std::size_t maxEntries = 4096;
    std::uint64_t maxArchiveBytes = 512ull * 1024 * 1024;
};

std::string write (const std::vector<Entry>& entries);
Result<std::vector<Entry>> read (std::string_view archive, const Limits& limits = {});

} // namespace sv::virt::zip
