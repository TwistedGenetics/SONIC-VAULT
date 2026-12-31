// D-73 (ADR-0045): the pitch-variant score of each break against itself repitched, for two builds of sv_similarity's Restore.cpp: with and without
// -ffp-contract=off. Test tool, never shipped. score_runs WAV16...      line: file semitones score shift mode, FNV of the restored fingerprint
#include "sv/similarity/PitchVariant.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace {
struct Mono final : sv::contracts::PcmSource
{
    std::vector<float> x;
    sv::contracts::PcmInfo i;
    Mono (std::vector<float> v, double rate) : x (std::move (v)) { i.channels = 1; i.sampleRate = rate; i.frames = (std::int64_t) x.size(); i.pcmHash = "xxh3-128:00000000000000000000000000000000"; }
    const sv::contracts::PcmInfo& info() const override { return i; }
    std::string sourceFileUtf8() const override { return {}; }
    sv::Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* c) const override
    {
        const auto n = std::max<std::int64_t> (0, std::min (count, i.frames - start));
        std::copy_n (x.begin() + start, n, c[0]);
        return n;
    }
};
}

int main (int argc, char** v)
{
    using namespace sv::similarity;
    for (int a = 1; a < argc; ++a)
    {
        std::ifstream f (v[a], std::ios::binary);
        const std::string b ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
        std::int32_t rate = 0;
        std::memcpy (&rate, b.data() + 24, 4);
        std::vector<float> x;
        for (int turn = 0; turn < 4; ++turn)                                   // four times: long enough for the check
            for (std::size_t p = 44; p + 4 <= b.size(); p += 4) { std::int16_t s; std::memcpy (&s, b.data() + p, 2); x.push_back ((float) s / 32768.0f); }
        const auto one = preparePitchVariantItem (Mono (x, rate));
        if (! one) return 1;
        for (const int semitones : { -5, -2, 3, 7 })
        {
            std::vector<float> y;                                              // varispeed by a straight line: the same in every build that does not fuse
            const double step = std::pow (2.0, semitones / 12.0);
            for (double at = 0; at < (double) x.size() - 1; at += step) y.push_back (x[(std::size_t) at]);
            const auto two = preparePitchVariantItem (Mono (y, rate));
            if (! two) return 1;
            const auto m = verifyPitchVariant (*one, *two);
            std::printf ("%s %d %.17g %.17g %s\n", v[a] + (std::string (v[a]).rfind ('/') + 1), semitones, m.effectiveV02(), m.semitones, m.mode.c_str());
        }
    }
    return 0;
}
