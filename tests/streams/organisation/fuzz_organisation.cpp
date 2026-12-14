// Stream B robustness harness (evidence for the PNG decoder evaluation; not a ctest test).
//   sv_fuzz_organisation differential <corpus dir>          decode every PNG of make_png_corpus.py's corpus
//                                                           and compare with its oracle (pixel SHA-256)
//   sv_fuzz_organisation mutate <corpus dir> <iterations> <seed>
//                                                           mutation campaign over PNG, ZIP, .svcollection
//                                                           and backup readers; run it in the ASan/UBSan build
// No libFuzzer runtime is installed in the sandbox, so this is a self-contained mutator (bit and byte
// changes, inserts, deletes, truncation, chunk duplication and swapping, header field changes, splices),
// half the time repairing PNG chunk CRCs so mutations reach the inflater and the filters. Any crash,
// sanitizer report, or accepted input that breaks an invariant fails the run.
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Png.h"
#include "sv/virtual/Zip.h"
#include "sv/core/Json.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>

using namespace sv::virt;
namespace fs = std::filesystem;

namespace {
std::string readFile (const fs::path& p) { return orgtest::readText (p); }

std::uint32_t be32 (const std::string& s, std::size_t at)
{
    return ((std::uint32_t) (unsigned char) s[at] << 24) | ((std::uint32_t) (unsigned char) s[at + 1] << 16) | ((std::uint32_t) (unsigned char) s[at + 2] << 8) | (unsigned char) s[at + 3];
}
void put32 (std::string& s, std::size_t at, std::uint32_t v) { for (int k = 0; k < 4; ++k) s[at + (std::size_t) k] = (char) ((v >> (24 - 8 * k)) & 0xFF); }

struct ChunkPos { std::size_t at, len; };
std::vector<ChunkPos> chunks (const std::string& s)
{
    std::vector<ChunkPos> out;
    std::size_t pos = 8;
    while (pos + 12 <= s.size())
    {
        const auto len = be32 (s, pos);
        if (len > s.size() - pos - 12) break;
        out.push_back ({ pos, len });
        pos += 12 + len;
    }
    return out;
}
void fixCrcs (std::string& s)
{
    for (auto& c : chunks (s)) put32 (s, c.at + 8 + c.len, png::crc32 (reinterpret_cast<const std::uint8_t*> (s.data() + c.at + 4), 4 + c.len));
}

std::string mutate (std::string s, const std::vector<std::string>& corpus, std::mt19937& g)
{
    auto pick = [&] (std::size_t n) { return n == 0 ? std::size_t (0) : (std::size_t) (g() % n); };
    const int steps = 1 + (int) (g() % 4);
    for (int k = 0; k < steps && ! s.empty(); ++k)
    {
        switch (g() % 11)
        {
            case 0: s[pick (s.size())] ^= (char) (1u << (g() % 8)); break;
            case 1: { static const unsigned char v[] = { 0, 0xFF, 0x7F, 0x80, 1, 0xFE }; s[pick (s.size())] = (char) v[g() % 6]; break; }
            case 2: s.insert (pick (s.size() + 1), std::string (1 + g() % 16, (char) (g() & 0xFF))); break;
            case 3: { const auto at = pick (s.size()); s.erase (at, 1 + g() % 64); break; }
            case 4: s.resize (pick (s.size())); break;
            case 5: { auto c = chunks (s); if (c.size() > 1) { auto& x = c[pick (c.size())]; s.insert (x.at, s.substr (x.at, 12 + x.len)); } break; }
            case 6: { auto c = chunks (s); if (c.size() > 2) { auto a = c[1 + pick (c.size() - 1)], b = c[1 + pick (c.size() - 1)];
                      if (a.at > b.at) std::swap (a, b);
                      if (a.at != b.at) { const auto ca = s.substr (a.at, 12 + a.len), cb = s.substr (b.at, 12 + b.len);
                                          s = s.substr (0, a.at) + cb + s.substr (a.at + 12 + a.len, b.at - a.at - 12 - a.len) + ca + s.substr (b.at + 12 + b.len); } } break; }
            case 7: if (s.size() > 29) s[16 + pick (13)] = (char) (g() & 0xFF); break;          // IHDR fields
            case 8: if (s.size() > 33) put32 (s, 16 + 4 * (g() % 2), (std::uint32_t) (g() % 2 ? g() : g() % 2048)); break;
            case 9: { const auto& o = corpus[pick (corpus.size())]; const auto at = pick (s.size()); const auto from = pick (o.size());
                      s = s.substr (0, at) + o.substr (from, 1 + g() % 512); break; }
            default: { auto c = chunks (s); for (auto& x : c) if (s.compare (x.at + 4, 4, "IDAT") == 0 && x.len > 0)
                       { s[x.at + 8 + pick (x.len)] ^= (char) (1 + g() % 255); break; } break; }
        }
    }
    if (g() % 2) fixCrcs (s);
    return s;
}

int differential (const fs::path& dir)
{
    const auto manifest = sv::json::parse (readFile (dir / "manifest.json"));
    if (! manifest) { std::fprintf (stderr, "no manifest\n"); return 2; }
    int ok = 0, bad = 0;
    std::map<std::string, int> byType;
    const auto t0 = std::chrono::steady_clock::now();
    for (auto& [name, e] : manifest->members())
    {
        auto r = png::decode (readFile (dir / name));
        const bool same = r.ok() && r->width == (int) e["width"].asNumber() && r->height == (int) e["height"].asNumber()
                          && r->bitDepth == (int) e["bitDepth"].asNumber() && r->colourType == (int) e["colourType"].asNumber()
                          && sv::sha256Hex (std::string_view (reinterpret_cast<const char*> (r->pixels.data()), r->pixels.size())) == e["pixelsSha256"].asString();
        if (same) { ++ok; ++byType["type " + std::to_string ((int) e["colourType"].asNumber()) + " depth " + std::to_string ((int) e["bitDepth"].asNumber())]; }
        else { ++bad; std::fprintf (stderr, "MISMATCH %s: %s\n", name.c_str(), r.ok() ? "different pixels or header" : r.error().message.c_str()); }
    }
    const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("differential: %d files decoded identically to the oracle, %d mismatches, %.2f s\n", ok, bad, s);
    for (auto& [k, n] : byType) std::printf ("  %-20s %d\n", k.c_str(), n);
    return bad ? 1 : 0;
}

int campaign (const fs::path& dir, long iterations, unsigned seed)
{
    std::vector<std::string> pngs;
    for (auto& e : fs::directory_iterator (dir)) if (e.path().extension() == ".png") pngs.push_back (readFile (e.path()));
    for (auto& e : fs::directory_iterator (svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png"))
        if (e.path().extension() == ".png") pngs.push_back (readFile (e.path()));
    std::sort (pngs.begin(), pngs.end());
    // A real .svcollection and backup from a synthetic organisation (with an embedded icon).
    orgtest::OrgDb t (true, 60);
    svtest::TempDir tmp;
    Organiser o (*t.db);
    NewNode n; n.kind = NodeKind::songProject; n.name = "Track";
    const auto song = *o.create (n);
    NewNode f; f.name = "Kicks"; f.parent = song;
    const auto kicks = *o.create (f);
    std::vector<ItemRef> refs;
    for (auto id : t.samples (12)) refs.push_back ({ ItemRef::Kind::sample, id });
    (void) o.addItems (kicks, refs);
    (void) o.createSmartFolder ("Short", song, orgtest::textQuery ("kick"));
    const std::string collection = *exportCollection (o, song, CollectionExportOptions {});
    const std::string backup = backupText (*makeBackup (o, BackupOptions {}));
    const std::string zipSample = zip::write ({ { "a.json", "{\"x\":1}" }, { "icons/b.png", pngs.front() }, { "c", std::string (300, 'z') } });

    std::mt19937 g (seed);
    struct Tally { long runs = 0, accepted = 0; std::map<std::string, long> refused; };
    std::map<std::string, Tally> tally;
    auto note = [&] (const std::string& target, bool accepted, const std::string& code)
    {
        auto& t2 = tally[target];
        ++t2.runs;
        if (accepted) ++t2.accepted; else ++t2.refused[code];
    };
    int failures = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (long i = 0; i < iterations; ++i)
    {
        const int target = (int) (i % 10);
        if (target < 7)          // PNG: 70 % of the runs
        {
            const auto input = mutate (pngs[(std::size_t) (g() % pngs.size())], pngs, g);
            auto r = png::decode (input);
            note ("png", r.ok(), r.ok() ? std::string() : r.error().code);
            if (r.ok())
            {
                const std::size_t row = ((std::size_t) r->width * (std::size_t) r->channels * (std::size_t) r->bitDepth + 7) / 8;
                if (r->width < 16 || r->height < 16 || r->width > 1024 || r->height > 1024 || r->rowBytes != row
                    || r->pixels.size() != row * (std::size_t) r->height || input.size() > 2u * 1024 * 1024)
                { ++failures; std::fprintf (stderr, "PNG invariant broken at iteration %ld\n", i); }
            }
        }
        else if (target == 7)
        {
            const auto input = mutate (zipSample, { zipSample }, g);
            auto r = zip::read (input);
            note ("zip", r.ok(), r.ok() ? std::string() : r.error().code);
            if (r.ok() && zip::write (*r).size() > input.size() + 64) { ++failures; std::fprintf (stderr, "ZIP invariant broken at iteration %ld\n", i); }
        }
        else if (target == 8)
        {
            auto r = readCollection (mutate (collection, { collection }, g));
            note ("svcollection", r.ok(), r.ok() ? std::string() : r.error().code);
        }
        else
        {
            std::string s = backup;
            for (int k = 0; k < 1 + (int) (g() % 3); ++k) if (! s.empty()) s[(std::size_t) (g() % s.size())] = (char) (32 + g() % 95);
            auto r = readBackup (s);
            note ("backup", r.ok(), r.ok() ? std::string() : r.error().code);
        }
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("mutation campaign: %ld iterations, seed %u, %.1f s, corpus %zu PNGs\n", iterations, seed, secs, pngs.size());
    for (auto& [name, t2] : tally)
    {
        std::printf ("  %-13s runs %8ld  accepted %7ld  refused:", name.c_str(), t2.runs, t2.accepted);
        for (auto& [code, c] : t2.refused) std::printf (" %s %ld", code.c_str(), c);
        std::printf ("\n");
    }
    std::printf ("invariant failures: %d\n", failures);
    return failures ? 1 : 0;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc >= 3 && std::string (argv[1]) == "differential") return differential (argv[2]);
    if (argc >= 5 && std::string (argv[1]) == "mutate") return campaign (argv[2], std::stol (argv[3]), (unsigned) std::stoul (argv[4]));
    std::fprintf (stderr, "usage: sv_fuzz_organisation differential DIR | mutate DIR ITERATIONS SEED\n");
    return 2;
}
