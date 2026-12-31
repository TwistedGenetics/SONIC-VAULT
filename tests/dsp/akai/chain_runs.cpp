// Runs the app's own renderer (stage 5a Repitch, then stage 5b tg.akai.revised/1) on a list of files, for chain.py. Test tool, never shipped.
// chain_runs LIST DUMPDIR|-      LIST: id file channels semitones cents ratio cycle rate
// Prints: id, FNV-1a 64 of the bytes after Repitch, the source frame where every cycle begins, FNV-1a 64 of the output, whether the two
// stages run by hand give the renderer's own output, and the number of joins whose next best place scores less than 1e-12 lower.
#include "sv/dsp/AkaiStretch.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#ifdef SV_APP_LINK      // target sv_akai_chain_app_link (D-73): the app's libraries in the app's order; the audition loader is used first, as in the app
#include "sv/engine/Audition.h"
#endif
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using Channels = std::vector<std::vector<double>>;

static std::uint64_t fnv (const Channels& c)
{
    std::uint64_t h = 14695981039346656037ull;
    for (std::size_t i = 0; i < c[0].size(); ++i)
        for (const auto& x : c)
        {
            std::uint64_t u;
            std::memcpy (&u, &x[i], 8);
            for (int k = 0; k < 8; ++k) h = (h ^ (u >> (8 * k) & 255)) * 1099511628211ull;
        }
    return h;
}

static bool dump (const std::string& name, const Channels& c)
{
    std::FILE* f = std::fopen (name.c_str(), "wb");
    if (f == nullptr) return false;
    for (std::size_t i = 0; i < c[0].size(); ++i) for (const auto& x : c) std::fwrite (&x[i], 8, 1, f);
    return std::fclose (f) == 0;
}

/** Joins whose runner-up is within 1e-12 of the chosen place: DSP-SPECIFICATIONS section 13, written again here. */
static int nearTies (const Channels& c, const std::vector<sv::dsp::AkaiStretcher::Join>& joins, std::int64_t C)
{
    const auto n = (std::int64_t) c[0].size(), R = std::max<std::int64_t> (1, C / 20), M = std::max<std::int64_t> (32, sv::dsp::akaiFadeFrames (sv::dsp::AkaiMode::revised, C));
    std::vector<double> g ((std::size_t) n, 0.0);
    for (const auto& x : c) for (std::int64_t i = 0; i < n; ++i) g[(std::size_t) i] += x[(std::size_t) i];
    for (auto& v : g) v /= (double) c.size();
    auto read = [&] (std::int64_t a, double f) { return a < 0 || a >= n ? 0.0 : a + 1 >= n ? g[(std::size_t) a] : g[(std::size_t) a] + (g[(std::size_t) a + 1] - g[(std::size_t) a]) * f; };
    int close = 0;
    for (std::size_t k = 1; k < joins.size(); ++k)
    {
        auto score = [&] (std::int64_t place)
        {
            double xy = 0, xx = 0, yy = 0;
            for (std::int64_t j = 0; j < M; j += 2)
            {
                const double a = read (joins[k - 1].source + C + j, joins[k - 1].fraction), b = read (place + j, joins[k].fraction);
                xy += a * b; xx += a * a; yy += b * b;
            }
            return xy / (std::sqrt (xx * yy) + 1e-12);
        };
        const double own = score (joins[k].source);
        bool found = false;
        for (std::int64_t p = std::max<std::int64_t> (0, joins[k].source - 2 * R); p <= joins[k].source + 2 * R && ! found; ++p)
            found = p != joins[k].source && std::abs (own - score (p)) < 1e-12;      // 2 R each way: at least the whole search range
        close += found ? 1 : 0;
    }
    return close;
}

int main (int argc, char** v)
{
    if (argc != 3) return 2;
#ifdef SV_APP_LINK
    sv::engine::ClipLoader loader (1);
    if (sv::engine::resampleInterleaved (std::vector<float> (64, 0.5f), 1, 44100, 48000).empty()) return 2;
#endif
    std::FILE* list = std::fopen (v[1], "r");
    if (list == nullptr) return 2;
    const bool dumps = std::strcmp (v[2], "-") != 0;
    long long id;
    char file[1024];
    int nc, semitones, cycle, rate;
    double cents, ratio;
    while (std::fscanf (list, "%lld %1023s %d %d %lf %lf %d %d", &id, file, &nc, &semitones, &cents, &ratio, &cycle, &rate) == 8)
    {
        sv::render::SourcePcm pcm;
        pcm.sampleRate = rate;
        pcm.channels.resize ((std::size_t) nc);
        std::FILE* f = std::fopen (file, "rb");
        if (f == nullptr) return 2;
        float b;
        for (std::size_t i = 0; std::fread (&b, 4, 1, f) == 1; ++i) pcm.channels[i % (std::size_t) nc].push_back (b);
        std::fclose (f);

        auto r = sv::recipe::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", sv::render::pcmHash (pcm), pcm.sampleRate, nc, pcm.frames() });
        r.pitch.transposeSemitones = semitones; r.pitch.fineCents = cents;
        const auto pitched = sv::render::renderAudio (pcm, r);
        r.time.mode = sv::recipe::TimeMode::ratio; r.time.ratio = ratio; r.time.algorithm = sv::recipe::TimeAlgorithm::akaiRevised;
        r.time.akai = sv::recipe::AkaiParams { cycle, std::nullopt };
        const auto whole = sv::render::renderAudio (pcm, r);
        if (! pitched.ok() || ! whole.ok()) { std::fprintf (stderr, "%lld refused: %s\n", id, (pitched.ok() ? whole : pitched).error().message.c_str()); return 1; }

        // stage 5b by hand on stage 5a's output, to see its joins
        sv::dsp::AkaiStretcher s (sv::dsp::AkaiMode::revised, cycle);
        sv::dsp::StretchRequest q;
        q.channels = nc; q.timeRatio = ratio; q.sampleRate = rate;
        Channels out ((std::size_t) nc, std::vector<double> ((std::size_t) whole->frames()));
        std::vector<const double*> from;
        std::vector<double*> to;
        for (const auto& c : pitched->channels) from.push_back (c.data());
        for (auto& c : out) to.push_back (c.data());
        if (! s.process (q, from.data(), pitched->frames(), to.data(), whole->frames(), nullptr)) return 1;

        std::printf ("%lld %016llx ", id, (unsigned long long) fnv (pitched->channels));
        for (std::size_t i = 0; i < s.joins().size(); ++i) std::printf (i > 0 ? ",%lld" : "%lld", (long long) s.joins()[i].source);
        std::printf (" %016llx %d %d\n", (unsigned long long) fnv (whole->channels), out == whole->channels ? 1 : 0,
                     nearTies (pitched->channels, s.joins(), sv::dsp::akaiCycleFrames (cycle, rate)));
        if (dumps && ! (dump (std::string (v[2]) + "/" + std::to_string (id) + ".pitched", pitched->channels) && dump (std::string (v[2]) + "/" + std::to_string (id) + ".whole", whole->channels))) return 2;
    }
    std::fclose (list);
    return 0;
}
