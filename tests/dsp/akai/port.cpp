// Runs the app's own port (sv_dsp, AkaiStretcher) on a file, for measure.py. Test tool, never shipped.
// port in.f32 channels mode ratio cycle rate outFrames out.f64 joins.txt
#include "sv/dsp/AkaiStretch.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

int main (int argc, char** v)
{
    if (argc != 10) { std::fprintf (stderr, "port in.f32 channels mode ratio cycle rate outFrames out.f64 joins.txt\n"); return 2; }
    const int nc = std::atoi (v[2]);
    std::vector<std::vector<double>> in ((std::size_t) nc);
    FILE* f = std::fopen (v[1], "rb");
    if (f == nullptr || nc < 1) return 2;
    float b;
    for (std::size_t i = 0; std::fread (&b, 4, 1, f) == 1; ++i) in[i % (std::size_t) nc].push_back ((double) b);
    std::fclose (f);
    const std::int64_t frames = std::atoll (v[7]);
    std::vector<std::vector<double>> out ((std::size_t) nc, std::vector<double> ((std::size_t) frames));
    std::vector<const double*> from; std::vector<double*> to;
    for (auto& c : in) from.push_back (c.data());
    for (auto& c : out) to.push_back (c.data());
    sv::dsp::AkaiStretcher s ((sv::dsp::AkaiMode) std::atoi (v[3]), std::atoi (v[5]));
    sv::dsp::StretchRequest q;
    q.channels = nc; q.timeRatio = std::atof (v[4]); q.sampleRate = std::atof (v[6]);
    if (! s.process (q, from.data(), (std::int64_t) in[0].size(), to.data(), frames, nullptr)) { std::puts ("refused"); return 1; }
    f = std::fopen (v[8], "wb");
    for (std::int64_t i = 0; i < frames; ++i) for (auto& c : out) std::fwrite (&c[(std::size_t) i], 8, 1, f);
    std::fclose (f);
    f = std::fopen (v[9], "w");
    for (const auto& j : s.joins()) std::fprintf (f, "%lld %lld %.17g\n", (long long) j.out, (long long) j.source, j.fraction);
    std::fclose (f);
    return 0;
}
