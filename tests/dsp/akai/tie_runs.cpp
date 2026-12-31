// Runs tg.akai.*/1 (the app's own source) or the prototype of /2 on a list of files, for ties.py. Test tool, never shipped.
// tie_runs LIST METHOD DUMPDIR|-      LIST: id file channels mode ratio cycle rate frames
// Prints: id, FNV-1a 64 of the output's bytes, the source frame where every cycle begins.
#include "AkaiStretch2.h"
#include "sv/dsp/AkaiStretch.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

template <class Stretcher>
static bool go (Stretcher s, const sv::dsp::StretchRequest& q, const std::vector<const double*>& from, std::int64_t n, const std::vector<double*>& to, std::int64_t frames, std::vector<long long>& places)
{
    if (! s.process (q, from.data(), n, to.data(), frames, nullptr)) return false;
    for (const auto& j : s.joins()) places.push_back ((long long) j.source);
    return true;
}

int main (int argc, char** v)
{
    if (argc != 4) return 2;
    std::FILE* list = std::fopen (v[1], "r");
    if (list == nullptr) return 2;
    const bool second = std::strcmp (v[2], "2") == 0;
    long long id, frames;
    char file[1024];
    int nc, mode, cycle;
    double ratio, rate;
    while (std::fscanf (list, "%lld %1023s %d %d %lf %d %lf %lld", &id, file, &nc, &mode, &ratio, &cycle, &rate, &frames) == 8)
    {
        std::vector<std::vector<double>> in ((std::size_t) nc), out ((std::size_t) nc, std::vector<double> ((std::size_t) frames));
        std::FILE* f = std::fopen (file, "rb");
        if (f == nullptr) return 2;
        float b;
        for (std::size_t i = 0; std::fread (&b, 4, 1, f) == 1; ++i) in[i % (std::size_t) nc].push_back ((double) b);
        std::fclose (f);
        std::vector<const double*> from;
        std::vector<double*> to;
        for (auto& c : in) from.push_back (c.data());
        for (auto& c : out) to.push_back (c.data());
        sv::dsp::StretchRequest q;
        q.channels = nc; q.timeRatio = ratio; q.sampleRate = rate;
        std::vector<long long> places;
        const auto n = (std::int64_t) in[0].size();
        const auto m = (sv::dsp::AkaiMode) mode;
        if (! (second ? go (sv::dsp::proto::AkaiStretcher2 (m, cycle), q, from, n, to, frames, places) : go (sv::dsp::AkaiStretcher (m, cycle), q, from, n, to, frames, places))) return 1;
        std::uint64_t h = 14695981039346656037ull;
        for (std::int64_t i = 0; i < frames; ++i)
            for (const auto& c : out)
            {
                std::uint64_t u;
                std::memcpy (&u, &c[(std::size_t) i], 8);
                for (int k = 0; k < 8; ++k) h = (h ^ (u >> (8 * k) & 255)) * 1099511628211ull;
            }
        std::printf ("%lld %016llx ", id, (unsigned long long) h);
        for (std::size_t i = 0; i < places.size(); ++i) std::printf (i > 0 ? ",%lld" : "%lld", places[i]);
        std::printf ("\n");
        if (std::strcmp (v[3], "-") != 0)
        {
            f = std::fopen ((std::string (v[3]) + "/" + std::to_string (id) + "." + v[2] + ".f64").c_str(), "wb");
            if (f == nullptr) return 2;
            for (std::int64_t i = 0; i < frames; ++i) for (auto& c : out) std::fwrite (&c[(std::size_t) i], 8, 1, f);
            std::fclose (f);
        }
    }
    std::fclose (list);
    return 0;
}
