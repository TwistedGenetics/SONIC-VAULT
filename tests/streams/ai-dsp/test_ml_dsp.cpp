// C++ DSP ports (Stream D): helpers against analytic results, and the methods on generated fixtures whose
// truth is their parameters. Parity with the Python references is checked separately (port_parity.py).
#include "Synth.h"
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_RootNote.h"
#include "sv/analysis/ml_Spectral.h"
#include "sv/analysis/ml_Tempo.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <complex>

using namespace sv::analysis::ml;
namespace syn = sv::test::aidsp;

TEST_CASE ("FFT matches a direct DFT and inverts", "[ai-dsp][dsp-port]")
{
    syn::Lcg g (5);
    const std::size_t n = 64;
    std::vector<std::complex<double>> x (n);
    for (auto& v : x) v = { g.next(), g.next() };
    auto X = x;
    fft (X);
    double worst = 0;
    for (std::size_t k = 0; k < n; ++k)
    {
        std::complex<double> s = 0;
        for (std::size_t t = 0; t < n; ++t) s += x[t] * std::polar (1.0, -2.0 * syn::pi * (double) (k * t) / (double) n);
        worst = std::max (worst, std::abs (s - X[k]));
    }
    CHECK (worst < 1e-12);
    fft (X, true);
    for (std::size_t t = 0; t < n; ++t) CHECK (std::abs (X[t] / (double) n - x[t]) < 1e-14);
    std::vector<std::complex<double>> bad (6);
    CHECK_THROWS (fft (bad));
}

TEST_CASE ("Polyphase resampling keeps length, DC, in-band tones and rejects aliases", "[ai-dsp][dsp-port]")
{
    for (int in : { 44100, 48000 })
    {
        const std::size_t n = (std::size_t) in;   // one second
        std::vector<double> dc (n, 0.25);
        const auto y = resampleTo (dc, in, 22050);
        CHECK (y.size() == 22050);                 // ceil(n * up / down)
        // DC passes within the polyphase ripple of the Kaiser (beta 5) design: each output phase uses a
        // subset of taps whose sum is only close to 1. Provisional numerical tolerance (Review 02), revised after a
        // first measurement from "exact" to -80 dB. Independent references, kept by prototypes/ai-dsp/
        // reference_bounds.py (record: docs/research/ai-dsp/validation/port/resample-reference.md): SciPy's
        // resample_poly and the design's worst branch DC gain both measure -90.1 dB on 48 -> 22.05 kHz and
        // -313 dB (rounding) on 44.1 -> 22.05.
        for (std::size_t i = 200; i + 200 < y.size(); ++i) REQUIRE (std::abs (y[i] - 0.25) <= 0.25 * 1e-4);

        // A 1 kHz tone keeps its amplitude (passband) and a 16 kHz tone (above the new Nyquist) is removed.
        auto toneRms = [&] (double f)
        {
            std::vector<double> x (n);
            for (std::size_t i = 0; i < n; ++i) x[i] = std::sin (2 * syn::pi * f * (double) i / in);
            const auto r = resampleTo (x, in, 22050);
            // RMS over a whole number of periods: 900 x 21 samples (1050 Hz has exactly 21 at 22.05 kHz).
            double s = 0; std::size_t c = 0;
            for (std::size_t i = 1050; i < 1050 + 900 * 21; ++i) { s += r[i] * r[i]; ++c; }
            return std::sqrt (s / (double) c);
        };
        // Passband ripple of the Kaiser (beta 5) design. Provisional numerical tolerance (Review 02), revised after
        // a first measurement from +/-0.01 to +/-0.02 dB. Independent references (same record): SciPy's
        // resample_poly and the design's response at 1,050 Hz are +0.0090 dB (44.1 kHz) and +0.0118 dB (48 kHz).
        // The design's ripple reaches +0.0212 dB near 9 kHz, so the bound holds at this frequency only.
        CHECK (std::abs (20 * std::log10 (toneRms (1050.0) / std::sqrt (0.5))) < 0.02);
        CHECK (20 * std::log10 (toneRms (16000.0) / std::sqrt (0.5)) < -40.0);
    }
    std::vector<double> x { 1, 2, 3 };
    CHECK (resamplePoly (x, 2, 2) == x);
    CHECK_THROWS (resamplePoly (x, 0, 2));
}

