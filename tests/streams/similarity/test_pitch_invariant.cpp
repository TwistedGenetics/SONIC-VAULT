// Pitch-invariant summary port (Stream E): parity with the Python reference
// (fixtures/pitch_invariant_parity.json, pitch_invariant.summary_from_audio) on analytic signals generated
// identically in both languages (Support.h synth()), read through contract C1 (MemoryPcmSource).
//
// Stated tolerances (RESULTS.md section 4.2, committed before the first run; the signals are regenerated
// here, so a float32 input sample may differ from Python's in its last bit):
// - analysis-signal length, envelope frame count, onset frame and end frame: identical;
// - sampled analysis-signal values, the 128 spectral values, the 32 envelope values and the 160 vector
//   components: within 1e-6 (absolute); sampled log-spectrum values: within 1e-5 dB;
// - cosine between the C++ and Python vectors: at least 1 - 1e-9.
#include <catch2/catch_test_macros.hpp>
#include "MemoryPcm.h"
#include "Support.h"
#include "sv/similarity/PitchInvariant.h"

#include <cmath>
#include <cstdio>

using namespace sv::similarity;
using S = PitchInvariantSummary;

namespace {

std::vector<double> monoOf (const svtest::Signal& s)
{
    std::vector<double> m (s.frames());
    for (std::size_t k = 0; k < m.size(); ++k)
    {
        double v = s.interleaved[k * (std::size_t) s.channels];
        for (int c = 1; c < s.channels; ++c)
            v += s.interleaved[k * (std::size_t) s.channels + (std::size_t) c];
        m[k] = s.channels == 1 ? v : v / s.channels;
    }
    return m;
}

std::vector<float> vectorOf (const svtest::Signal& s)
{
    svtest::MemoryPcmSource src (s.interleaved, s.channels, s.sampleRate);
    auto r = pitchInvariantSummary (src);
    REQUIRE (r.ok());
    return *r;
}

double cosine (const std::vector<float>& a, const std::vector<double>& b)
{
    double ab = 0, aa = 0, bb = 0;
    for (std::size_t k = 0; k < a.size(); ++k)
    {
        ab += (double) a[k] * b[k];
        aa += (double) a[k] * a[k];
        bb += b[k] * b[k];
    }
    return ab / std::sqrt (aa * bb);
}

std::vector<double> numbers (const sv::json::Value& v)
{
    std::vector<double> out;
    for (const auto& x : v.items())
        out.push_back (x.asNumber());
    return out;
}

} // namespace

TEST_CASE ("pitch-invariant summary: parity with the Python reference within the stated tolerances", "[similarity][pitchinv][parity]")
{
    const auto fx = svtest::loadFixture ("pitch_invariant_parity.json");
    REQUIRE (fx["dimension"].asNumber() == S::dimension);
    REQUIRE (fx["method"].asString() == S::method);
    const auto sig = svtest::paritySignals (fx);
    double worst[5] = { 0, 0, 0, 0, 0 };   // analysis, log spectrum (dB), spectral, envelope, vector
    double worstCos = 1.0;
    int checked = 0;
    for (const auto& [name, item] : fx["items"].members())
    {
        INFO (name);
        const auto& s = sig.at (name);
        REQUIRE ((int) item["sr"].asNumber() == s.sampleRate);
        REQUIRE ((std::size_t) item["frames"].asNumber() == s.frames());

        const auto y = pitchinv::analysisSignal (monoOf (s), s.sampleRate);
        REQUIRE ((std::size_t) item["analysis_length"].asNumber() == y.size());
        const auto ai = numbers (item["analysis_indices"]), av = numbers (item["analysis_values"]);
        double d = 0;
        for (std::size_t k = 0; k < ai.size(); ++k)
            d = std::max (d, std::abs ((double) y[(std::size_t) ai[k]] - av[k]));
        CHECK (d <= 1e-6);
        worst[0] = std::max (worst[0], d);

        const auto L = pitchinv::logSpectrum (y);
        REQUIRE ((std::size_t) item["log_spectrum_length"].asNumber() == L.size());
        const auto li = numbers (item["log_spectrum_indices"]), lv = numbers (item["log_spectrum_values"]);
        d = 0;
        for (std::size_t k = 0; k < li.size(); ++k)
            d = std::max (d, std::abs (L[(std::size_t) li[k]] - lv[k]));
        CHECK (d <= 1e-5);
        worst[1] = std::max (worst[1], d);

        const auto si = pitchinv::shiftInvariant (L);
        const auto sv = numbers (item["shift_invariant"]);
        REQUIRE (si.size() == sv.size());
        d = 0;
        for (std::size_t k = 0; k < si.size(); ++k)
            d = std::max (d, std::abs (si[k] - sv[k]));
        CHECK (d <= 1e-6);
        worst[2] = std::max (worst[2], d);

        const auto env = pitchinv::envelope (y);
        CHECK (env.frames == (int) item["envelope_frames"].asNumber());
        CHECK (env.onsetFrame == (int) item["onset_frame"].asNumber());
        CHECK (env.endFrame == (int) item["end_frame"].asNumber());
        const auto ev = numbers (item["envelope"]);
        d = 0;
        for (std::size_t k = 0; k < ev.size(); ++k)
            d = std::max (d, std::abs (env.shape[k] - ev[k]));
        CHECK (d <= 1e-6);
        worst[3] = std::max (worst[3], d);

        const auto v = vectorOf (s);                       // the whole path, from C1 PCM
        const auto pv = numbers (item["vector"]);
        REQUIRE (v.size() == pv.size());
        d = 0;
        for (std::size_t k = 0; k < v.size(); ++k)
            d = std::max (d, std::abs ((double) v[k] - pv[k]));
        CHECK (d <= 1e-6);
        worst[4] = std::max (worst[4], d);
        const double c = cosine (v, pv);
        CHECK (c >= 1.0 - 1e-9);
        worstCos = std::min (worstCos, c);
        std::printf ("similarity parity: pitch-invariant %-12s %d Hz %d ch, %zu analysis samples: max |vector diff| %.2e, cosine 1 - %.1e\n",
                     name.c_str(), s.sampleRate, s.channels, y.size(), d, 1.0 - c);
        ++checked;
    }
    CHECK (checked == 10);
    std::printf ("similarity parity: pitch-invariant worst over %d signals: analysis %.2e, log spectrum %.2e dB, spectral %.2e, "
                 "envelope %.2e, vector %.2e, cosine 1 - %.1e\n", checked, worst[0], worst[1], worst[2], worst[3], worst[4], 1.0 - worstCos);
}

