// Stored-only ZIP writer and strict reader, written for Sonic Vault from PKWARE's APPNOTE.TXT.
#include "sv/virtual/Zip.h"
#include "sv/virtual/Png.h"
#include <algorithm>
#include <set>

namespace sv::virt::zip {

namespace {
constexpr std::uint32_t localSig = 0x04034b50, centralSig = 0x02014b50, endSig = 0x06054b50;
constexpr std::uint16_t utf8Flag = 0x0800;
constexpr std::uint16_t dosDate = (0 << 9) | (1 << 5) | 1;   // 1980-01-01
constexpr std::uint16_t dosTime = 0;

void put16 (std::string& s, std::uint16_t v) { s += (char) (v & 0xFF); s += (char) (v >> 8); }
void put32 (std::string& s, std::uint32_t v) { for (int i = 0; i < 4; ++i) s += (char) ((v >> (8 * i)) & 0xFF); }
std::uint16_t get16 (std::string_view s, std::size_t at) { return (std::uint16_t) ((unsigned char) s[at] | ((unsigned char) s[at + 1] << 8)); }
std::uint32_t get32 (std::string_view s, std::size_t at)
{
    return (std::uint32_t) (unsigned char) s[at] | ((std::uint32_t) (unsigned char) s[at + 1] << 8)
         | ((std::uint32_t) (unsigned char) s[at + 2] << 16) | ((std::uint32_t) (unsigned char) s[at + 3] << 24);
}
std::uint32_t crc (std::string_view d) { return png::crc32 (reinterpret_cast<const std::uint8_t*> (d.data()), d.size()); }

Error damaged (std::string why) { return fail (ErrorCode::damaged, "The archive is damaged: " + why + "."); }

bool safeName (std::string_view n)
{
    if (n.empty() || n.size() > 512 || n.front() == '/' || n.back() == '/') return false;
    for (char c : n) if (c == '\\' || c == '\0' || (unsigned char) c < 0x20) return false;
    std::size_t start = 0;
    while (start <= n.size())
    {
        const auto end = n.find ('/', start);
        const auto part = n.substr (start, end == std::string_view::npos ? std::string_view::npos : end - start);
        if (part.empty() || part == "." || part == "..") return false;
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    // valid UTF-8
    for (std::size_t i = 0; i < n.size();)
    {
        const auto c = (unsigned char) n[i];
        const std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (len == 0 || i + len > n.size()) return false;
        for (std::size_t k = 1; k < len; ++k) if (((unsigned char) n[i + k] >> 6) != 0x2) return false;
        i += len;
    }
    return true;
}
} // namespace

std::string write (const std::vector<Entry>& entries)
{
    std::string out, central;
    for (auto& e : entries)
    {
        const auto offset = (std::uint32_t) out.size();
        const auto c = crc (e.data);
        const auto size = (std::uint32_t) e.data.size();
        put32 (out, localSig); put16 (out, 20); put16 (out, utf8Flag); put16 (out, 0); put16 (out, dosTime); put16 (out, dosDate);
        put32 (out, c); put32 (out, size); put32 (out, size); put16 (out, (std::uint16_t) e.name.size()); put16 (out, 0);
        out += e.name;
        out += e.data;
        put32 (central, centralSig); put16 (central, (3 << 8) | 20); put16 (central, 20); put16 (central, utf8Flag); put16 (central, 0);
        put16 (central, dosTime); put16 (central, dosDate); put32 (central, c); put32 (central, size); put32 (central, size);
        put16 (central, (std::uint16_t) e.name.size()); put16 (central, 0); put16 (central, 0); put16 (central, 0); put16 (central, 0);
        put32 (central, 0100644u << 16); put32 (central, offset);
        central += e.name;
    }
    const auto cdOffset = (std::uint32_t) out.size();
    out += central;
    put32 (out, endSig); put16 (out, 0); put16 (out, 0); put16 (out, (std::uint16_t) entries.size()); put16 (out, (std::uint16_t) entries.size());
    put32 (out, (std::uint32_t) central.size()); put32 (out, cdOffset); put16 (out, 0);
    return out;
}

Result<std::vector<Entry>> read (std::string_view a, const Limits& limits)
{
    if (a.size() > limits.maxArchiveBytes) return fail (ErrorCode::tooLarge, "The archive is larger than any collection Sonic Vault writes; it was not read.");
    if (a.size() < 22 || get32 (a, a.size() - 22) != endSig)
        return fail (ErrorCode::damaged, "This is not a Sonic Vault collection archive (no ZIP end record at the end of the file).");
    const std::size_t end = a.size() - 22;
    if (get16 (a, end + 4) != 0 || get16 (a, end + 6) != 0) return fail (ErrorCode::unsupported, "Archives split over several files are not supported.");
    const std::size_t count = get16 (a, end + 10);
    if (get16 (a, end + 8) != count) return damaged ("its entry counts disagree");
    if (count > limits.maxEntries) return damaged ("it has too many entries");
    const std::uint32_t cdSize = get32 (a, end + 12), cdOffset = get32 (a, end + 16);
    if (cdOffset == 0xFFFFFFFFu || count == 0xFFFF) return fail (ErrorCode::unsupported, "ZIP64 archives are not supported.");
    if ((std::uint64_t) cdOffset + cdSize != end) return damaged ("its directory is not where its end record says");
    std::vector<Entry> out;
    struct Range { std::size_t from, to; };
    std::vector<Range> ranges;
    std::set<std::string> names;
    std::size_t pos = cdOffset;
    for (std::size_t i = 0; i < count; ++i)
    {
        if (pos + 46 > end || get32 (a, pos) != centralSig) return damaged ("a directory entry is broken");
        const std::uint16_t flags = get16 (a, pos + 8), method = get16 (a, pos + 10);
        const std::uint32_t c = get32 (a, pos + 16), csize = get32 (a, pos + 20), usize = get32 (a, pos + 24);
        const std::size_t nameLen = get16 (a, pos + 28), extraLen = get16 (a, pos + 30), commentLen = get16 (a, pos + 32);
        const std::uint32_t local = get32 (a, pos + 42);
        if (pos + 46 + nameLen + extraLen + commentLen > end) return damaged ("a directory entry runs past the directory");
        const std::string name (a.substr (pos + 46, nameLen));
        pos += 46 + nameLen + extraLen + commentLen;
        if (flags & 0x0001) return fail (ErrorCode::unsupported, "Encrypted archives are not supported.");
        if (flags & 0x0008) return fail (ErrorCode::unsupported, "Archives written with data descriptors are not supported.");
        if (method != 0) return fail (ErrorCode::unsupported, "The entry “" + name + "” is compressed; collection archives store their entries uncompressed.");
        if (csize != usize || csize == 0xFFFFFFFFu || local == 0xFFFFFFFFu) return damaged ("the sizes of “" + name + "” disagree");
        if (! safeName (name)) return damaged ("it has an unsafe entry name");
        if (! names.insert (name).second) return damaged ("it names “" + name + "” twice");
        if ((std::uint64_t) local + 30 > cdOffset || get32 (a, local) != localSig) return damaged ("the entry “" + name + "” is not where the directory says");
        const std::size_t lNameLen = get16 (a, local + 26), lExtraLen = get16 (a, local + 28);
        if (get16 (a, local + 6) != flags || get16 (a, local + 8) != method || get32 (a, local + 14) != c || get32 (a, local + 18) != csize
            || get32 (a, local + 22) != usize || lNameLen != nameLen || a.substr (local + 30, lNameLen) != name)
            return damaged ("the headers of “" + name + "” disagree");
        const std::size_t dataFrom = local + 30 + lNameLen + lExtraLen;
        if ((std::uint64_t) dataFrom + csize > cdOffset) return damaged ("the data of “" + name + "” runs into the directory");
        ranges.push_back ({ local, dataFrom + csize });
        Entry e { name, std::string (a.substr (dataFrom, csize)) };
        if (crc (e.data) != c) return damaged ("“" + name + "” fails its checksum");
        out.push_back (std::move (e));
    }
    if (pos != end) return damaged ("its directory has unexplained data");
    std::sort (ranges.begin(), ranges.end(), [] (const Range& x, const Range& y) { return x.from < y.from; });
    for (std::size_t i = 1; i < ranges.size(); ++i) if (ranges[i].from < ranges[i - 1].to) return damaged ("two entries overlap");
    return out;
}

} // namespace sv::virt::zip
