// Measurement tests against independent analytic references (DSP-Lab rule: production code is never
// its own reference). Tolerances are stated per check.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestSupport.h"
#include "sv/analysis/Features.h"
#include <cmath>

using Catch::Matchers::WithinAbs;
using namespace svtest;

static sv::analysis::Features analyse (const std::vector<float>& v, int rate, int ch)
{
    sv::analysis::Analyser a (rate, ch);
    const std::size_t block = 512 * (std::size_t) ch;
    for (std::size_t off = 0; off < v.size(); off += block)
        a.add (v.data() + off, (std::int64_t) (std::min (block, v.size() - off) / (std::size_t) ch));
    return a.finish();
}

TEST_CASE ("Peak, RMS and crest factor of a sine match 20 log10(A) and 20 log10(A / sqrt 2)", "[analysis]")
{
    const auto f = analyse (sine (997, 0.5, 2.0, 48000), 48000, 1);
    REQUIRE (f.peakDbfs);
    CHECK_THAT (*f.peakDbfs, WithinAbs (20 * std::log10 (0.5), 0.01));                 // -6.02 dBFS
    CHECK_THAT (*f.rmsDbfs, WithinAbs (20 * std::log10 (0.5 / std::sqrt (2.0)), 0.01)); // -9.03 dBFS
    CHECK_THAT (*f.crestFactorDb, WithinAbs (3.0103, 0.02));
    CHECK_THAT (f.durationMs, WithinAbs (2000.0, 0.01));
    CHECK (f.clippedSamples == 0);
    CHECK_THAT (f.dcOffset, WithinAbs (0.0, 1e-4));
}

TEST_CASE ("Integrated loudness: EBU Tech 3341 case 1 (1 kHz, -23 dBFS stereo, 20 s) is -23.0 LUFS", "[analysis][loudness]")
{
    const double a = std::pow (10.0, -23.0 / 20.0);
    const auto st = analyse (sine (1000, a, 20.0, 48000, 2), 48000, 2);
    REQUIRE (st.loudnessLufs);
    CHECK_THAT (*st.loudnessLufs, WithinAbs (-23.0, 0.1));        // EBU tolerance ±0.1 LU
    REQUIRE (st.loudnessMaxMomentary);
    CHECK_THAT (*st.loudnessMaxMomentary, WithinAbs (-23.0, 0.1));
    // Mono is measured as dual mono, so the same tone in a mono file measures the same.
    const auto mono = analyse (sine (1000, a, 20.0, 48000, 1), 48000, 1);
    REQUIRE (mono.loudnessLufs);
    CHECK_THAT (*mono.loudnessLufs, WithinAbs (-23.0, 0.1));
    // A steady tone has (close to) zero loudness range.
    REQUIRE (st.loudnessRangeLu);
    CHECK (*st.loudnessRangeLu < 0.5);
}

TEST_CASE ("Loudness of a signal shorter than one 400 ms block is reported as unknown", "[analysis][loudness]")
{
    const auto f = analyse (sine (1000, 0.5, 0.2, 48000), 48000, 1);
    CHECK_FALSE (f.loudnessLufs);
}

TEST_CASE ("True peak of an inter-sample-peak test tone exceeds its sample peak", "[analysis][loudness]")
{
    // fs/4 sine with a 45° phase: samples sit at ±A·sin(45°) while the waveform reaches ±A.
    const int rate = 48000; const double A = 0.5;
    std::vector<float> v ((std::size_t) rate);
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = (float) (A * std::sin (2 * pi * 0.25 * (double) i + pi / 4));
    const auto f = analyse (v, rate, 1);
    REQUIRE (f.truePeakDbtp);
    CHECK_THAT (*f.peakDbfs, WithinAbs (20 * std::log10 (A * std::sqrt (0.5)), 0.01));
    CHECK_THAT (*f.truePeakDbtp, WithinAbs (20 * std::log10 (A), 0.3));   // ±0.3 dB (BS.1770 4× oversampling)
}

TEST_CASE ("DC offset, clipping runs and silence boundaries", "[analysis]")
{
    const int rate = 48000;
    CHECK_THAT (analyse (sine (440, 0.3, 1.0, rate, 1, 0.1), rate, 1).dcOffset, WithinAbs (0.1, 1e-3));

    std::vector<float> clip;
    append (clip, sine (100, 0.5, 0.1, rate));
    for (int i = 0; i < 10; ++i) clip.push_back (1.0f);     // one run of 10 at full scale
    clip.push_back (0.2f);
    clip.push_back (-1.0f);                                  // an isolated full-scale sample is not a run
    clip.push_back (0.0f);
    CHECK (analyse (clip, rate, 1).clippedSamples == 10);

    auto v = silence (0.1, rate);
    append (v, sine (440, 0.5, 0.5, rate));
    append (v, silence (0.2, rate));
    const auto f = analyse (v, rate, 1);
    CHECK_THAT (f.leadSilenceMs, WithinAbs (100.0, 0.1));
    CHECK_THAT (f.tailSilenceMs, WithinAbs (200.0, 0.1));   // a sine ends at a zero crossing within one sample
}

TEST_CASE ("Pitch of sines and a sawtooth is within 5 cents (incl. off-bin and sub-bass)", "[analysis][pitch]")
{
    const int rate = 44100;
    for (double hz : { 46.25, 55.0, 110.0, 220.5, 440.0, 1046.5 })
    {
        INFO (hz);
        const auto f = analyse (sine (hz, 0.5, 1.0, rate), rate, 1);
        CHECK (f.pitchGate == "ok");
        REQUIRE (f.f0Hz);
        CHECK (std::abs (1200 * std::log2 (*f.f0Hz / hz)) < 5.0);
        REQUIRE (f.detectedMidi);
        CHECK_THAT (*f.detectedMidi, WithinAbs (69 + 12 * std::log2 (hz / 440), 0.05));
        CHECK (*f.f0Confidence > 0.9);
    }
    const auto s = analyse (saw (98.0, 0.5, 1.0, rate), rate, 1);
    CHECK (s.pitchGate == "ok");
    REQUIRE (s.f0Hz);
    CHECK (std::abs (1200 * std::log2 (*s.f0Hz / 98.0)) < 5.0);
}

TEST_CASE ("Noise and silence are not given a pitch", "[analysis][pitch]")
{
    const auto n = analyse (noise (0.5, 1.0, 44100, 7), 44100, 1);
    CHECK (n.pitchGate != "ok");
    CHECK_FALSE (n.detectedMidi);
    const auto z = analyse (silence (1.0, 44100), 44100, 1);
    CHECK (z.pitchGate == "silent");
    CHECK_FALSE (z.peakDbfs);
}

TEST_CASE ("A pitch glide is flagged as unstable", "[analysis][pitch]")
{
    const int rate = 44100;
    std::vector<float> v ((std::size_t) rate);
    double ph = 0;
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        const double hz = 110.0 * std::pow (2.0, (double) i / (double) v.size());   // one octave up over 1 s
        ph += 2 * pi * hz / rate;
        v[i] = (float) (0.5 * std::sin (ph));
    }
    const auto f = analyse (v, rate, 1);
    CHECK (f.pitchGate == "unstable");
    CHECK_FALSE (f.detectedMidi);
}
