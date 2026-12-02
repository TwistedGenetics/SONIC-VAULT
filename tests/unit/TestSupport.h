#pragma once
// Test helpers: an independent WAV writer (not dr_wav, so decoder tests do not test a library
// against itself), signal generators and a temporary directory.
#include "sv/core/Util.h"
#include "sv/platform/Platform.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace svtest {

namespace fs = std::filesystem;

struct TempDir
{
    fs::path path;
    TempDir() { path = fs::temp_directory_path() / ("sv-test-" + sv::newUuid()); fs::create_directories (path); }
    ~TempDir() { std::error_code ec; fs::remove_all (path, ec); }
};

inline constexpr double pi = 3.14159265358979323846;

/** Interleaved sine: every channel identical unless phaseStep is set. */
inline std::vector<float> sine (double hz, double amplitude, double seconds, int rate, int channels = 1, double dc = 0)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> v (n * (std::size_t) channels);
    for (std::size_t i = 0; i < n; ++i)
        for (int c = 0; c < channels; ++c)
            v[i * (std::size_t) channels + (std::size_t) c] = (float) (amplitude * std::sin (2 * pi * hz * (double) i / rate) + dc);
    return v;
}

inline std::vector<float> saw (double hz, double amplitude, double seconds, int rate)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> v (n);
    for (std::size_t i = 0; i < n; ++i) { const double ph = std::fmod (hz * (double) i / rate, 1.0); v[i] = (float) (amplitude * (2 * ph - 1)); }
    return v;
}

inline std::vector<float> noise (double amplitude, double seconds, int rate, unsigned seed = 1)
{
    std::mt19937 g (seed);
    std::uniform_real_distribution<float> d (-1.0f, 1.0f);
    std::vector<float> v ((std::size_t) std::llround (seconds * rate));
    for (auto& x : v) x = (float) amplitude * d (g);
    return v;
}

inline std::vector<float> silence (double seconds, int rate, int channels = 1)
{
    return std::vector<float> ((std::size_t) std::llround (seconds * rate) * (std::size_t) channels, 0.0f);
}

inline void append (std::vector<float>& a, const std::vector<float>& b) { a.insert (a.end(), b.begin(), b.end()); }

struct WavOptions
{
    int bits = 16;                 // 16, 24, 32 (int) or 32 float when isFloat
    bool isFloat = false;
    std::optional<int> smplRoot;   // writes a smpl chunk
    std::optional<float> acidTempo;
    std::optional<int> acidRoot;
    bool acidOneShot = false;
};

inline void put16 (std::string& s, std::uint16_t v) { s += (char) (v & 0xff); s += (char) (v >> 8); }
inline void put32 (std::string& s, std::uint32_t v) { for (int i = 0; i < 4; ++i) s += (char) ((v >> (8 * i)) & 0xff); }

inline void writeWav (const fs::path& file, const std::vector<float>& interleaved, int rate, int channels, WavOptions o = {})
{
    std::string data;
    const int bytes = o.bits / 8;
    for (float f : interleaved)
    {
        if (o.isFloat) { std::uint32_t u; std::memcpy (&u, &f, 4); put32 (data, u); continue; }
        const double maxv = std::ldexp (1.0, o.bits - 1) - 1;
        auto q = (std::int64_t) std::llround (std::max (-1.0, std::min (1.0, (double) f)) * maxv);
        for (int b = 0; b < bytes; ++b) data += (char) ((q >> (8 * b)) & 0xff);
    }
    std::string chunks;
    chunks += "fmt "; put32 (chunks, 16);
    put16 (chunks, o.isFloat ? 3 : 1); put16 (chunks, (std::uint16_t) channels); put32 (chunks, (std::uint32_t) rate);
    put32 (chunks, (std::uint32_t) (rate * channels * bytes)); put16 (chunks, (std::uint16_t) (channels * bytes)); put16 (chunks, (std::uint16_t) o.bits);
    if (o.smplRoot)
    {
        chunks += "smpl"; put32 (chunks, 36 + 24);
        put32 (chunks, 0); put32 (chunks, 0); put32 (chunks, (std::uint32_t) (1000000000.0 / rate));
        put32 (chunks, (std::uint32_t) *o.smplRoot); put32 (chunks, 0); put32 (chunks, 0); put32 (chunks, 0);
        put32 (chunks, 1); put32 (chunks, 0);                                   // one loop
        put32 (chunks, 0); put32 (chunks, 0); put32 (chunks, 100); put32 (chunks, 999); put32 (chunks, 0); put32 (chunks, 0);
    }
    if (o.acidTempo || o.acidRoot)
    {
        chunks += "acid"; put32 (chunks, 24);
        std::uint32_t flags = (o.acidOneShot ? 1u : 0u) | (o.acidRoot ? 2u : 0u);
        put32 (chunks, flags); put16 (chunks, (std::uint16_t) o.acidRoot.value_or (60)); put16 (chunks, 0x8000);
        put32 (chunks, 0); put32 (chunks, 4); put16 (chunks, 4); put16 (chunks, 4);
        float t = o.acidTempo.value_or (120.0f); std::uint32_t u; std::memcpy (&u, &t, 4); put32 (chunks, u);
    }
    chunks += "data"; put32 (chunks, (std::uint32_t) data.size()); chunks += data;
    if (data.size() % 2) chunks += '\0';
    std::string out = "RIFF"; put32 (out, (std::uint32_t) (4 + chunks.size())); out += "WAVE"; out += chunks;
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (out.data(), (std::streamsize) out.size());
}

