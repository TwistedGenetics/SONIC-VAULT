// Writes breaks, and what tg.slicefit/1 makes of them, for the onset instrument in Python (tests/dsp/onset2). Evaluation only, never in the app.
//   dump SET SEED_DENSE SEED_SEPARATED DIR [products]     SET: development | heldout
// Per break: NAME.json (rate, hits in frames, conditions) and NAME.f64 (the mono mix). With "products": NAME-<ratio>-<tail>.f64 and the hits' places.
// The seeds come from the caller, so that a held-out run names what was registered.
#include "Sets.h"
#include "sv/dsp/SliceFit.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace {
template <typename T> std::vector<double> mono (const std::vector<std::vector<T>>& c)
{
    std::vector<double> m (c[0].size(), 0.0);
    for (const auto& x : c) for (std::size_t i = 0; i < m.size(); ++i) m[i] += (double) x[i] / (double) c.size();
    return m;
}
void write (const std::filesystem::path& p, const std::vector<double>& v) { std::ofstream (p, std::ios::binary).write (reinterpret_cast<const char*> (v.data()), (std::streamsize) (v.size() * sizeof (double))); }
std::string list (const std::vector<std::int64_t>& v) { std::string s = "["; for (std::size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + std::to_string (v[i]); return s + "]"; }
} // namespace

int main (int argc, char** argv)
{
    if (argc < 5) { std::puts ("usage: see the head of dump.cpp"); return 2; }
    const bool heldOut = std::string (argv[1]) == "heldout", products = argc > 5;
    const std::filesystem::path dir (argv[4]);
    std::filesystem::create_directories (dir);
    const double offset = heldOut ? 0.9 : 0.0;
    for (int which = 0; which < 2; ++which)
    {
        const auto seed = std::strtoull (argv[2 + which], nullptr, 10);
        const auto set = which == 0 ? svtest::onset2::dense (seed, offset) : svtest::onset2::separated (seed, offset);
        for (std::size_t i = 0; i < set.size(); ++i)
        {
            const auto& b = set[i];
            char name[32]; std::snprintf (name, sizeof name, "%c%02zu", which == 0 ? 'D' : 'S', i);
            write (dir / (std::string (name) + ".f64"), mono (b.pcm));
            std::string places;
            if (products)
                for (const double ratio : { 0.8, 0.9, 1.1, 1.25 })
                    for (const auto tail : { sv::dsp::SliceTail::gap, sv::dsp::SliceTail::repeat })
                    {
                        sv::dsp::SliceFitRequest q { b.rate, (std::int64_t) b.pcm[0].size(), ratio, { 0 }, tail };
                        for (auto at : b.onsets) if (at > 0) q.starts.push_back (at);
                        std::vector<std::vector<double>> in, out;
                        for (const auto& c : b.pcm) in.emplace_back (c.begin(), c.end());
                        if (const auto done = sv::dsp::applySliceFit (q, in, out); ! done) { std::printf ("ERROR %s: %s\n", name, done.error().message.c_str()); return 1; }
                        char key[32]; std::snprintf (key, sizeof key, "%.2f-%s", ratio, tail == sv::dsp::SliceTail::gap ? "gap" : "repeat");
                        write (dir / (std::string (name) + "-" + key + ".f64"), mono (out));
                        std::vector<std::int64_t> at;
                        for (auto h : b.onsets) at.push_back ((std::int64_t) std::nearbyint ((double) h * ratio));
                        places += std::string (places.empty() ? "" : ", ") + "\"" + key + "\": " + list (at);
                    }
            std::ofstream (dir / (std::string (name) + ".json")) << "{\"name\": \"" << b.name << "\", \"set\": \"" << (which == 0 ? "dense" : "separated") << "\", \"rate\": " << b.rate << ", \"hits\": " << list (b.onsets)
                                                                << ", \"places\": {" << places << "}}\n";
        }
        std::printf ("%s: %zu breaks from seed %llu\n", which == 0 ? "dense" : "separated", set.size(), (unsigned long long) seed);
    }
    return 0;
}
