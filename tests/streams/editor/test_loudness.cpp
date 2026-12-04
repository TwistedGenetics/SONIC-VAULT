// Loudness normalisation, tg.loudness/1 (DSP-SPECIFICATIONS.md §4, proposed; seventh increment): the
// renderer's own BS.1770-4 meter (sv::dsp::integratedLoudness, DetMath arithmetic) against the
// standard's published 48 kHz coefficients, BS.1770's calibration and EBU Tech 3341's minimum-requirement
// signals 1-5; stage 10's gain, ceiling and refusals. Targets (La)-(Lh) were committed before this test
// (89aab3f). With SV_LOUDNESS_DUMP=<dir> the signals and values are written for the independent NumPy
// meter (tools/check_loudness.py), which is the reference; libebur128 (the product's analysis meter) is
// printed for information only.
#include "EditorTestSupport.h"
#include "sv/dsp/Loudness.h"
#include "sv/dsp/TruePeak.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ebur128.h>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

using namespace sv::render;
namespace rc = sv::recipe;

namespace {

constexpr double pi = 3.14159265358979323846;

std::vector<double> sine (int rate, double hz, double dbfs, double seconds)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<double> x (n);
    const double a = std::pow (10.0, dbfs / 20.0);
    for (std::size_t i = 0; i < n; ++i) x[i] = a * std::sin (2 * pi * hz * (double) i / rate);
    return x;
}

std::vector<std::vector<double>> stereoSequence (int rate, const std::vector<std::pair<double, double>>& parts)
{
    std::vector<double> x;
    for (const auto& [level, seconds] : parts)
    {
        const auto s = sine (rate, 1000.0, level, seconds);
        x.insert (x.end(), s.begin(), s.end());
    }
    return { x, x };
}

double ebur128Integrated (const std::vector<std::vector<double>>& ch, int rate)
{
    ebur128_state* st = ebur128_init ((unsigned) ch.size(), (unsigned long) rate, EBUR128_MODE_I);
    std::vector<double> interleaved;
    for (std::size_t i = 0; i < ch[0].size(); ++i) for (const auto& c : ch) interleaved.push_back (c[i]);
    ebur128_add_frames_double (st, interleaved.data(), ch[0].size());
    double l = 0;
    ebur128_loudness_global (st, &l);
    ebur128_destroy (&st);
    return l;
}

// SV_LOUDNESS_DUMP: <name>.f64 (interleaved) and a row name, rate, channels, value ('-' for none)
void dump (const std::string& name, int rate, const std::vector<std::vector<double>>& ch, const std::optional<double>& value)
{
    const char* dir = std::getenv ("SV_LOUDNESS_DUMP");
    if (! dir) return;
    std::vector<double> interleaved;
    for (std::size_t i = 0; i < ch[0].size(); ++i) for (const auto& c : ch) interleaved.push_back (c[i]);
    std::ofstream (std::string (dir) + "/" + name + ".f64", std::ios::binary).write ((const char*) interleaved.data(), (std::streamsize) (interleaved.size() * sizeof (double)));
    std::ofstream out (std::string (dir) + "/loudness.tsv", std::ios::app);
    out << std::setprecision (17) << name << "\t" << rate << "\t" << ch.size() << "\t";
    if (value) out << *value; else out << "-";
    out << "\n";
}

SourcePcm toPcm (const std::vector<std::vector<double>>& ch, int rate)
{
    SourcePcm p;
    p.sampleRate = rate;
    for (const auto& c : ch) p.channels.emplace_back (c.begin(), c.end());
    return p;
}

rc::Recipe loudnessRecipe (const SourcePcm& p, double target, std::optional<double> ceiling = std::nullopt)
{
    auto r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
    r.level.normalise = { rc::NormaliseMode::loudness, target, ceiling };
    return r;
}

std::vector<std::vector<double>> asDouble (const SourcePcm& p)
{
    std::vector<std::vector<double>> out;
    for (const auto& c : p.channels) out.emplace_back (c.begin(), c.end());
    return out;
}

} // namespace