TEST_CASE ("Peak picking, percentiles and Python modulo behave like NumPy and SciPy", "[ai-dsp][dsp-port]")
{
    //                         0  1  2  3  4  5  6  7  8  9
    std::vector<double> v { 0, 3, 1, 2, 2, 2, 0, 5, 4, 6, 1 };
    const auto all = findPeaks (v, 0.0, 1);
    REQUIRE (all.size() == 4);
    CHECK (all[0] == 1);
    CHECK (all[1] == 4);                       // the middle of the plateau 3..5
    CHECK (all[2] == 7);
    CHECK (all[3] == 9);
    CHECK (findPeaks (v, 2.5, 1).size() == 3); // height
    const auto far = findPeaks (v, 0.0, 3);    // distance keeps the highest: 9, then 4 and 1 (7 is within 3 of 9)
    REQUIRE (far.size() == 3);
    CHECK (far[0] == 1);
    CHECK (far[1] == 4);
    CHECK (far[2] == 9);

    CHECK (percentileLinear ({ 1, 2, 3, 4, 5 }, 50) == 3.0);
    CHECK (std::abs (percentileLinear ({ 1, 2, 3, 4 }, 99) - 3.97) < 1e-12);
    CHECK (pyMod (-0.25, 1.0) == 0.75);
    CHECK (pyMod (13.0, 12.0) == 1.0);
    CHECK (rfftBinHz (8, 8000) == 1000.0);
}

TEST_CASE ("tempo/0.4.0 and 0.2.0: trimmed loops snap to the exact tempo; excerpts do not; gates", "[ai-dsp][dsp-port]")
{
    for (double rate : { 44100.0, 48000.0 })
        for (int pattern = 0; pattern < 4; ++pattern)
        {
            const auto x = syn::drumLoop (174, 4, rate, pattern, 11u + (std::uint32_t) pattern);
            const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), rate);
            INFO ("rate " << rate << " pattern " << pattern);
            REQUIRE (r.gate == "ok");
            CHECK (r.snapped);
            CHECK (r.loopBeats == 16);
            CHECK (std::abs (*r.bpm - 174.0) < 0.01);
            CHECK (r.method == std::string ("tempo/0.4.0"));
            TempoSettings old;
            old.method = TempoMethod::v020;
            const auto o = estimateTempo (x.data(), (std::int64_t) x.size(), rate, old);
            CHECK (o.method == std::string ("tempo/0.2.0"));
            CHECK (o.bpm == r.bpm);                       // 4-bar loops: not short material, the same result
        }
    const auto loop = syn::drumLoop (140, 8, 44100, 2, 21);
    const std::vector<float> excerpt (loop.begin() + 13000, loop.begin() + 13000 + 5 * 44100);
    const auto e = estimateTempo (excerpt.data(), (std::int64_t) excerpt.size(), 44100);
    REQUIRE (e.gate == "ok");
    CHECK_FALSE (e.snapped);
    CHECK (std::abs (*e.bpm - 140.0) < 0.04 * 140.0);

    const auto nz = syn::noise (4.0, 44100, 3);
    CHECK (estimateTempo (nz.data(), (std::int64_t) nz.size(), 44100).gate == "not_rhythmic");
    std::vector<float> silence (3 * 44100, 0.0f);
    CHECK (estimateTempo (silence.data(), (std::int64_t) silence.size(), 44100).gate == "silent");
    CHECK (estimateTempo (loop.data(), 44100, 44100).gate == "too_short");
    CHECK (estimateTempo (nullptr, 0, 44100).gate == "too_short");
}