TEST_CASE ("pitch-invariant summary: unit length, gain-invariant, channel mean, silence", "[similarity][pitchinv]")
{
    const auto fx = svtest::loadFixture ("pitch_invariant_parity.json");
    const auto sig = svtest::paritySignals (fx);
    const auto& chord = sig.at ("chord");
    const auto v = vectorOf (chord);
    REQUIRE (v.size() == (std::size_t) S::dimension);
    double n = 0;
    for (float x : v)
        n += (double) x * x;
    CHECK (std::abs (std::sqrt (n) - 1.0) < 1e-6);

    auto quiet = chord;
    for (float& x : quiet.interleaved)
        x *= 0.25f;
    std::vector<double> vd (v.begin(), v.end());
    CHECK (cosine (vectorOf (quiet), vd) > 0.99999);

    // Three identical channels equal the mono signal (the mean of the channels).
    const auto& tone = sig.at ("tone");
    svtest::Signal three;
    three.channels = 3;
    three.sampleRate = tone.sampleRate;
    for (float x : tone.interleaved)
        three.interleaved.insert (three.interleaved.end(), { x, x, x });
    const auto a = vectorOf (tone), b = vectorOf (three);
    for (std::size_t k = 0; k < a.size(); ++k)
        CHECK (std::abs (a[k] - b[k]) < 1e-6f);

    // Silence: no spectrum, no envelope: all zeros (as the Python reference), never NaN.
    svtest::Signal silent;
    silent.sampleRate = 44100;
    silent.interleaved.assign (22050, 0.0f);
    for (float x : vectorOf (silent))
        CHECK (x == 0.0f);
}

TEST_CASE ("pitch-invariant summary: reads at most the first 11 s through C1", "[similarity][pitchinv]")
{
    const auto fx = svtest::loadFixture ("pitch_invariant_parity.json");
    const auto sig = svtest::paritySignals (fx);
    const auto& tone = sig.at ("tone_long");                      // 13 s
    svtest::MemoryPcmSource src (tone.interleaved, tone.channels, tone.sampleRate);
    REQUIRE (pitchInvariantSummary (src).ok());
    CHECK (src.furthest.load() == std::llround (11.0 * tone.sampleRate));
    CHECK (src.reads.load() == (int) ((std::llround (11.0 * tone.sampleRate) + S::readBlockFrames - 1) / S::readBlockFrames));
}

TEST_CASE ("pitch-invariant summary: errors from C1 and invalid sources", "[similarity][pitchinv]")
{
    std::vector<float> pcm (4410, 0.1f);
    {
        svtest::MemoryPcmSource src (pcm, 1, 44100);
        src.failWith = sv::contracts::pcmErrorSourceChanged;
        const auto r = pitchInvariantSummary (src);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == "source_changed");
    }
    {
        svtest::MemoryPcmSource src (std::vector<float> (100000, 0.1f), 1, 44100);
        src.shortAfter = S::readBlockFrames;                      // the second block comes back empty
        const auto r = pitchInvariantSummary (src);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == "read_error");
    }
    {
        svtest::MemoryPcmSource src ({}, 1, 44100);
        const auto r = pitchInvariantSummary (src);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == "too_short");
    }
    for (const auto& [ch, rate] : { std::pair { 0, 44100.0 }, { 1, 0.0 }, { 1, -48000.0 }, { 1, 44100.5 } })
    {
        svtest::MemoryPcmSource src (pcm, ch, rate);
        const auto r = pitchInvariantSummary (src);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == "invalid_pcm");
    }
}