inline fs::path sourceDir() { return fs::path (SV_SOURCE_DIR); }

/** SV-R44: Finder aliases in tests. On macOS they are real aliases (written by the system, resolved by
    it: a target moved or renamed on its volume is followed by its bookmark). Elsewhere, where aliases
    cannot be made, they are simulated through the platform's test hooks: an alias file holds bookmark
    data ("book....mark" and a number), the number's target is kept here, and moveTarget() follows a
    moved target as the system's bookmark would. Install one per test, before scanning. */
class TestAliases
{
public:
    static bool real()
    {
#if defined(__APPLE__)
        return true;
#else
        return false;
#endif
    }
    TestAliases() : state (std::make_shared<State>())
    {
        if (real()) return;
        auto st = state;
        auto h = std::make_shared<sv::platform::FinderAliasHooks>();
        h->isAlias = [] (const fs::path& f) { return read (f).has_value(); };
        h->bookmark = [] (const fs::path& f, std::string* error) -> std::optional<std::vector<std::uint8_t>>
        {
            auto b = read (f);
            if (! b && error) *error = "no bookmark data in the alias";
            return b;
        };
        h->resolve = [st] (const std::vector<std::uint8_t>& b, std::string* error) -> std::optional<fs::path>
        {
            const std::string s (b.begin(), b.end());
            const auto at = s.find (marker());
            std::lock_guard<std::mutex> l (st->m);
            if (at != std::string::npos)
                if (auto it = st->targets.find (s.substr (at + marker().size())); it != st->targets.end())
                {
                    std::error_code ec;
                    if (fs::exists (it->second, ec)) return it->second;
                }
            if (error) *error = "the alias's target was not found (it may be on a drive that is not connected)";
            return std::nullopt;
        };
        sv::platform::setFinderAliasHooksForTests (h);
    }
    ~TestAliases() { if (! real()) sv::platform::setFinderAliasHooksForTests (nullptr); }
    TestAliases (const TestAliases&) = delete;
    TestAliases& operator= (const TestAliases&) = delete;

    /** Writes an alias at `alias` to `target` (a folder or a file). */
    bool make (const fs::path& target, const fs::path& alias)
    {
        fs::create_directories (alias.parent_path());
        std::error_code ec;
        fs::remove (alias, ec);                       // re-pointing an alias: a new one in its place
        if (real()) return sv::platform::makeFinderAliasForTests (target, alias);
        std::string id;
        {
            std::lock_guard<std::mutex> l (state->m);
            id = std::to_string (state->next++);
            state->targets[id] = target;
        }
        std::string data ("book\0\0\0\0mark", 12);
        data += marker() + id;
        std::ofstream (alias, std::ios::binary | std::ios::trunc).write (data.data(), (std::streamsize) data.size());
        return true;
    }
    /** Moves or renames a target on its volume, as in Finder; the aliases to it (and into it) follow. */
    void moveTarget (const fs::path& from, const fs::path& to)
    {
        fs::create_directories (to.parent_path());
        fs::rename (from, to);
        if (real()) return;
        std::lock_guard<std::mutex> l (state->m);
        const std::string f = sv::pathToUtf8 (from);
        for (auto& [id, t] : state->targets)
        {
            const std::string s = sv::pathToUtf8 (t);
            if (s == f) t = to;
            else if (s.size() > f.size() && s.compare (0, f.size(), f) == 0 && s[f.size()] == '/') t = sv::utf8ToPath (sv::pathToUtf8 (to) + s.substr (f.size()));
        }
    }
private:
    struct State { std::mutex m; std::map<std::string, fs::path> targets; int next = 1; };
    std::shared_ptr<State> state;
    static const std::string& marker() { static const std::string m = "SV-TEST-ALIAS:"; return m; }
    static std::optional<std::vector<std::uint8_t>> read (const fs::path& f)
    {
        std::ifstream in (f, std::ios::binary);
        char buf[64] {};
        in.read (buf, sizeof buf);
        const std::string s (buf, (std::size_t) std::max<std::streamsize> (0, in.gcount()));
        if (s.size() < 12 || s.compare (0, 4, "book") != 0 || s.compare (8, 4, "mark") != 0 || s.find (marker()) == std::string::npos) return std::nullopt;
        return std::vector<std::uint8_t> (s.begin(), s.end());
    }
};

} // namespace svtest