TEST_CASE ("key/0.3.0 and 0.2.0: progressions give their key; drums, noise and single chords give none", "[ai-dsp][dsp-port]")
{
    for (auto [tonic, minor, rate, square] : { std::tuple { 0, false, 44100.0, true }, std::tuple { 9, true, 48000.0, false },
                                               std::tuple { 6, false, 48000.0, true }, std::tuple { 3, true, 44100.0, false } })
    {
        const auto x = syn::progression (tonic, minor, rate, square);
        const auto r = detectKey (x.data(), (std::int64_t) x.size(), rate);
        INFO ("tonic " << tonic << " minor " << minor << " rate " << rate);
        REQUIRE (r.gate == "ok");
        CHECK (*r.tonic == tonic);
        CHECK (*r.minor == minor);
        CHECK (r.method == std::string ("key/0.3.0"));
        const auto old = detectKey (x.data(), (std::int64_t) x.size(), rate, KeyProfile::krumhansl, KeyMethod::v020);
        CHECK (old.method == std::string ("key/0.2.0"));
        CHECK (old.name() == r.name());
    }
    const auto drums = syn::drumLoop (170, 2, 44100, 2, 7);
    CHECK (detectKey (drums.data(), (std::int64_t) drums.size(), 44100).gate != "ok");
    const auto nz = syn::noise (3.0, 44100, 9);
    CHECK (detectKey (nz.data(), (std::int64_t) nz.size(), 44100).gate != "ok");
    std::vector<float> triad (3 * 44100, 0.0f);
    for (int m : { 60, 64, 67 })
    {
        const auto t = syn::additive (syn::midiHz (m), 3.0, 44100, syn::sawAmps (14));
        for (std::size_t i = 0; i < triad.size(); ++i) triad[i] += t[i];
    }
    const auto tr = detectKey (triad.data(), (std::int64_t) triad.size(), 44100);
    CHECK (tr.gate == "static_harmony");
    CHECK_FALSE (tr.tonic.has_value());
    std::vector<float> silence (3 * 44100, 0.0f);
    CHECK (detectKey (silence.data(), (std::int64_t) silence.size(), 44100).gate == "silent");
    CHECK (detectKey (silence.data(), 1000, 44100).gate == "too_short");
}

TEST_CASE ("octave-check/0.2.0: injected octave errors, weak fundamentals and octave stacks", "[ai-dsp][dsp-port]")
{
    const double rate = 44100;
    for (bool square : { false, true })
        for (int midi : { 28, 45, 69 })
        {
            const double f = syn::midiHz (midi);
            const auto x = syn::additive (f, 0.5, rate, square ? syn::squareAmps (40) : syn::sawAmps (40));
            const auto n = (std::int64_t) x.size();
            INFO ("square " << square << " midi " << midi);
            CHECK (checkOctave (x.data(), n, rate, f).verdict == "consistent");
            const auto hi = checkOctave (x.data(), n, rate, 2 * f);
            CHECK (hi.verdict == "suspect_high");
            CHECK (hi.shiftSemitones == -12);
            const auto lo = checkOctave (x.data(), n, rate, f / 2);
            CHECK (lo.verdict == "suspect_low");
            CHECK (lo.shiftSemitones == 12);
        }
    const auto weak = syn::additive (41.2, 0.8, rate, { 0.1, 1.0 });          // fundamental 20 dB under
    const auto w = checkOctave (weak.data(), (std::int64_t) weak.size(), rate, 82.4);
    CHECK (w.verdict == "weak_fundamental");
    CHECK_FALSE (w.shiftSemitones.has_value());
    CHECK (std::abs (w.subOctaveDb + 20.0) < 0.5);
    const auto sh = syn::shepard (0, 0.6, rate);
    CHECK (checkOctave (sh.data(), (std::int64_t) sh.size(), rate, syn::midiHz (60)).verdict == "ambiguous");
    std::vector<float> silence (4410, 0.0f);
    CHECK (checkOctave (silence.data(), (std::int64_t) silence.size(), rate, 110.0).verdict == "no_partials");
    CHECK (checkOctave (nullptr, 0, rate, 110.0).verdict == "no_partials");
}

