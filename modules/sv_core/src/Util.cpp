#include "sv/core/Util.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <random>

namespace sv {

std::int64_t nowMillis()
{
    using namespace std::chrono;
    return duration_cast<milliseconds> (system_clock::now().time_since_epoch()).count();
}

double monotonicSeconds()
{
    using namespace std::chrono;
    return duration<double> (steady_clock::now().time_since_epoch()).count();
}

std::string nowIso()
{
    const std::int64_t ms = nowMillis();
    const std::time_t secs = (std::time_t) (ms / 1000);
    std::tm t {};
#if defined(_WIN32)
    gmtime_s (&t, &secs);
#else
    gmtime_r (&secs, &t);
#endif
    char buf[64];
    std::snprintf (buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                   t.tm_hour, t.tm_min, t.tm_sec, (int) (ms % 1000));
    return buf;
}

std::string newUuid()
{
    static std::mutex m;
    static std::mt19937_64 rng { std::random_device{}() ^ (std::uint64_t) nowMillis() };
    std::uint8_t b[16];
    const std::uint64_t ms = (std::uint64_t) nowMillis();
    {
        std::lock_guard<std::mutex> lock (m);
        const std::uint64_t r1 = rng(), r2 = rng();
        for (int i = 0; i < 8; ++i) { b[8 + i] = (std::uint8_t) (r2 >> (8 * i)); }
        b[6] = (std::uint8_t) (r1 & 0xff); b[7] = (std::uint8_t) ((r1 >> 8) & 0xff);
    }
    for (int i = 0; i < 6; ++i) b[i] = (std::uint8_t) (ms >> (40 - 8 * i));
    b[6] = (std::uint8_t) (0x70 | (b[6] & 0x0f));   // version 7
    b[8] = (std::uint8_t) (0x80 | (b[8] & 0x3f));   // RFC 9562 variant
    char out[37];
    std::snprintf (out, sizeof out, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                   b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
    return out;
}

std::string toLower (std::string_view s)
{
    std::string r (s);
    for (auto& c : r) if (c >= 'A' && c <= 'Z') c = (char) (c - 'A' + 'a');
    return r;
}

std::string trim (std::string_view s)
{
    std::size_t a = 0, b = s.size();
    while (a < b && (unsigned char) s[a] <= ' ') ++a;
    while (b > a && (unsigned char) s[b - 1] <= ' ') --b;
    return std::string (s.substr (a, b - a));
}

std::vector<std::string> split (std::string_view s, char sep)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= s.size(); ++i)
        if (i == s.size() || s[i] == sep) { out.emplace_back (s.substr (start, i - start)); start = i + 1; }
    return out;
}

bool startsWith (std::string_view s, std::string_view p) { return s.substr (0, p.size()) == p; }
bool endsWith (std::string_view s, std::string_view p) { return s.size() >= p.size() && s.substr (s.size() - p.size()) == p; }

std::string pathToUtf8 (const std::filesystem::path& p)
{
    const auto u8 = p.generic_u8string();
    return std::string (u8.begin(), u8.end());
}

std::filesystem::path utf8ToPath (std::string_view s)
{
    return std::filesystem::path (std::u8string (s.begin(), s.end()));
}

std::string relativeUtf8 (const std::filesystem::path& p, const std::filesystem::path& root)
{
    std::error_code ec;
    const auto rel = p.lexically_relative (root);
    if (rel.empty() || *rel.begin() == "..") return {};
    const std::string r = pathToUtf8 (rel);
    return r == "." ? std::string() : r;
}

std::string midiNoteName (int midi, NoteNaming naming)
{
    static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    if (midi < 0 || midi > 127) return "?";
    const int octave = midi / 12 - (naming == NoteNaming::c3IsMiddleC ? 2 : 1);
    return std::string (names[midi % 12]) + std::to_string (octave);
}

} // namespace sv
