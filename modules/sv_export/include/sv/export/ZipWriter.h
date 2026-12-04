#pragma once
// Minimal ZIP writer, STORE only (architecture §7.4): local headers patched with CRC-32 and sizes after
// each entry (no data descriptors), central directory, end record. UTF-8 names flagged (bit 11); Unix
// "made by" with 0644 files and 0755 folders; one fixed DOS timestamp. No ZIP64: entries, offsets and the
// archive must stay below 4 GiB and 65,535 entries, otherwise errc::zipLimit.
#include "sv/export/ExportFs.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sv::exp {

/** CRC-32 (IEEE 802.3, reflected 0xEDB88320), updatable: crc32 (b, n, crc32 (a, m)). */
std::uint32_t crc32 (const void* data, std::size_t size, std::uint32_t crc = 0);

struct DosTimestamp { std::uint16_t date = (0 << 9) | (1 << 5) | 1; std::uint16_t time = 0; };   // 1980-01-01 00:00
/** From "YYYY-MM-DDTHH:MM:SS..." (the schema's ISO-8601 form); 1980-01-01 if it does not parse or is earlier. */
DosTimestamp dosTimestampFromIso (std::string_view);

class ZipWriter
{
public:
    static constexpr std::uint64_t limit32 = 0xFFFFFFFFull;
    static constexpr std::size_t maxEntries = 0xFFFF;

    ZipWriter (OutputFile& out, DosTimestamp ts) : out_ (out), ts_ (ts) {}

    Result<void> addDirectory (std::string_view name);   // name ends with '/'
    Result<void> beginFile (std::string_view name);
    Result<void> write (const void* data, std::size_t size);
    Result<void> endFile();
    /** Rolls back the open entry: later entries overwrite it; finish() reports the true end. */
    Result<void> abandonFile();
    /** Writes the central directory and the end record; returns the archive's length. */
    Result<std::uint64_t> finish();
    std::size_t entryCount() const { return entries_.size(); }

private:
    struct Entry
    {
        std::string name;
        bool directory = false;
        std::uint64_t offset = 0;
        std::uint32_t crc = 0;
        std::uint64_t size = 0;
    };
    Result<void> writeLocalHeader (const Entry&);
    OutputFile& out_;
    DosTimestamp ts_;
    std::vector<Entry> entries_;
    bool open_ = false;
    Entry current_;
    std::uint64_t end_ = 0;   // where the next entry starts
};

} // namespace sv::exp