TEST_CASE ("root-note/0.3.0: pitched tones, Reese, 808 drops and settling attacks give the held note", "[ai-dsp][dsp-port]")
{
    for (double rate : { 44100.0, 48000.0 })
        for (int midi : { 28, 45, 62, 79 })
        {
            const auto x = syn::additive (syn::midiHz (midi + 0.23), 0.6, rate, syn::sawAmps (40));
            const auto r = estimateRootNote (x.data(), (std::int64_t) x.size(), rate);
            INFO ("rate " << rate << " midi " << midi);
            REQUIRE (r.gate == "ok");
            CHECK (r.rootMidi == midi);
            CHECK (std::abs (*r.cents - 23.0) <= 5.0);
            CHECK (r.method == std::string ("root-note/0.3.0"));
        }
    for (int midi : { 26, 33 })
    {
        const auto reese = syn::detunedSaws (syn::midiHz (midi), 1.0, 44100, 15, 5);
        CHECK (estimateRootNote (reese.data(), (std::int64_t) reese.size(), 44100).rootMidi == midi);
        const auto drop = syn::glide808 (syn::midiHz (midi + 24), syn::midiHz (midi), 1.4, 44100, 0.05);
        const auto d = estimateRootNote (drop.data(), (std::int64_t) drop.size(), 44100);
        CHECK (d.rootMidi == midi);
        CHECK (*d.glideCents > 300.0);
        const auto settle = syn::settlingSaw (syn::midiHz (midi + 12), 1.0, 44100, 7.0, 0.04);
        CHECK (estimateRootNote (settle.data(), (std::int64_t) settle.size(), 44100).rootMidi == midi + 12);
    }
}

TEST_CASE ("root-note/0.3.0: refusals and the pitch track", "[ai-dsp][dsp-port]")
{
    const double rate = 44100;
    const auto weak = syn::additive (41.2, 0.8, rate, { 0.1, 1.0 });          // fundamental 20 dB under the 2nd harmonic
    const auto w = estimateRootNote (weak.data(), (std::int64_t) weak.size(), rate);
    CHECK (w.gate == "octave_ambiguous");
    CHECK (w.pitchClass == 4);
    CHECK_FALSE (w.rootMidi.has_value());
    const auto power = syn::mix ({ syn::additive (syn::midiHz (48), 1.0, rate, syn::sawAmps (20)), syn::additive (syn::midiHz (55), 1.0, rate, syn::sawAmps (20)) });
    CHECK (estimateRootNote (power.data(), (std::int64_t) power.size(), rate).gate == "not_single_pitch");
    const auto nz = syn::noise (1.0, rate, 9);
    CHECK (estimateRootNote (nz.data(), (std::int64_t) nz.size(), rate).gate == "atonal");
    std::vector<float> silence (44100, 0.0f);
    CHECK (estimateRootNote (silence.data(), (std::int64_t) silence.size(), rate).gate == "silent");
    const auto shortTone = syn::additive (220.0, 0.06, rate, syn::sawAmps (10));
    CHECK (estimateRootNote (shortTone.data(), (std::int64_t) shortTone.size(), rate).gate == "too_short");
    CHECK (estimateRootNote (nullptr, 0, rate).gate == "silent");

    // The pitch track of a steady tone: voiced frames at its frequency, frames every 256 samples at 22.05 kHz.
    const auto tone = syn::additive (155.0, 0.8, rate, syn::sawAmps (30));
    const auto t = trackPitch (tone.data(), (std::int64_t) tone.size(), rate);
    REQUIRE (t.f0.size() == t.times.size());
    REQUIRE (t.f0.size() > 40);
    CHECK (std::abs ((t.times[1] - t.times[0]) - 256.0 / 22050.0) < 1e-12);
    int near = 0;
    for (double f : t.f0) near += ! std::isnan (f) && std::abs (1200.0 * std::log2 (f / 155.0)) < 10.0;
    CHECK (near >= (int) t.f0.size() - 6);
    CHECK (t.method == std::string ("pitch-track/0.2.0"));

    const auto c = checkPolyphony (power.data(), (std::int64_t) power.size(), rate, syn::midiHz (36));
    CHECK (c.verdict == "chord_suspected");
    CHECK (checkPolyphony (tone.data(), (std::int64_t) tone.size(), rate, 155.0).verdict == "single_pitch");
}

