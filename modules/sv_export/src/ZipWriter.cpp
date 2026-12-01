#include "sv/export/ZipWriter.h"

#include <array>
#include <cstdlib>

namespace sv::exp {

namespace {
std::array<std::uint32_t, 256> makeCrcTable()
{
    std::array<std::uint32_t, 256> t {};
    for (std::uint32_t i = 0; i < 256; ++i)
    {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        t[i] = c;
    }
    return t;
}

void put16 (std::string& s, std::uint32_t v) { s += (char) (v & 0xFF); s += (char) ((v >> 8) & 0xFF); }
void put32 (std::string& s, std::uint32_t v) { for (int i = 0; i < 4; ++i) s += (char) ((v >> (8 * i)) & 0xFF); }

bool needsUtf8Flag (std::string_view name)
{
    for (unsigned char c : name) if (c >= 0x80) return true;
    return false;
}

constexpr std::uint16_t versionNeeded = 20;               // 2.0
constexpr std::uint16_t versionMadeBy = (3 << 8) | 20;    // Unix, 2.0
} // namespace

std::uint32_t crc32 (const void* data, std::size_t size, std::uint32_t crc)
{
    static const auto table = makeCrcTable();
    const auto* p = static_cast<const unsigned char*> (data);
    std::uint32_t c = crc ^ 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

DosTimestamp dosTimestampFromIso (std::string_view s)
{
    DosTimestamp ts;
    if (s.size() < 19 || s[4] != '-' || s[7] != '-' || (s[10] != 'T' && s[10] != ' ') || s[13] != ':' || s[16] != ':') return ts;
    auto num = [&] (std::size_t pos, std::size_t len)
    {
        int v = 0;
        for (std::size_t i = pos; i < pos + len; ++i) { if (s[i] < '0' || s[i] > '9') return -1; v = v * 10 + (s[i] - '0'); }
        return v;
    };
    const int y = num (0, 4), mo = num (5, 2), d = num (8, 2), h = num (11, 2), mi = num (14, 2), se = num (17, 2);
    if (y < 1980 || y > 2107 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || se < 0 || se > 59) return ts;
    ts.date = (std::uint16_t) (((y - 1980) << 9) | (mo << 5) | d);
    ts.time = (std::uint16_t) ((h << 11) | (mi << 5) | (se / 2));
    return ts;
}

Status ZipWriter::writeLocalHeader (const Entry& e)
{
    std::string h;
    put32 (h, 0x04034b50);
    put16 (h, versionNeeded);
    put16 (h, needsUtf8Flag (e.name) ? (1u << 11) : 0);
    put16 (h, 0);                     // STORE
    put16 (h, ts_.time);
    put16 (h, ts_.date);
    put32 (h, e.crc);
    put32 (h, (std::uint32_t) e.size);
    put32 (h, (std::uint32_t) e.size);
    put16 (h, (std::uint32_t) e.name.size());
    put16 (h, 0);                     // no extra field
    h += e.name;
    return out_.write (h.data(), h.size());
}

Status ZipWriter::addDirectory (std::string_view name)
{
    if (open_) return Status::failure (Errc::ioError, "zip: an entry is open");
    if (name.empty() || name.back() != '/') return Status::failure (Errc::ioError, "zip: folder names end with '/'");
    if (entries_.size() + 1 > maxEntries) return Status::failure (Errc::zipLimit, "more than 65,535 entries (ZIP64 not implemented)");
    if (name.size() > 0xFFFF) return Status::failure (Errc::zipLimit, "entry name too long");
    Entry e;
    e.name = std::string (name);
    e.directory = true;
    e.offset = end_;
    if (auto s = out_.seek (end_); ! s.ok()) return s;
    if (auto s = writeLocalHeader (e); ! s.ok()) return s;
    end_ += 30 + e.name.size();
    entries_.push_back (std::move (e));
    return {};
}

Status ZipWriter::beginFile (std::string_view name)
{
    if (open_) return Status::failure (Errc::ioError, "zip: an entry is open");
    if (entries_.size() + 1 > maxEntries) return Status::failure (Errc::zipLimit, "more than 65,535 entries (ZIP64 not implemented)");
    if (name.empty() || name.size() > 0xFFFF) return Status::failure (Errc::zipLimit, "entry name empty or too long");
    if (end_ > limit32) return Status::failure (Errc::zipLimit, "archive over 4 GiB (ZIP64 not implemented)");
    current_ = {};
    current_.name = std::string (name);
    current_.offset = end_;
    if (auto s = out_.seek (end_); ! s.ok()) return s;
    if (auto s = writeLocalHeader (current_); ! s.ok()) return s;
    open_ = true;
    return {};
}

Status ZipWriter::write (const void* data, std::size_t size)
{
    if (! open_) return Status::failure (Errc::ioError, "zip: no open entry");
    if (current_.size + size > limit32) return Status::failure (Errc::zipLimit, "entry over 4 GiB (ZIP64 not implemented)");
    if (auto s = out_.write (data, size); ! s.ok()) return s;
    current_.crc = crc32 (data, size, current_.crc);
    current_.size += size;
    return {};
}

Status ZipWriter::endFile()
{
    if (! open_) return Status::failure (Errc::ioError, "zip: no open entry");
    const std::uint64_t next = current_.offset + 30 + current_.name.size() + current_.size;
    if (next > limit32) return Status::failure (Errc::zipLimit, "archive over 4 GiB (ZIP64 not implemented)");
    // Patch CRC and sizes in the local header (offset 14: crc, 18: compressed, 22: uncompressed).
    std::string patch;
    put32 (patch, current_.crc);
    put32 (patch, (std::uint32_t) current_.size);
    put32 (patch, (std::uint32_t) current_.size);
    if (auto s = out_.seek (current_.offset + 14); ! s.ok()) return s;
    if (auto s = out_.write (patch.data(), patch.size()); ! s.ok()) return s;
    if (auto s = out_.seek (next); ! s.ok()) return s;
    end_ = next;
    entries_.push_back (current_);
    open_ = false;
    return {};
}

Status ZipWriter::abandonFile()
{
    if (! open_) return {};
    open_ = false;
    return out_.seek (end_);
}

Result<std::uint64_t> ZipWriter::finish()
{
    if (open_) return Error { Errc::ioError, "zip: an entry is open" };
    if (auto s = out_.seek (end_); ! s.ok()) return s;
    std::string cd;
    for (const auto& e : entries_)
    {
        put32 (cd, 0x02014b50);
        put16 (cd, versionMadeBy);
        put16 (cd, versionNeeded);
        put16 (cd, needsUtf8Flag (e.name) ? (1u << 11) : 0);
        put16 (cd, 0);
        put16 (cd, ts_.time);
        put16 (cd, ts_.date);
        put32 (cd, e.crc);
        put32 (cd, (std::uint32_t) e.size);
        put32 (cd, (std::uint32_t) e.size);
        put16 (cd, (std::uint32_t) e.name.size());
        put16 (cd, 0);   // extra
        put16 (cd, 0);   // comment
        put16 (cd, 0);   // disk
        put16 (cd, 0);   // internal attributes
        const std::uint32_t mode = e.directory ? 040755u : 0100644u;
        put32 (cd, (mode << 16) | (e.directory ? 0x10u : 0u));
        put32 (cd, (std::uint32_t) e.offset);
        cd += e.name;
    }
    const std::uint64_t cdOffset = end_;
    if (cdOffset + cd.size() + 22 > limit32) return Error { Errc::zipLimit, "archive over 4 GiB (ZIP64 not implemented)" };
    std::string eocd;
    put32 (eocd, 0x06054b50);
    put16 (eocd, 0);
    put16 (eocd, 0);
    put16 (eocd, (std::uint32_t) entries_.size());
    put16 (eocd, (std::uint32_t) entries_.size());
    put32 (eocd, (std::uint32_t) cd.size());
    put32 (eocd, (std::uint32_t) cdOffset);
    put16 (eocd, 0);
    if (auto s = out_.write (cd.data(), cd.size()); ! s.ok()) return s;
    if (auto s = out_.write (eocd.data(), eocd.size()); ! s.ok()) return s;
    return cdOffset + cd.size() + eocd.size();
}

} // namespace sv::exp