TEST_CASE ("loudness meter tg.loudness/1: published coefficients, calibration and EBU Tech 3341 signals (DSP-SPECIFICATIONS 4 La Lb Lc)", "[editor][dsp][loudness]")
{
    // (La) BS.1770-4's published 48 kHz coefficients
    const auto k = sv::dsp::kWeighting (48000.0);
    const double published[] = { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585, -1.99004745483398, 0.99007225036621 };
    const double got[] = { k.shelf.b0, k.shelf.b1, k.shelf.b2, k.shelf.a1, k.shelf.a2, k.highPass.a1, k.highPass.a2 };
    double worst = 0;
    for (int i = 0; i < 7; ++i) worst = std::max (worst, std::abs (got[i] - published[i]));
    CHECK (worst <= 1e-12);
    CHECK ((k.highPass.b0 == 1.0 && k.highPass.b1 == -2.0 && k.highPass.b2 == 1.0));

    std::ostringstream table;
    table << std::setprecision (6) << "48 kHz coefficients: largest difference from BS.1770-4 " << worst << "\n";
    for (int rate : { 48000, 44100 })
    {
        // (Lc) calibration: a 997 Hz 0 dBFS sine in one channel reads -3.01 LKFS
        const auto cal = sine (rate, 997.0, 0.0, 10.0);
        const auto mono = sv::dsp::integratedLoudness ({ cal }, rate);
        const auto left = sv::dsp::integratedLoudness ({ cal, std::vector<double> (cal.size(), 0.0) }, rate);
        REQUIRE ((mono && left));
        CHECK (std::abs (*mono + 3.01) <= 0.01);
        CHECK (std::abs (*left + 3.01) <= 0.01);
        table << rate << " Hz: 997 Hz 0 dBFS, mono " << *mono << ", left of stereo " << *left << " LKFS (libebur128 " << ebur128Integrated ({ cal }, rate) << ")\n";
        dump ("cal_mono_" + std::to_string (rate), rate, { cal }, mono);

        // (Lb) EBU Tech 3341 minimum-requirement signals 1-5
        struct Ebu { std::string name; std::vector<std::pair<double, double>> parts; double expected; };
        const std::vector<Ebu> tests = {
            { "ebu3341_1", { { -23.0, 20 } }, -23.0 },
            { "ebu3341_2", { { -33.0, 20 } }, -33.0 },
            { "ebu3341_3", { { -36.0, 10 }, { -23.0, 60 }, { -36.0, 10 } }, -23.0 },
            { "ebu3341_4", { { -72.0, 10 }, { -36.0, 10 }, { -23.0, 60 }, { -36.0, 10 }, { -72.0, 10 } }, -23.0 },
            { "ebu3341_5", { { -26.0, 20 }, { -20.0, 20.1 }, { -26.0, 20 } }, -23.0 },
        };
        for (const auto& t : tests)
        {
            const auto ch = stereoSequence (rate, t.parts);
            const auto l = sv::dsp::integratedLoudness (ch, rate);
            INFO (t.name << " at " << rate);
            REQUIRE (l.has_value());
            CHECK (std::abs (*l - t.expected) <= 0.1);
            table << rate << " Hz " << t.name << ": " << *l << " LUFS (expected " << t.expected << " +/- 0.1; libebur128 " << ebur128Integrated (ch, rate) << ")\n";
            if (t.name == "ebu3341_1" || t.name == "ebu3341_5") dump (t.name + "_" + std::to_string (rate), rate, ch, l);
        }
    }
    // (Ld) material for the NumPy comparison: noise and tones at 44.1, 48 and 96 kHz
    std::mt19937 g (3);
    std::normal_distribution<double> nd (0.0, 0.05);
    for (int rate : { 44100, 48000, 96000 })
    {
        std::vector<double> a ((std::size_t) (5 * rate)), b ((std::size_t) (5 * rate));
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            const double t = (double) i / rate;
            a[i] = nd (g) * (0.5 + 0.5 * std::sin (2 * pi * 0.7 * t)) + 0.2 * std::sin (2 * pi * 110.0 * t);
            b[i] = nd (g) * 0.3 + 0.1 * std::sin (2 * pi * 5000.0 * t);
        }
        const auto l = sv::dsp::integratedLoudness ({ a, b }, rate);
        REQUIRE (l.has_value());
        table << rate << " Hz noise and tones: " << *l << " LUFS (libebur128 " << ebur128Integrated ({ a, b }, rate) << ")\n";
        dump ("mix_" + std::to_string (rate), rate, { a, b }, l);
    }
    WARN (table.str());
}