TEST_CASE ("key/0.3.0: the opening bass gives natural-minor loops their key; one detuned note has none", "[ai-dsp][dsp-port]")
{
    for (int tonic : { 2, 9 })
    {
        const auto x = syn::chordLoop ({ { tonic, true }, { (tonic + 8) % 12, false }, { (tonic + 3) % 12, false }, { (tonic + 10) % 12, false } }, 44100, false);
        const auto r = detectKey (x.data(), (std::int64_t) x.size(), 44100);
        INFO ("tonic " << tonic);
        REQUIRE (r.gate == "ok");
        CHECK (*r.tonic == tonic);
        CHECK (*r.minor);
        CHECK (r.openingBass == tonic);
    }
    // The single-series rule (F-D12) on sustained Reese notes. MIDI 29 (5 saws, 20 cents) is the note this test
    // was first written with; key/0.3.0 gives it F major, in the Python reference and this port alike (its last
    // segment, the release, is not one series). That check was replaced by MIDI 33 in the fourth increment and is
    // restored here as a known failure of the open finding F-D12 (Review 02, E-115); it is not to be weakened.
    // MIDI 33, whose every segment is one series, is kept beside it.
    for (int midi : { 29, 33 })
    {
        const auto reese = syn::detunedSaws (syn::midiHz (midi), 3.0, 44100, 20, 5);
        const auto r = detectKey (reese.data(), (std::int64_t) reese.size(), 44100);
        INFO ("Reese MIDI " << midi << ": gate " << r.gate << (r.gate == "ok" ? ", key " + r.name() : std::string()));
        CHECK (r.gate == "static_harmony");
        CHECK (r.singleSeries == true);
    }
    const auto major = syn::progression (5, false, 44100, false);
    const auto m = detectKey (major.data(), (std::int64_t) major.size(), 44100);
    CHECK (m.singleSeries == false);
    CHECK (m.tonicEvidence == "profile");
}

TEST_CASE ("tempo/0.3.1: short half-time loops snap; the rhythm gate decides as tempo/0.2.0 does", "[ai-dsp][dsp-port]")
{
    const auto loop = syn::drumLoop (172, 2, 44100, 4, 901);
    TempoSettings v031;
    v031.method = TempoMethod::v031;
    const auto r = estimateTempo (loop.data(), (std::int64_t) loop.size(), 44100, v031);
    REQUIRE (r.gate == "ok");
    CHECK (r.method == std::string ("tempo/0.3.1"));
    CHECK (r.snapped);
    CHECK (std::abs (*r.bpm - 172.0) <= 0.01);
    CHECK (r.halfBeat);
    TempoSettings old;
    old.method = TempoMethod::v020;
    const auto nz = syn::noise (3.0, 44100, 902);
    for (const auto* x : { &loop, &nz })
    {
        const auto a = estimateTempo (x->data(), (std::int64_t) x->size(), 44100, old);
        const auto b = estimateTempo (x->data(), (std::int64_t) x->size(), 44100, v031);
        CHECK (a.method == std::string ("tempo/0.2.0"));
        CHECK ((a.gate == "not_rhythmic") == (b.gate == "not_rhythmic"));
        if (a.familyScore && b.familyScore) CHECK (*a.familyScore == *b.familyScore);
    }
}

TEST_CASE ("tempo/0.4.0: the sparse-loop test accepts a sparse loop and refuses random hits", "[ai-dsp][dsp-port]")
{
    const auto loop = syn::drumLoop (171, 4, 44100, 6, 903);
    const auto r = estimateTempo (loop.data(), (std::int64_t) loop.size(), 44100);
    CHECK (r.method == std::string ("tempo/0.4.0"));
    REQUIRE (r.gate == "ok");
    CHECK (r.snapped);
    CHECK (std::abs (*r.bpm - 171.0) <= 0.01);
    for (int k = 0; k < 4; ++k)
    {
        const auto x = syn::randomHits (3.0 + 0.5 * k, 44100, 10 + 4 * k, 950u + (std::uint32_t) k);
        CHECK_FALSE (estimateTempo (x.data(), (std::int64_t) x.size(), 44100).sparseLoop);
    }
}
