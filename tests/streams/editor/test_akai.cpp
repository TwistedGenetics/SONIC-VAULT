// The Classic Akai style time stretch (package A, D-67): tg.akai.classic/1, revised/1, hard/1 (DSP-SPECIFICATIONS §13) and stage 5b.
// The criteria are A1 to A8 of docs/parallel/package-d66/README.md. A2 to A6 are also measured from outside by
// tests/dsp/akai/measure.py, with a reference that is not a translation of this code; the results are in
// docs/research/editor/D67-A.md. A4 is held there only.
#include "EditorTestSupport.h"
#include "sv/dsp/AkaiStretch.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/EditorDocument.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>

using namespace sv::render;
namespace rc = sv::recipe;
namespace dsp = sv::dsp;
using Channels = std::vector<std::vector<double>>;

namespace {

struct Ratio { std::int64_t p, q; double value() const { return (double) p / (double) q; } };
constexpr Ratio ratios[] = { { 1, 4 }, { 1, 2 }, { 4, 5 }, { 1, 1 }, { 5, 4 }, { 2, 1 }, { 4, 1 } };
constexpr dsp::AkaiMode modes[] = { dsp::AkaiMode::classic, dsp::AkaiMode::revised, dsp::AkaiMode::hard };
constexpr rc::TimeAlgorithm algorithms[] = { rc::TimeAlgorithm::akaiClassic, rc::TimeAlgorithm::akaiRevised, rc::TimeAlgorithm::akaiHard };

/** round-half-even (n p / q) in whole numbers: no floating point, so not the renderer's own arithmetic. */
std::int64_t exactLength (std::int64_t n, std::int64_t p, std::int64_t q)
{
    const auto whole = n * p / q, rest = n * p % q;
    return whole + (2 * rest > q || (2 * rest == q && whole % 2 == 1) ? 1 : 0);
}

Channels integers (std::int64_t frames, int channels, std::int64_t seed)
{
    const auto v = svtest::editor::integerSignal ("lcg", frames, channels, seed);
    Channels out ((std::size_t) channels);
    for (std::size_t i = 0; i < v.size(); ++i) out[i % (std::size_t) channels].push_back ((double) v[i] / 32768.0);
    return out;
}

std::optional<Channels> stretch (const Channels& in, dsp::AkaiMode mode, double ratio, int cycle, double rate, std::vector<dsp::AkaiStretcher::Join>* joins = nullptr)
{
    dsp::AkaiStretcher s (mode, cycle);
    dsp::StretchRequest q;
    q.sampleRate = rate; q.channels = (int) in.size(); q.timeRatio = ratio;
    const auto n = std::max<std::int64_t> (1, (std::int64_t) std::nearbyint ((double) in[0].size() * ratio));
    Channels out (in.size(), std::vector<double> ((std::size_t) n, 99.0));      // 99: a frame left out would show
    std::vector<const double*> from;
    std::vector<double*> to;
    for (const auto& c : in) from.push_back (c.data());
    for (auto& c : out) to.push_back (c.data());
    if (! s.process (q, from.data(), (std::int64_t) in[0].size(), to.data(), n, nullptr)) return std::nullopt;
    if (joins) *joins = s.joins();
    return out;
}

SourcePcm toPcm (const Channels& c, int rate)
{
    SourcePcm p;
    p.sampleRate = rate;
    for (const auto& x : c) p.channels.emplace_back (x.begin(), x.end());
    return p;
}

rc::Recipe recipeFor (const SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

rc::Time byRatio (double ratio, rc::TimeAlgorithm a = rc::TimeAlgorithm::akaiClassic, std::int64_t cycle = 1000)
{
    rc::Time t;
    t.mode = rc::TimeMode::ratio; t.ratio = ratio; t.algorithm = a; t.akai = rc::AkaiParams { cycle, std::nullopt };
    return t;
}
rc::Time byTempo (double from, double to, rc::TimeAlgorithm a = rc::TimeAlgorithm::akaiClassic)
{
    auto t = byRatio (1, a);
    t.mode = rc::TimeMode::bpmSync; t.ratio.reset(); t.sourceBpm = from; t.targetBpm = to;
    return t;
}
rc::Time byFrames (std::int64_t frames)
{
    auto t = byRatio (1);
    t.mode = rc::TimeMode::fitFrames; t.ratio.reset(); t.targetFrames = frames;
    return t;
}

std::string hashOf (const Channels& c)
{
    std::string bytes;
    for (const auto& x : c)
        for (double v : x)
        {
            std::uint64_t u;
            std::memcpy (&u, &v, 8);
            for (int i = 0; i < 8; ++i) bytes += (char) (u >> (8 * i) & 255);
        }
    return sv::sha256Hex (bytes);
}

std::string codeOf (const SourcePcm& p, const rc::Recipe& r)
{
    const auto out = renderAudio (p, r);
    return out.ok() ? "ok" : out.error().code;
}

} // namespace

TEST_CASE ("akai A1: the length is round-half-even (frames x ratio), to the frame", "[editor][akai]")
{
    for (int rate : { 44100, 48000, 96000 })
        for (std::int64_t n : { (std::int64_t) 2, (std::int64_t) 3, (std::int64_t) 1001, (std::int64_t) 1002, (std::int64_t) 1003, (std::int64_t) rate / 10 + 1 })
        {
            const auto pcm = toPcm (integers (n, 1, 7), rate);
            auto r = recipeFor (pcm);
            for (const auto q : ratios)
                for (const auto a : algorithms)
                {
                    r.time = byRatio (q.value(), a, 400);
                    const auto want = exactLength (n, q.p, q.q);
                    INFO (rate << " Hz, " << n << " frames x " << q.p << "/" << q.q);
                    CHECK (outputFrames (r) == want);
                    if (want == 0) { CHECK (codeOf (pcm, r) == "empty_output"); continue; }
                    const auto out = renderAudio (pcm, r);
                    REQUIRE (out.ok());
                    CHECK (out->frames() == want);
                }
        }
}

TEST_CASE ("akai A3: Paula's Revenge's own output is reproduced within 1 LSB at 16 bits", "[editor][akai]")
{
    const auto bytes = svtest::editor::readText (svtest::editor::dataDir() / "akai_original.s16");
    const auto in = integers (400, 2, 67);
    std::size_t at = 0;
    int over = 0, worst = 0;
    for (const auto mode : modes)
        for (const auto q : ratios)
        {
            const auto out = stretch (in, mode, q.value(), 50, 44100);
            REQUIRE (out);
            for (std::size_t i = 0; i < (*out)[0].size(); ++i)
                for (std::size_t c = 0; c < 2; ++c, at += 2)
                {
                    REQUIRE (at + 2 <= bytes.size());
                    const int want = (std::int16_t) (std::uint16_t) ((unsigned char) bytes[at] | (unsigned char) bytes[at + 1] << 8);
                    const int got = (int) std::clamp (std::nearbyint ((*out)[c][i] * 32768.0), -32768.0, 32767.0);
                    worst = std::max (worst, std::abs (want - got));
                    over += std::abs (want - got) > 1 ? 1 : 0;
                }
        }
    CHECK (at == bytes.size());
    CHECK (over == 0);
    std::printf ("akai A3: %zu samples of the original at 16 bit: largest difference %d LSB\n", at / 2, worst);
}

TEST_CASE ("akai A5: cycles begin where the rule puts them; between joins no step is greater than the source's own", "[editor][akai]")
{
    for (int rate : { 44100, 48000, 96000 })
        for (const auto mode : modes)
            for (const auto q : ratios)
            {
                auto in = integers (rate / 5, 2, 11);
                for (auto& c : in) { double s = 0; for (auto& v : c) v = s = 0.95 * s + 0.05 * v; }      // a smooth noise
                std::vector<dsp::AkaiStretcher::Join> joins;
                const auto out = stretch (in, mode, q.value(), 400, rate, &joins);
                REQUIRE (out);
                const auto C = (std::int64_t) std::floor (400.0 * rate / 44100 + 0.5), R = mode == dsp::AkaiMode::revised ? C / 20 : 0;
                const auto fade = (std::int64_t) std::floor (mode == dsp::AkaiMode::classic ? C * 2.0 / 3.0 + 0.5 : mode == dsp::AkaiMode::revised ? C * 0.3 + 0.5 : 0);
                const auto n = (std::int64_t) (*out)[0].size();
                REQUIRE ((std::int64_t) joins.size() == (n + C - 1) / C);
                for (std::size_t k = 0; k < joins.size(); ++k)
                {
                    CHECK (joins[k].out == (std::int64_t) k * C);
                    // k C q / p, in whole numbers: the source position times p is a whole number of q-ths
                    const double off = (double) joins[k].source + joins[k].fraction - (double) ((std::int64_t) k * C * q.q) / (double) q.p;
                    CHECK (std::abs (off - std::nearbyint (off)) < 1e-9);
                    CHECK (std::abs (off) <= (double) R + 1e-9);
                }
                for (std::size_t c = 0; c < 2; ++c)
                {
                    double own = std::abs (in[c].back());                              // silence follows the source
                    for (std::size_t i = 1; i < in[c].size(); ++i) own = std::max (own, std::abs (in[c][i] - in[c][i - 1]));
                    double worst = 0;
                    for (std::int64_t i = 1; i < n; ++i)
                        if (i < C || i % C > fade) worst = std::max (worst, std::abs ((*out)[c][(std::size_t) i] - (*out)[c][(std::size_t) i - 1]));
                    CHECK (worst <= own + 1e-12);
                }
            }
}

TEST_CASE ("akai A7: the same input gives the same bytes, here and on every platform", "[editor][akai][golden][print-on-pass]")
{
    const auto path = svtest::editor::dataDir() / "akai_golden.json";
    sv::json::Value golden, record = sv::json::Value::object();
    if (std::filesystem::exists (path)) golden = svtest::editor::readJson (path);
    int identical = 0, cases = 0;
    std::cout << "\n| Classic Akai style, float64 output | SHA-256 | recording |\n|---|---|---|\n";
    auto check = [&] (const std::string& name, const std::string& hash)
    {
        const auto& want = golden[name];
        record.set (name, hash);
        const bool same = want.isString() && want.asString() == hash;
        std::cout << "| " << name << " | " << hash << " | " << (same ? "identical" : want.isString() ? "DIFFERS" : "NO RECORDING") << " |\n";
        ++cases;
        identical += same ? 1 : 0;
    };
    for (const auto mode : modes)
        for (int rate : { 44100, 48000, 96000 })
            for (const auto q : { ratios[0], ratios[2], ratios[4], ratios[6] })
            {
                const auto in = integers (20000, 2, 101);
                const auto a = stretch (in, mode, q.value(), 1000, rate), b = stretch (in, mode, q.value(), 1000, rate);
                REQUIRE (a);
                REQUIRE (a == b);
                check (std::string (dsp::akaiMethod (mode)) + " x" + std::to_string (q.p) + "/" + std::to_string (q.q) + " at " + std::to_string (rate), hashOf (*a));
            }
    // and as rendered, with the other stages
    const auto pcm = toPcm (integers (20000, 2, 101), 44100);
    svtest::TempDir tmp;
    for (const auto a : algorithms)
    {
        auto r = recipeFor (pcm);
        r.region = { 500, 19500, true, false };
        r.time = byTempo (136, 170, a);
        r.envelope.fadeOut = { 900, rc::Curve::equalPower, std::nullopt };
        r.level.normalise = { rc::NormaliseMode::peak, -0.3, std::nullopt };
        CancelToken never;
        const auto out = FileRenderer().render (MemoryPcmSource (pcm), r, {}, tmp.path, never);
        REQUIRE (out.ok());
        check ("render 136 to 170, " + std::string (rc::toString (a)) + ", 24 bit", out->outputSha256);
    }
    std::cout << identical << " of " << cases << " identical to the recording" << std::endl;
    if (const char* to = std::getenv ("SV_WRITE_GOLDEN_AKAI")) std::ofstream (to) << sv::json::write (record) << "\n";
    else CHECK (identical == cases);
}

// D-70, Review 10 decision 2 (L3): the two sounds for which the port and the original program chose different joins in D-69. Both are waves whose
// periods fit almost equally well: they are not exactly periodic (about 2 % of the frames differ from the first period, by up to 3e-13), so
// many places are candidates and the scores differ in the last digits only. A period repeated bit for bit gives true ties. The sounds are stored as
// they were measured (32-bit float); "repeated" is their first period, repeated bit for bit. The recording was made on Linux, x86-64, GCC 13.
// It is a file of its own: akai_golden.json is the required set and is not changed by it. L3 stays FAIL whatever this test says: it compares
// this program with itself on two platforms, not with the original.
TEST_CASE ("akai L3: the near-tie sounds, compared with the recording made on Linux", "[editor][akai][golden][print-on-pass]")
{
    const auto path = svtest::editor::dataDir() / "akai_near_ties_linux.json";
    sv::json::Value recording, record = sv::json::Value::object();
    if (std::filesystem::exists (path)) recording = svtest::editor::readJson (path);
    int same = 0, cases = 0;
    for (const auto& [period, ratio] : { std::pair { 100, 1.0375 }, std::pair { 45, 1.618 } })
        for (const bool repeated : { false, true })
        {
            const auto bytes = svtest::editor::readText (svtest::editor::dataDir() / ("akai_near_tie_" + std::to_string (period) + ".f32"));
            REQUIRE (bytes.size() == (std::size_t) (22050 / period * period) * 4);
            Channels in (1);
            for (std::size_t i = 0; i < bytes.size(); i += 4)
            {
                std::uint32_t u = 0;
                for (std::size_t b = 0; b < 4; ++b) u |= (std::uint32_t) (unsigned char) bytes[i + b] << (8 * b);
                float v;
                std::memcpy (&v, &u, 4);
                in[0].push_back ((double) v);
            }
            if (repeated) for (std::size_t i = (std::size_t) period; i < in[0].size(); ++i) in[0][i] = in[0][i - (std::size_t) period];
            constexpr std::int64_t C = 2000, R = 100, F = 600;
            std::vector<dsp::AkaiStretcher::Join> joins;
            const auto out = stretch (in, dsp::AkaiMode::revised, ratio, (int) C, 44100, &joins);
            REQUIRE (out);

            const auto& x = in[0];
            auto read = [&] (std::int64_t a, double f)
            {
                const auto n = (std::int64_t) x.size();
                return a < 0 || a >= n ? 0.0 : a + 1 >= n ? x[(std::size_t) a] : x[(std::size_t) a] + (x[(std::size_t) a + 1] - x[(std::size_t) a]) * f;
            };
            const std::string name = "revised/1, cycle 2000, x" + std::string (period == 100 ? "1.0375" : "1.618") + ", period " + std::to_string (period) + (repeated ? ", repeated bit for bit" : ", as measured in D-69");
            std::cout << "\n" << name << "\n| cycle | moved by | 1 - score | next best place | its score is lower by | places within 1e-9 |\n|---|---|---|---|---|---|\n";
            std::string moves;
            for (std::size_t k = 1; k < joins.size(); ++k)
            {
                const auto centre = (std::int64_t) std::floor ((double) joins[k].out / ratio);
                auto score = [&] (std::int64_t d)       // written again here from DSP-SPECIFICATIONS section 13, not taken from the product
                {
                    double xy = 0, xx = 0, yy = 0;
                    for (std::int64_t j = 0; j < F; j += 2)
                    {
                        const double a = read (joins[k - 1].source + C + j, joins[k - 1].fraction), b = read (centre + d + j, joins[k].fraction);
                        xy += a * b; xx += a * a; yy += b * b;
                    }
                    return xy / (std::sqrt (xx * yy) + 1e-12);
                };
                const auto chosen = joins[k].source - centre;
                const double own = score (chosen);
                std::int64_t rival = 0;
                double next = -2;
                int close = 0;
                for (std::int64_t d = -R; d <= R; ++d)
                {
                    if (centre + d < 0) continue;
                    const double s = score (d);
                    CHECK (s <= own);                   // the product's choice is the best, by this arithmetic too
                    close += own - s < 1e-9 ? 1 : 0;
                    if (d != chosen && s > next) { next = s; rival = d; }
                }
                char line[160];
                std::snprintf (line, sizeof line, "| %d | %d | %.17g | %d | %.3g | %d |\n", (int) k, (int) chosen, 1 - own, (int) rival, own - next, close);
                std::cout << line;
                moves += (k > 1 ? " " : "") + std::to_string (chosen);
            }
            auto compare = [&] (const std::string& what, const std::string& value)
            {
                const auto& want = recording[name + ": " + what];
                const bool equal = want.isString() && want.asString() == value;
                record.set (name + ": " + what, value);
                std::cout << what << ": " << value << " | " << (equal ? "EQUAL to Linux" : want.isString() ? "DIFFERS from Linux: " + want.asString() : "NO RECORDING") << "\n";
                ++cases;
                same += equal ? 1 : 0;
            };
            compare ("source SHA-256", hashOf (in));
            compare ("moved by", moves);
            compare ("output SHA-256", hashOf (*out));
        }
    std::cout << "near ties: " << same << " of " << cases << " equal to the recording made on Linux" << std::endl;
    if (const char* to = std::getenv ("SV_WRITE_AKAI_NEAR_TIES")) std::ofstream (to) << sv::json::write (record) << "\n";
    else CHECK (same == cases);
}

// D-71, Review 11 section 3: Repitch (stage 5a, r8brain) in front of tg.akai.revised/1, in one recipe, as a user would set it. Repitch changes the
// last digits of every frame, and near-ties turn on those. The sources are files or whole numbers, so they are the same everywhere. A file
// of its own again: akai_golden.json is not changed. The same question over many sounds and builds: AKAI-CHAIN-CRITERIA-1.md.
TEST_CASE ("akai chain: Repitch in front of Revised, compared with the recording made on Linux", "[editor][akai][golden][print-on-pass]")
{
    const auto path = svtest::editor::dataDir() / "akai_chain_linux.json";
    sv::json::Value recording, record = sv::json::Value::object();
    if (std::filesystem::exists (path)) recording = svtest::editor::readJson (path);
    struct Sound { std::string name; Channels audio; double ratio; int cycle; };
    std::vector<Sound> sounds;
    for (const auto& [period, ratio] : { std::pair { 100, 1.0375 }, std::pair { 45, 1.618 } })
    {
        const auto bytes = svtest::editor::readText (svtest::editor::dataDir() / ("akai_near_tie_" + std::to_string (period) + ".f32"));
        REQUIRE (bytes.size() == (std::size_t) (22050 / period * period) * 4);
        Channels x (1);
        for (std::size_t i = 0; i < bytes.size(); i += 4)
        {
            std::uint32_t u = 0;
            for (std::size_t b = 0; b < 4; ++b) u |= (std::uint32_t) (unsigned char) bytes[i + b] << (8 * b);
            float v;
            std::memcpy (&v, &u, 4);
            x[0].push_back ((double) v);
        }
        sounds.push_back ({ "near-tie " + std::to_string (period), x, ratio, 2000 });
        for (std::size_t i = (std::size_t) period; i < x[0].size(); ++i) x[0][i] = x[0][i - (std::size_t) period];
        sounds.push_back ({ "period " + std::to_string (period) + " repeated bit for bit", x, ratio, 2000 });
    }
    sounds.push_back ({ "noise, stereo", integers (20000, 2, 101), 1.25, 1000 });
    {
        const auto v = svtest::editor::integerSignal ("pulse", 20000, 2, 441);
        Channels x (2);
        for (std::size_t i = 0; i < v.size(); ++i) x[i % 2].push_back ((double) v[i] / 32768.0);
        sounds.push_back ({ "pulses, stereo", x, 0.8, 1000 });
    }
    int same = 0, cases = 0;
    for (const auto& sound : sounds)
        for (const auto& [semitones, cents] : { std::pair { 7, 0.0 }, std::pair { -5, 37.0 }, std::pair { 12, 0.0 }, std::pair { -12, 0.0 } })
        {
            const auto pcm = toPcm (sound.audio, 44100);
            auto r = recipeFor (pcm);
            r.pitch.transposeSemitones = semitones; r.pitch.fineCents = cents;
            const auto pitched = renderAudio (pcm, r);
            r.time = byRatio (sound.ratio, rc::TimeAlgorithm::akaiRevised, sound.cycle);
            const auto out = renderAudio (pcm, r);
            REQUIRE (pitched.ok());
            REQUIRE (out.ok());
            std::vector<dsp::AkaiStretcher::Join> joins;
            const auto byHand = stretch (pitched->channels, dsp::AkaiMode::revised, sound.ratio, sound.cycle, 44100, &joins);
            REQUIRE (byHand);
            // the renderer rounds the length once, from the region; by hand it is rounded twice, so one frame can be missing or over
            const auto both = (std::size_t) std::min<std::int64_t> (out->frames(), (std::int64_t) (*byHand)[0].size());
            CHECK (std::abs (out->frames() - (std::int64_t) (*byHand)[0].size()) <= 1);
            bool equal = true;
            for (std::size_t c = 0; c < sound.audio.size(); ++c) equal = equal && std::equal (out->channels[c].begin(), out->channels[c].begin() + (std::ptrdiff_t) both, (*byHand)[c].begin());
            CHECK (equal);                                       // so these are the joins of the render
            std::string moves;
            for (std::size_t k = 1; k < joins.size(); ++k) moves += (k > 1 ? " " : "") + std::to_string (joins[k].source - (std::int64_t) std::floor ((double) joins[k].out / sound.ratio));
            const std::string name = sound.name + ", " + std::to_string (semitones) + " semitones " + std::to_string ((int) cents) + " cents: ";
            for (const auto& [what, value] : { std::pair<std::string, std::string> { "after Repitch, SHA-256", hashOf (pitched->channels) }, { "moved by", moves }, { "output SHA-256", hashOf (out->channels) } })
            {
                const auto& want = recording[name + what];
                const bool match = want.isString() && want.asString() == value;
                record.set (name + what, value);
                std::cout << name << what << ": " << value << " | " << (match ? "EQUAL to Linux" : want.isString() ? "DIFFERS from Linux: " + want.asString() : "NO RECORDING") << "\n";
                ++cases;
                same += match ? 1 : 0;
            }
        }
    std::cout << "Repitch and Revised: " << same << " of " << cases << " equal to the recording made on Linux" << std::endl;
    if (const char* to = std::getenv ("SV_WRITE_AKAI_CHAIN")) std::ofstream (to) << sv::json::write (record) << "\n";
    else CHECK (same == cases);
}

TEST_CASE ("akai A8: channels share their joins; equal channels stay equal, bit for bit", "[editor][akai]")
{
    for (int rate : { 44100, 48000, 96000 })
        for (const auto mode : modes)
            for (const auto q : ratios)
            {
                const auto in = integers (rate / 10, 2, 21);
                const auto alone = stretch ({ in[0] }, mode, q.value(), 1000, rate), twice = stretch ({ in[0], in[0] }, mode, q.value(), 1000, rate);
                REQUIRE (twice);
                CHECK ((*twice)[0] == (*twice)[1]);
                CHECK ((*twice)[0] == (*alone)[0]);
                std::vector<dsp::AkaiStretcher::Join> ja, jb;
                const auto a = stretch (in, mode, q.value(), 1000, rate, &ja), b = stretch ({ in[1], in[0] }, mode, q.value(), 1000, rate, &jb);
                CHECK (((*a)[0] == (*b)[1] && (*a)[1] == (*b)[0]));
                for (std::size_t i = 0; i < ja.size(); ++i) REQUIRE ((ja[i].source == jb[i].source && ja[i].fraction == jb[i].fraction));
            }
}

TEST_CASE ("akai V4: short, silent, loud and tiny sounds, every cycle length: finite, no denormals, nothing left out", "[editor][akai]")
{
    for (const auto mode : modes)
        for (int cycle : { 20, 100, 2000 })
            for (std::int64_t n : { 1, 2, 3, 19, 20, 21, 99, 100, 101, 1999, 2000, 2001, 4001 })
                for (const auto q : ratios)
                    for (double scale : { 0.0, 1.0, (double) FLT_TRUE_MIN * 32768 })
                    {
                        auto in = integers (n, 2, 5);
                        for (auto& c : in) for (auto& v : c) v = (double) (float) (v * scale);
                        const auto out = stretch (in, mode, q.value(), cycle, 44100);
                        REQUIRE (out);
                        bool sound = true;
                        double top = 0;
                        for (const auto& c : in) for (double v : c) top = std::max (top, std::abs (v));
                        for (const auto& c : *out) for (double v : c) sound = sound && std::abs (v) <= top * (1 + 1e-12) && std::fpclassify (v) != FP_SUBNORMAL;
                        INFO (dsp::akaiMethod (mode) << " cycle " << cycle << ", " << n << " frames x " << q.value() << ", scale " << scale);
                        CHECK (sound);
                    }
    // refused, not guessed
    const auto in = integers (100, 1, 5);
    for (double ratio : { 0.2499, 4.0001, 0.0, -1.0, std::numeric_limits<double>::quiet_NaN() }) CHECK_FALSE (stretch (in, modes[0], std::isnan (ratio) ? ratio : ratio, 100, 44100));
    for (int cycle : { 19, 2001, 0, -5 }) CHECK_FALSE (stretch (in, modes[0], 2.0, cycle, 44100));
    CHECK_FALSE (stretch (in, modes[0], 2.0, 100, 0));
}

TEST_CASE ("stage 5b: lengths by ratio, tempo and frames, with a repitch before it (doc 09 section 3)", "[editor][akai][render]")
{
    const auto pcm = toPcm (integers (155647, 1, 3), 44100);
    auto r = recipeFor (pcm);
    CHECK (timeRatio (r) == 1.0);
    r.time = byTempo (136, 170);
    CHECK (outputFrames (r) == exactLength (155647, 136, 170));
    CHECK (timeRatio (r) == 0.8);
    for (int st : { -5, 3, 12 })
    {
        r.pitch.transposeSemitones = st;                       // repitched, it still lands on the target tempo
        INFO (st << " st");
        CHECK (outputFrames (r) == exactLength (155647, 136, 170));
        const auto out = renderAudio (pcm, r);
        REQUIRE (out.ok());
        CHECK (out->frames() == outputFrames (r));
        CHECK (out->methods == std::vector<std::string> { "r8brain.24/7.7", "tg.akai.classic/1" });
        CHECK (recipeMetadata (r, 48).rootMidi == (std::uint32_t) (48 + st));      // the root moves with the pitch, not with the time
    }
    r.pitch.transposeSemitones = -12;
    r.time = byRatio (0.5);
    CHECK (outputFrames (r) == 155647);
    CHECK (timelineRatio (r) == 1.0);
    r.time = byFrames (100001);
    CHECK (outputFrames (r) == 100001);
    CHECK (renderAudio (pcm, r)->frames() == 100001);
}

TEST_CASE ("stage 5b: it stands after the crop, the reverse and the repitch and before the effects; loops, fades and gain follow it", "[editor][akai][render]")
{
    const auto in = integers (30000, 2, 9);
    const auto pcm = toPcm (in, 48000);
    for (std::size_t m = 0; m < 3; ++m)
    {
        auto r = recipeFor (pcm);
        r.region = { 1000, 26000, true, false };
        r.time = byRatio (1.25, algorithms[m], 700);
        Channels part;
        for (const auto& c : in) { part.emplace_back (c.begin() + 1000, c.begin() + 26000); std::reverse (part.back().begin(), part.back().end()); }
        const auto want = stretch (part, modes[m], 1.25, 700, 48000);
        const auto got = renderAudio (pcm, r);
        REQUIRE (got.ok());
        CHECK (got->channels == *want);                        // the stretch itself, and nothing else
        CHECK (got->sampleRate == 48000);
        r.loop = { true, 6000, 16000, rc::LoopMode::forward, 0, std::nullopt };
        r.envelope.fadeIn = { 31250, rc::Curve::linear, std::nullopt };      // as long as the output, longer than the region
        r.level.gainDb = -6;
        const auto all = renderAudio (pcm, r);
        REQUIRE (all.ok());
        CHECK (all->loop == std::make_pair<std::int64_t, std::int64_t> (12500, 25000));
        CHECK (recipeMetadata (r).loop == all->loop);
        const double g = std::pow (10.0, -6 / 20.0);
        for (std::int64_t i : { 0, 777, 15625, 31249 })
            CHECK (std::abs (all->channels[0][(std::size_t) i] - (*want)[0][(std::size_t) i] * g * (double) i / 31250) < 1e-14);
        ++r.envelope.fadeIn.frames;
        CHECK (codeOf (pcm, r) == "fade_too_long");
    }
    // a loop's cross-fade has the loop's own scale
    auto r = recipeFor (pcm);
    r.time = byRatio (2.0);
    r.loop = { true, 6000, 16000, rc::LoopMode::forward, 5000, rc::Curve::linear };
    CHECK (codeOf (pcm, r) == "ok");
    CHECK (sourceToOutputBoundary (r, 6000) == 12000);
    CHECK (outputToSourceBoundary (r, 12000) == 6000);
    CHECK (outputToSourceBoundary (r, 60000) == 30000);
    CHECK_FALSE (outputToSourceBoundary (r, 60001).has_value());
}

TEST_CASE ("stage 5b: a ratio of exactly 1 changes no bit; every recipe without a stretch renders as before", "[editor][akai][render]")
{
    const auto pcm = toPcm (integers (5000, 2, 9), 44100);
    const auto plain = renderAudio (pcm, recipeFor (pcm));
    for (const auto a : algorithms)
        for (const auto& t : { byRatio (1, a), byTempo (174, 174, a), byFrames (5000) })
        {
            auto r = recipeFor (pcm);
            r.time = t;
            const auto out = renderAudio (pcm, r);
            REQUIRE (out.ok());
            CHECK (out->channels == plain->channels);
            CHECK (out->methods == plain->methods);
        }
}

TEST_CASE ("stage 5b: what is not the Classic Akai style is refused, with the reason", "[editor][akai][render]")
{
    const auto pcm = toPcm (integers (5000, 2, 9), 44100);
    auto with = [&] (rc::Time t) { auto r = recipeFor (pcm); r.time = std::move (t); return codeOf (pcm, r); };
    CHECK (with (byRatio (2)) == "ok");
    CHECK (with (byRatio (2, rc::TimeAlgorithm::transparent)) == "unsupported_stage");
    CHECK (with (byRatio (1, rc::TimeAlgorithm::transparent)) == "unsupported_stage");
    CHECK (with (byRatio (2, rc::TimeAlgorithm::akaizer)) == "unsupported_stage");
    { auto t = byRatio (2); t.algorithm.reset(); CHECK (with (t) == "unsupported_stage"); }
    { auto t = byRatio (2); t.akai.reset(); CHECK (with (t) == "akai_cycle_missing"); }
    { auto t = byRatio (2); t.akai->cycleFreq = 40; CHECK (with (t) == "unsupported_stage"); }
    { auto t = byRatio (2); t.akai->cycleFreq = 0; CHECK (with (t) == "ok"); }
    CHECK (with (byRatio (0.25)) == "ok");
    CHECK (with (byRatio (4)) == "ok");
    CHECK (with (byRatio (0.249)) == "time_ratio_out_of_range");
    CHECK (with (byRatio (4.01)) == "time_ratio_out_of_range");
    CHECK (with (byTempo (60, 300)) == "time_ratio_out_of_range");
    CHECK (with (byFrames (20001)) == "time_ratio_out_of_range");
    // cancelled between two cycles
    auto r = recipeFor (pcm);
    r.time = byRatio (4, rc::TimeAlgorithm::akaiClassic, 20);
    int polls = 0;
    struct Counting { int* n; } counting { &polls };
    const CancelCheck later { &counting, [] (const void* p) { return ++*static_cast<const Counting*> (p)->n > 40; } };
    CHECK (renderAudio (pcm, r, {}, later).error().code == "cancelled");
    CHECK (polls < 60);
}

TEST_CASE ("stage 5b: slices of a stretched sound are stretched as the whole is", "[editor][akai]")
{
    const auto pcm = std::make_shared<SourcePcm> (toPcm (integers (40000, 1, 9), 44100));
    for (const auto& t : { byTempo (136, 170), byRatio (0.8), byFrames (32000) })
    {
        auto r = recipeFor (*pcm);
        r.time = t;
        sv::editor::EditSession s (r, pcm);
        REQUIRE (s.replaceSlices ({ 10000, 25000 }).ok());
        const auto parts = s.sliceRecipes();
        REQUIRE (parts.size() == 3);
        CHECK (outputFrames (parts[0]) == 8000);
        CHECK (outputFrames (parts[1]) == 12000);
        CHECK (outputFrames (parts[2]) == 12000);
        for (const auto& p : parts) CHECK (checkRenderable (p).empty());
    }
}

namespace {
sv::editor::Command cmd (std::string name, std::int64_t a = 0, std::string text = {}, bool continues = false) { return { std::move (name), a, 0, std::move (text), {}, continues }; }
sv::editor::Command set (std::string text, bool continues = false) { return cmd ("time-set", 0, std::move (text), continues); }
} // namespace

TEST_CASE ("the editor sets the Classic Akai style: by tempo, by length, mode and cycle; each is one undo step", "[editor][akai][controller]")
{
    using sv::editor::Applied;
    const auto pcm = std::make_shared<SourcePcm> (toPcm (integers (136000, 2, 9), 44100));
    sv::editor::EditorController c (recipeFor (*pcm), pcm);
    const auto first = rc::canonicalJson (c.recipe());
    CHECK (c.apply (set ("to 170")).kind == Applied::Kind::refused);                // not on yet
    for (int other : { 0, 1, 2, 4 }) CHECK (c.apply (cmd ("time-mode", other)).kind == Applied::Kind::refused);
    CHECK (c.apply (cmd ("time-mode", 5)).kind == Applied::Kind::view);
    CHECK (c.session().undoDepth() == 0);

    // switched on without a known tempo: ratio 1, nothing is heard to change
    REQUIRE (c.apply (cmd ("time-mode", 3)).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time == byRatio (1));
    auto v = c.view();
    CHECK ((v.timeMode == 3 && v.timeUnavailable.empty() && v.refusals.empty() && v.tempoFrom == 0 && v.tempoTo == 0 && v.timeRatio == 1 && v.akaiCycle == 1000));
    CHECK (c.apply (cmd ("time-mode", 3)).kind == Applied::Kind::view);
    const auto why = c.apply (set ("to 170"));
    CHECK (why.kind == Applied::Kind::refused);
    CHECK (why.errors.at (0).find ("tempo the sound has now") != std::string::npos);
    // the sound's tempo named: no change of length, but the other box knows its tempo
    REQUIRE (c.apply (set ("from 136")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time.mode == rc::TimeMode::ratio);
    CHECK (c.view().tempoTo == 136);
    CHECK (c.view().sourceBpm == 136);
    REQUIRE (c.apply (set ("to 170")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time == byTempo (136, 170));
    v = c.view();
    CHECK ((v.timeRatio == 0.8 && v.outputFrames == 108800 && v.tempoFrom == 136 && v.tempoTo == 170));
    CHECK (std::abs (v.secondsBefore - 136000 / 44100.0) < 1e-12);
    CHECK (std::abs (v.secondsAfter - 108800 / 44100.0) < 1e-12);
    CHECK (v.history.back().first == "Tempo to 170.0 BPM");
    // a pitch keeps the tempo: the length stays, the stretch makes up for the speed
    REQUIRE (c.apply (cmd ("pitch", 12)).kind == Applied::Kind::recipe);
    CHECK (c.view().outputFrames == 108800);
    CHECK (std::abs (c.view().timeRatio - 1.6) < 1e-12);
    c.session().undo();
    REQUIRE (c.apply (set ("mode 1")).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (set ("cycle 640")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time.algorithm == rc::TimeAlgorithm::akaiRevised);
    CHECK (c.view().akaiMode == 1);
    CHECK (c.view().akaiCycle == 640);
    // what the window plays is what the render gives
    CHECK (c.renderForAudition()->channels == renderAudio (*pcm, c.recipe())->channels);
    CHECK (c.renderForAudition()->methods == std::vector<std::string> { "tg.akai.revised/1" });

    const auto clip = sv::editor::EditorDocument::processedClip (pcm, c.recipe(), 44100, 1);
    REQUIRE (clip.ok());
    const auto rendered = renderAudio (*pcm, c.recipe());
    bool same = (*clip)->samples.size() == 2 * rendered->channels[0].size();
    for (std::size_t i = 0; same && i < (*clip)->samples.size(); ++i) same = (*clip)->samples[i] == (float) rendered->channels[i % 2][i / 2];
    CHECK (same);

    // refused, with the reason, and nothing changed
    const auto kept = c.session().recipeHash();
    for (const char* bad : { "to 20", "to 1000", "from 10", "ratio 5", "ratio 0.2", "ratio 0", "cycle 19", "cycle 2001", "cycle 100.5", "mode 3", "mode -1", "to", "to fast", "speed 2", "" })
    {
        INFO (bad);
        const auto a = c.apply (set (bad));
        CHECK (a.kind == Applied::Kind::refused);
        CHECK_FALSE (a.errors.empty());
        CHECK (c.session().recipeHash() == kept);
    }
    // off and on again gives it back as it was; the switch and the mode do the same
    REQUIRE (c.apply (cmd ("stage", 0, "5b")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time == rc::Time {});
    CHECK (c.view().timeMode == 5);
    REQUIRE (c.apply (cmd ("stage", 1, "5b")).kind == Applied::Kind::recipe);
    CHECK (c.session().recipeHash() == kept);
    REQUIRE (c.apply (cmd ("time-mode", 5)).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (cmd ("time-mode", 3)).kind == Applied::Kind::recipe);
    CHECK (c.session().recipeHash() == kept);

    // a drag is one step, and one Undo takes all of it back
    const auto depth = c.session().undoDepth();
    REQUIRE (c.apply (set ("ratio 1.1")).kind == Applied::Kind::recipe);
    for (const char* step : { "ratio 1.4", "ratio 1.9", "ratio 1.5" }) REQUIRE (c.apply (set (step, true)).kind == Applied::Kind::recipe);
    CHECK (c.session().undoDepth() == depth + 1);
    CHECK (c.recipe().time.ratio == 1.5);
    CHECK_FALSE (c.recipe().time.targetBpm.has_value());
    REQUIRE (c.apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (c.session().recipeHash() == kept);
    REQUIRE (c.apply (cmd ("redo")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time.ratio == 1.5);

    // fades too long for the shorter sound are shortened in the same step (D-59)
    REQUIRE (c.apply (cmd ("fade-out", 204000)).kind == Applied::Kind::recipe);
    REQUIRE (c.apply (set ("ratio 0.5")).kind == Applied::Kind::recipe);
    CHECK (c.recipe().envelope.fadeOut.frames == 68000);
    CHECK (c.view().refusals.empty());

    // written and read again, it is the same recipe, and it is recipe 1.0
    const auto text = rc::canonicalJson (c.recipe());
    const auto again = rc::parse (text);
    REQUIRE (again.ok());
    CHECK (rc::canonicalJson (*again.recipe) == text);
    CHECK (again.recipe->schemaVersion == "1.0.0");
    // a saved version opened: the stretch comes with it, and what was switched off before is forgotten
    REQUIRE (c.apply (cmd ("history", 0)).kind == Applied::Kind::recipe);
    CHECK (rc::canonicalJson (c.recipe()) == first);
    REQUIRE (c.openRecipe (*again.recipe, "Open Version").kind == Applied::Kind::recipe);
    CHECK (rc::canonicalJson (c.recipe()) == text);
}

TEST_CASE ("the editor switches the stretch on at the tempo the library knows, and takes over the tempos of a stretch it does not have", "[editor][akai][controller]")
{
    using sv::editor::Applied;
    const auto pcm = std::make_shared<SourcePcm> (toPcm (integers (60000, 1, 9), 44100));
    {
        sv::editor::EditorController c (recipeFor (*pcm), pcm);
        c.setSourceTempo (174.0);
        REQUIRE (c.apply (cmd ("pitch", -12)).kind == Applied::Kind::recipe);
        REQUIRE (c.apply (cmd ("stage", 1, "5b")).kind == Applied::Kind::recipe);
        CHECK (c.recipe().time == byTempo (174, 87));                                // as it is heard, an octave down
        CHECK (c.view().timeRatio == 1);
        CHECK (c.renderForAudition()->frames() == 120000);
    }
    auto r = recipeFor (*pcm);
    r.time = byTempo (170, 174, rc::TimeAlgorithm::transparent);
    r.time.akai.reset();
    sv::editor::EditorController c (r, pcm);
    CHECK (c.view().refusals.size() == 1);
    CHECK_FALSE (c.view().timeUnavailable.empty());
    REQUIRE (c.apply (cmd ("time-mode", 3)).kind == Applied::Kind::recipe);
    CHECK (c.recipe().time == byTempo (170, 174));
    CHECK (c.view().refusals.empty());
    CHECK (c.view().timeUnavailable.empty());
    // the akaizer stretch is shown, refused, and can be switched off
    auto z = recipeFor (*pcm);
    z.time = byRatio (2, rc::TimeAlgorithm::akaizer);
    sv::editor::EditorController d (z, pcm);
    CHECK (d.view().timeMode == 3);
    CHECK_FALSE (d.view().timeUnavailable.empty());
    CHECK (d.apply (set ("ratio 1")).kind == Applied::Kind::refused);
    REQUIRE (d.apply (cmd ("time-mode", 5)).kind == Applied::Kind::recipe);
    CHECK (d.recipe().time == rc::Time {});
}