TEST_CASE ("loudness normalisation: target, ceiling, silence and refusals (DSP-SPECIFICATIONS 4 Le Lf Lg Lh)", "[editor][render][loudness]")
{
    RenderOptions proposed;
    proposed.enableProposedMethods = true;
    std::mt19937 g (11);
    std::normal_distribution<double> nd (0.0, 0.1);
    const int rate = 48000;
    std::vector<double> l ((std::size_t) (4 * rate)), r ((std::size_t) (4 * rate));
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        const double t = (double) i / rate;
        l[i] = nd (g) * std::exp (-std::fmod (t, 0.5) * 6.0) + 0.05 * std::sin (2 * pi * 220.0 * t);
        r[i] = nd (g) * std::exp (-std::fmod (t + 0.25, 0.5) * 6.0) + 0.05 * std::sin (2 * pi * 330.0 * t);
    }
    const auto pcm = toPcm ({ l, r }, rate);
    const auto before = sv::dsp::integratedLoudness (asDouble (pcm), rate);
    REQUIRE (before.has_value());

    // (Le) normalised to -23 LUFS: the output reads -23 (NumPy in tools/check_loudness.py, the meter here)
    const auto out = renderAudio (pcm, loudnessRecipe (pcm, -23.0), proposed);
    REQUIRE (out.ok());
    REQUIRE (out->loudnessBeforeLufs.has_value());
    CHECK (*out->loudnessBeforeLufs == *before);
    CHECK_FALSE (out->loudnessCeilingApplied);
    const auto after = sv::dsp::integratedLoudness (out->channels, rate);
    REQUIRE (after.has_value());
    CHECK (std::abs (*after + 23.0) <= 1e-6);
    CHECK (std::find (out->methods.begin(), out->methods.end(), std::string ("tg.loudness/1")) != out->methods.end());
    dump ("normalised_m23", rate, out->channels, after);

    // (Lf) a target the true-peak ceiling does not allow: the true peak equals the ceiling, quieter than T
    const auto loud = renderAudio (pcm, loudnessRecipe (pcm, -6.0, -1.0), proposed);
    REQUIRE (loud.ok());
    CHECK (loud->loudnessCeilingApplied);
    CHECK (std::abs (loud->truePeak - std::pow (10.0, -1.0 / 20.0)) <= 1e-12);
    const auto loudAfter = sv::dsp::integratedLoudness (loud->channels, rate);
    REQUIRE (loudAfter.has_value());
    CHECK (*loudAfter < -6.0);
    dump ("ceiling_m6_m1", rate, loud->channels, loudAfter);
    // a ceiling that does not bind changes nothing
    const auto relaxed = renderAudio (pcm, loudnessRecipe (pcm, -23.0, -1.0), proposed);
    REQUIRE (relaxed.ok());
    CHECK_FALSE (relaxed->loudnessCeilingApplied);
    CHECK (relaxed->channels == out->channels);

    // (Lh) silence: no block passes -70 LKFS, nothing changes
    const auto silent = toPcm ({ std::vector<double> ((std::size_t) rate, 0.0) }, rate);
    const auto quiet = renderAudio (silent, loudnessRecipe (silent, -23.0), proposed);
    REQUIRE (quiet.ok());
    CHECK_FALSE (quiet->loudnessBeforeLufs.has_value());
    CHECK (quiet->normaliseGain == 1.0);
    CHECK (std::all_of (quiet->channels[0].begin(), quiet->channels[0].end(), [] (double v) { return v == 0.0; }));

    // (Lg) refusals, the same from render() and keyFor(): too short; default path; target missing
    FileRenderer fp ({}, proposed), fd;
    svtest::TempDir tmp;
    sv::contracts::CancelToken cancel;
    const auto shortPcm = toPcm ({ std::vector<double> (19199, 0.1) }, rate);   // one frame short of a 400 ms block
    const MemoryPcmSource shortSrc (shortPcm), src (pcm);
    auto same = [&] (FileRenderer& f, const sv::contracts::PcmSource& s, const rc::Recipe& rec, const std::string& code)
    {
        const auto key = f.keyFor (s.info(), rec, {});
        const auto res = f.render (s, rec, {}, tmp.path, cancel);
        REQUIRE_FALSE (key.ok());
        REQUIRE_FALSE (res.ok());
        CHECK (key.error().code == code);
        CHECK (res.error().code == code);
        CHECK (key.error().message == res.error().message);
    };
    same (fp, shortSrc, loudnessRecipe (shortPcm, -23.0), "loudness_too_short");
    same (fd, src, loudnessRecipe (pcm, -23.0), "unsupported_stage");
    auto noTarget = loudnessRecipe (pcm, -23.0);
    noTarget.level.normalise.target.reset();
    same (fp, src, noTarget, "normalise_target_missing");
    // exactly one block long is accepted, and keyFor gives render()'s key
    const auto onePcm = toPcm ({ std::vector<double> (19200, 0.1) }, rate);
    const MemoryPcmSource oneSrc (onePcm);
    const auto oneRecipe = loudnessRecipe (onePcm, -23.0);
    const auto oneKey = fp.keyFor (oneSrc.info(), oneRecipe, {});
    const auto oneRes = fp.render (oneSrc, oneRecipe, {}, tmp.path, cancel);
    REQUIRE ((oneKey.ok() && oneRes.ok()));
    CHECK (*oneKey == oneRes->key);
}
