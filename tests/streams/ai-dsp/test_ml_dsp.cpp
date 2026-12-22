// C++ DSP ports (Stream D): helpers against analytic results, and the methods on generated fixtures whose
// truth is their parameters. Parity with the Python references is checked separately (port_parity.py).
#include "Synth.h"
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_RootNote.h"
#include "sv/analysis/ml_Spectral.h"
#include "sv/analysis/ml_SuggestionMethods.h"
#include "sv/analysis/ml_Tempo.h"
#include "sv/analysis/ml_WrittenNote.h"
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

TEST_CASE ("key/0.4.0: the first chord decides nothing; relative pairs are reported; leading tone and bass decide", "[ai-dsp][dsp-port]")
{
    for (int tonic : { 2, 9 })
    {
        INFO ("tonic " << tonic);
        // A natural-minor loop from i and the same four chords from III: 0.4.0 answers the same; 0.3.0 (opening bass) does not.
        const auto a = syn::chordLoop ({ { tonic, true }, { (tonic + 8) % 12, false }, { (tonic + 3) % 12, false }, { (tonic + 10) % 12, false } }, 44100, false);
        const auto b = syn::chordLoop ({ { (tonic + 3) % 12, false }, { (tonic + 10) % 12, false }, { tonic, true }, { (tonic + 8) % 12, false } }, 44100, false);
        const auto ra = detectKey (a.data(), (std::int64_t) a.size(), 44100, KeyProfile::krumhansl, KeyMethod::v040);
        const auto rb = detectKey (b.data(), (std::int64_t) b.size(), 44100, KeyProfile::krumhansl, KeyMethod::v040);
        CHECK (ra.method == std::string (keyVersion040));
        CHECK (ra.gate == rb.gate);
        CHECK (ra.tonic == rb.tonic);
        CHECK (ra.minor == rb.minor);
        // Not a wrong key: the minor key, or the relative pair holding it.
        const bool right = ra.gate == "ok" && ra.tonic == tonic && ra.minor == true;
        const bool pair = ra.gate == "relative_ambiguous" && ra.relativePair.size() == 2
                          && ra.relativePair[1].tonic == tonic && ra.relativePair[1].minor && ra.relativePair[0].tonic == (tonic + 3) % 12 && ! ra.relativePair[0].minor;
        CHECK ((right || pair));
        CHECK (ra.bassChroma.has_value());
        const auto oldA = detectKey (a.data(), (std::int64_t) a.size(), 44100);
        CHECK (oldA.method == std::string (keyVersion));          // the default stays key/0.3.0 (E-116)
        CHECK (oldA.relativePair.empty());
        CHECK (! oldA.bassChroma.has_value());
    }
}

TEST_CASE ("tempo/0.4.1: three hits are not a tempo; loops keep their tempo and the alternatives of the snapped tempo", "[ai-dsp][dsp-port]")
{
    TempoSettings v041;
    v041.method = TempoMethod::v041;
    for (int which : { 0, 1 })
        for (bool faded : { false, true })
        {
            const auto x = syn::evenHits (3, 0.4, 44100, which, faded, 70 + (std::uint32_t) which);
            const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v041);
            INFO ("voice " << which << (faded ? " faded" : " cut") << ": onsets " << r.onsets << ", hits " << (r.hits ? *r.hits : -1));
            CHECK (r.method == std::string (tempoVersion041));
            CHECK (r.gate != "ok");
        }
    for (int p : { 0, 2, 6 })
    {
        const auto x = syn::drumLoop (170, 4, 44100, p, 801 + (std::uint32_t) p);
        const auto a = estimateTempo (x.data(), (std::int64_t) x.size(), 44100);
        const auto b = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v041);
        INFO ("pattern " << p);
        REQUIRE (b.gate == "ok");
        CHECK (a.gate == b.gate);
        CHECK (*a.bpm == *b.bpm);
        CHECK (b.hits.has_value());
        CHECK (*b.hits >= 4);
        REQUIRE (b.candidates.size() == 3);
        CHECK (std::abs (b.candidates[0].bpm - *b.bpm / 2.0) < 1e-9);
        CHECK (std::abs (b.candidates[2].bpm - *b.bpm * 2.0) < 1e-9);
        CHECK (! a.hits.has_value());                              // 0.4.0 (the default) does not count hits
    }
}

TEST_CASE ("root-note/0.4.0: octave candidates for weak-fundamental and Reese basses; decisions as 0.3.0", "[ai-dsp][dsp-port]")
{
    const double rate = 44100;
    const auto weak = syn::additive (syn::midiHz (41), 0.8, rate, { std::pow (10.0, -14.0 / 20.0), 1.0 });
    const auto reese = syn::detunedSaws (syn::midiHz (28), 0.9, rate, 15, 5);
    for (const auto* x : { &weak, &reese })
    {
        const auto a = estimateRootNote (x->data(), (std::int64_t) x->size(), rate);
        const auto b = estimateRootNote (x->data(), (std::int64_t) x->size(), rate, true, RootNoteMethod::v040);
        CHECK (b.method == std::string (rootNoteVersion040));
        CHECK (a.gate == b.gate);
        CHECK (a.rootMidi == b.rootMidi);
        CHECK (a.pitchClass == b.pitchClass);
        CHECK (a.octaveCandidates.empty());
        REQUIRE (b.octaveCandidates.size() == 3);
        CHECK (b.octaveCandidates[1].midi - b.octaveCandidates[0].midi == 12);
        CHECK (b.octaveCandidates[2].midi - b.octaveCandidates[1].midi == 12);
    }
    const auto w = estimateRootNote (weak.data(), (std::int64_t) weak.size(), rate, true, RootNoteMethod::v040);
    bool has41 = false;
    for (const auto& c : w.octaveCandidates)
        if (c.midi == 41) { has41 = true; REQUIRE (c.partialDb.has_value()); CHECK (std::abs (*c.partialDb + 14.0) < 0.5); }
    CHECK (has41);
    CHECK (pyRoundDigits (2.675, 2) == 2.67);      // the binary value of 2.675 is below the tie, as in Python
    CHECK (pyRoundDigits (0.125, 2) == 0.12);      // an exact tie goes to even
}

TEST_CASE ("written-compare/0.1.0 and 0.2.0: the decision table and the candidate rule (KI-64)", "[ai-dsp][dsp-port]")
{
    auto oc = [] (const char* v, std::optional<int> sh) { OctaveCheckResult r; r.verdict = v; r.shiftSemitones = sh; return r; };
    const auto ok = oc ("consistent", 0);
    CHECK (writtenNoteMidi (0, 3, true) == 60);
    CHECK (writtenNoteMidi (0, 4, false) == 60);
    CHECK (writtenNoteMidi (6, 0, true) == 30);
    CHECK (compareWithWritten (66.1, &ok, 6, 3).relation == "agree");
    CHECK (compareWithWritten (54.0, &ok, 6, 3).relation == "other_convention");
    CHECK (compareWithWritten (30.0, &ok, 6, 3).relation == "octave_conflict");
    CHECK (compareWithWritten (31.0, &ok, 6, 3).relation == "pitch_class_conflict");
    CHECK (compareWithWritten (30.0, &ok, 6, std::nullopt).relation == "pitch_class_agrees");
    const auto low = oc ("suspect_low", 12), high = oc ("suspect_high", -12), amb = oc ("ambiguous", std::nullopt);
    CHECK (compareWithWritten (54.0, &low, 6, 3).relation == "measurement_octave_error");
    CHECK (compareWithWritten (54.0, &amb, 6, 3).relation == "octave_undetermined");
    CHECK (compareWithWritten (54.0, nullptr, 6, 3).relation == "octave_undetermined");
    CHECK (compareWithWritten (78.0, &high, 6, 3).relation == "measurement_octave_error");
    CHECK (compareWithWritten (54.0, &high, 6, 3).relation == "octave_undetermined");
    CHECK (compareWithWritten (54.0, &ok, 6, 3, false).relation == "agree");
    CHECK (compareWithWritten (66.0, &ok, 6, 3, false).relation == "other_convention");
    CHECK (compareWithWritten (54.0, &ok, 6, 3).method == std::string (writtenCompareVersion010));
    // 0.2.0: the written note's own partial supports it; the other convention is never chosen this way.
    const std::vector<OctaveCandidate> present { { 42, 1.0, std::nullopt }, { 54, 1.0, -3.0 }, { 66, 0.5, -6.0 } };
    const std::vector<OctaveCandidate> absent { { 42, 1.0, std::nullopt }, { 54, 1.0, -3.0 }, { 66, 0.5, std::nullopt } };
    const auto s = compareWithWritten (54.0, &amb, 6, 3, true, &present);
    CHECK (s.relation == "written_octave_supported");
    CHECK (s.method == std::string (writtenCompareVersion020));
    CHECK (s.evidenceDb == -6.0);
    CHECK (compareWithWritten (54.0, &amb, 6, 3, true, &absent).relation == "octave_undetermined");
    CHECK (compareWithWritten (54.0, &ok, 6, 3, true, &present).relation == "other_convention");
}

TEST_CASE ("key/0.5.0: full segments only, so the MIDI 29 Reese has one series; loops as 0.4.0; the default is unchanged", "[ai-dsp][dsp-port]")
{
    // F-D12: the Reese note that key/0.3.0 and 0.4.0 read as F major (the gating known failure above): its partial last
    // segment, the release, broke the single series. key/0.5.0 compares full 0.5 s segments only, so the series holds.
    // The policy is "no key": 0.5.0 refuses these notes as atonal (its atonal gate reads the scale-fit key's correlation,
    // and comes before static_harmony), as the Python reference does (parity fixture reese-29-5saws-20c).
    for (int midi : { 29, 33 })
    {
        const auto reese = syn::detunedSaws (syn::midiHz (midi), 3.0, 44100, 20, 5);
        const auto r = detectKey (reese.data(), (std::int64_t) reese.size(), 44100, KeyProfile::krumhansl, KeyMethod::v050);
        INFO ("Reese MIDI " << midi << ": gate " << r.gate << (r.gate == "ok" ? ", key " + r.name() : std::string()));
        CHECK (r.method == std::string (keyVersion050));
        CHECK (r.gate != "ok");
        CHECK (r.gate != "relative_ambiguous");
        CHECK (! r.tonic.has_value());
        CHECK (r.singleSeries == true);
    }
    for (int tonic : { 2, 9 })
    {
        INFO ("tonic " << tonic);
        // A natural-minor loop: not a wrong key (the minor key, or the relative pair holding it), as 0.4.0.
        const auto a = syn::chordLoop ({ { tonic, true }, { (tonic + 8) % 12, false }, { (tonic + 3) % 12, false }, { (tonic + 10) % 12, false } }, 44100, false);
        const auto r = detectKey (a.data(), (std::int64_t) a.size(), 44100, KeyProfile::krumhansl, KeyMethod::v050);
        const bool right = r.gate == "ok" && r.tonic == tonic && r.minor == true;
        const bool pair = r.gate == "relative_ambiguous" && r.relativePair.size() == 2
                          && r.relativePair[1].tonic == tonic && r.relativePair[1].minor && r.relativePair[0].tonic == (tonic + 3) % 12 && ! r.relativePair[0].minor;
        CHECK ((right || pair));
        CHECK (r.bassChroma.has_value());
        CHECK (detectKey (a.data(), (std::int64_t) a.size(), 44100).method == std::string (keyVersion));   // default key/0.3.0 (E-116)
    }
    // Two different major keys stay apart: a plain I-IV-V-I progression keeps its key.
    const auto major = syn::progression (5, false, 44100, false);
    const auto m = detectKey (major.data(), (std::int64_t) major.size(), 44100, KeyProfile::krumhansl, KeyMethod::v050);
    CHECK (m.singleSeries == false);
    CHECK (((m.gate == "ok" && m.tonic == 5 && m.minor == false)
            || (m.gate == "relative_ambiguous" && m.relativePair.size() == 2 && m.relativePair[0].tonic == 5)));
}

TEST_CASE ("tempo/0.4.2 and 0.5.0: pads get no tempo, even hits keep their percussive evidence, sparse loops and the null", "[ai-dsp][dsp-port]")
{
    TempoSettings v042, v050;
    v042.method = TempoMethod::v042;
    v050.method = TempoMethod::v050;
    // F-D8: a pad (chords every 0.7 s, no drums) is not rhythmic under 0.5.0; its percussive share is computed and low.
    for (int tonic : { 0, 7 })
        for (bool minor : { false, true })
        {
            const auto pad = syn::progression (tonic, minor, 44100, tonic == 7);
            const auto r = estimateTempo (pad.data(), (std::int64_t) pad.size(), 44100, v050);
            INFO ("pad tonic " << tonic << (minor ? " minor" : " major") << ": onsets " << r.onsets << ", gate " << r.gate);
            CHECK (r.method == std::string (tempoVersion050));
            CHECK (r.gate != "ok");
            if (r.onsets >= 4 && r.onsets < 8 && r.hits && *r.hits >= 4)
            {
                REQUIRE (r.percussiveShare.has_value());
                CHECK (*r.percussiveShare < 0.02);
            }
        }
    // Equal drum hits carry percussive energy: the pad rule does not refuse them (E-116 leaves four and five hits to the
    // reviewer; this checks only that the new rule is not what decides).
    for (int count : { 4, 5 })
        for (int which : { 0, 1 })
        {
            const auto x = syn::evenHits (count, 0.42, 44100, which, false, 90 + (std::uint32_t) which);
            const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v050);
            INFO (count << " hits, voice " << which << ": onsets " << r.onsets << ", gate " << r.gate);
            if (r.onsets >= 4 && r.onsets < 8 && r.hits && *r.hits >= 4)
            {
                REQUIRE (r.percussiveShare.has_value());
                CHECK (*r.percussiveShare >= 0.02);
            }
        }
    // A sparse loop that 0.4.0 accepts stays accepted (0.4.2 aligns over the hits; 0.5.0 adds a rule, removes none).
    const auto loop = syn::drumLoop (171, 4, 44100, 6, 903);
    for (const auto* st : { &v042, &v050 })
    {
        const auto r = estimateTempo (loop.data(), (std::int64_t) loop.size(), 44100, *st);
        INFO (r.method);
        REQUIRE (r.gate == "ok");
        CHECK (r.snapped);
        CHECK (std::abs (*r.bpm - 171.0) <= 0.01);
        CHECK (r.hits.has_value());
    }
    // The null: random hits are never a sparse loop, under either version.
    for (int k = 0; k < 4; ++k)
    {
        const auto x = syn::randomHits (3.0 + 0.5 * k, 44100, 10 + 4 * k, 950u + (std::uint32_t) k);
        CHECK_FALSE (estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v042).sparseLoop);
        CHECK_FALSE (estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v050).sparseLoop);
    }
    // The default stays tempo/0.4.0 (E-116) and computes neither new field.
    const auto d = estimateTempo (loop.data(), (std::int64_t) loop.size(), 44100);
    CHECK (d.method == std::string (tempoVersion));
    CHECK (! d.percussiveShare.has_value());
}

TEST_CASE ("tempo/0.6.0: loops whose two bars differ snap; excerpts and random hits get no phrase snap; the default is unchanged", "[ai-dsp][dsp-port]")
{
    TempoSettings v050, v060;
    v050.method = TempoMethod::v050;
    v060.method = TempoMethod::v060;
    // A 4-bar loop A B A B whose two bars differ (sparse patterns 6 and 7, kick and snare only): 0.6.0 reports the exact
    // tempo, by the bar seam if it holds and otherwise by the phrase seam (F-D22). Whatever 0.5.0 snaps, 0.6.0 snaps alike.
    for (double bpm : { 160.0, 168.0, 173.0 })
    {
        const auto a = syn::drumLoop (bpm, 1, 44100, 6, 1201), b = syn::drumLoop (bpm, 1, 44100, 7, 1202);
        std::vector<float> x;
        for (int rep = 0; rep < 2; ++rep) { x.insert (x.end(), a.begin(), a.end()); x.insert (x.end(), b.begin(), b.end()); }
        const auto o = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v050);
        const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v060);
        INFO (bpm << " BPM: 0.5.0 gate " << o.gate << " snapped " << o.snapped << ", 0.6.0 gate " << r.gate << " evidence '" << r.phraseEvidence << "'");
        CHECK (r.method == std::string (tempoVersion060));
        REQUIRE (r.gate == "ok");
        CHECK (r.snapped);
        CHECK (std::abs (*r.bpm - bpm) <= 0.01);
        if (o.gate == "ok" && o.snapped) CHECK (*o.bpm == *r.bpm);
        if (! r.phraseEvidence.empty()) CHECK (r.phraseEvidence == "phrase_seam");
    }
    // An excerpt of a loop (not a whole number of beats) and random hits: no phrase snap.
    const auto loop = syn::drumLoop (140, 8, 44100, 2, 21);
    const std::vector<float> excerpt (loop.begin() + 13000, loop.begin() + 13000 + 5 * 44100);
    const auto e = estimateTempo (excerpt.data(), (std::int64_t) excerpt.size(), 44100, v060);
    CHECK_FALSE (e.snapped);
    CHECK (e.phraseEvidence.empty());
    for (int k = 0; k < 4; ++k)
    {
        const auto x = syn::randomHits (3.0 + 0.5 * k, 44100, 10 + 4 * k, 950u + (std::uint32_t) k);
        const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v060);
        CHECK_FALSE (r.sparseLoop);
        CHECK (r.phraseEvidence.empty());
    }
    const auto d = estimateTempo (loop.data(), (std::int64_t) loop.size(), 44100);
    CHECK (d.method == std::string (tempoVersion));
    CHECK (d.phraseEvidence.empty());
}

TEST_CASE ("root-note/0.5.0: a refused wide Reese gets octave candidates; chords and noise get none; decisions as 0.4.0", "[ai-dsp][dsp-port]")
{
    // F-D27. Wide detuned saws: whatever the gate, the root is that of 0.4.0; on a refused gate the candidates hold the note
    // and its octaves, and the series evidence is recorded.
    for (int midi : { 33, 40, 45 })
        for (int nSaws : { 9, 11 })
        {
            const auto x = syn::detunedSaws (syn::midiHz (midi), 1.0, 48000, 36, nSaws);
            const auto a = estimateRootNote (x.data(), (std::int64_t) x.size(), 48000, true, RootNoteMethod::v040);
            const auto b = estimateRootNote (x.data(), (std::int64_t) x.size(), 48000, true, RootNoteMethod::v050);
            INFO ("MIDI " << midi << ", " << nSaws << " saws: gate " << b.gate);
            CHECK (b.method == std::string (rootNoteVersion050));
            CHECK (a.gate == b.gate);
            CHECK (a.rootMidi == b.rootMidi);
            if (b.gate == "atonal" || b.gate == "not_single_pitch")
            {
                CHECK_FALSE (b.rootMidi.has_value());
                REQUIRE (b.octaveCandidates.size() == 3);
                CHECK (b.octaveCandidates[0].midi == midi - 12);
                CHECK (b.octaveCandidates[1].midi == midi);
                CHECK (b.octaveCandidates[2].midi == midi + 12);
                CHECK (*b.seriesExplained >= 0.95);
                CHECK (*b.spectralFlatness < 0.05);
            }
            else
            {
                REQUIRE (a.octaveCandidates.size() == b.octaveCandidates.size());
                for (std::size_t i = 0; i < a.octaveCandidates.size(); ++i) CHECK (a.octaveCandidates[i].midi == b.octaveCandidates[i].midi);
                CHECK_FALSE (b.seriesHz.has_value());
            }
        }
    // Chords (three and four notes) and noise: refused without candidates.
    const auto chord = syn::mix ({ syn::detunedSaws (syn::midiHz (45), 1.0, 44100, 0, 1), syn::detunedSaws (syn::midiHz (48), 1.0, 44100, 0, 1),
                                   syn::detunedSaws (syn::midiHz (52), 1.0, 44100, 0, 1) });
    const auto nz = syn::noise (1.0, 44100, 7);
    for (const auto* x : { &chord, &nz })
    {
        const auto r = estimateRootNote (x->data(), (std::int64_t) x->size(), 44100, true, RootNoteMethod::v050);
        INFO ("gate " << r.gate);
        if (r.gate == "atonal" || r.gate == "not_single_pitch") CHECK (r.octaveCandidates.empty());
    }
    const auto dflt = estimateRootNote (chord.data(), (std::int64_t) chord.size(), 44100);
    CHECK (dflt.method == std::string (rootNoteVersion));
}

TEST_CASE ("key/0.6.0: chords that fit two scales and one detuned chord get no key; seven-note progressions keep theirs", "[ai-dsp][dsp-port]")
{
    // F-D24: a I-V-I-V vamp uses five pitch classes, which lie in the scales of two relative pairs (the tonic's and the
    // dominant's): no key (scale_ambiguous, or static_harmony when its segments all hold both chords).
    for (int tonic : { 2, 7 })
    {
        const auto v = syn::chordLoop ({ { tonic, false }, { (tonic + 7) % 12, false }, { tonic, false }, { (tonic + 7) % 12, false } }, 44100, false);
        const auto r = detectKey (v.data(), (std::int64_t) v.size(), 44100, KeyProfile::krumhansl, KeyMethod::v060);
        INFO ("I-V-I-V on " << tonic << ": gate " << r.gate << ", scale pairs " << r.scalePairs.size());
        CHECK (r.method == std::string (keyVersion060));
        CHECK (r.gate != "ok");
        CHECK (r.gate != "relative_ambiguous");
        CHECK_FALSE (r.tonic.has_value());
        CHECK (r.scalePairs.size() >= 2);
    }
    // A plain I-IV-V-I progression uses seven pitch classes: one pair's scale holds them, and the key is kept.
    for (int tonic : { 0, 5 })
    {
        const auto p = syn::progression (tonic, false, 44100, false);
        const auto r = detectKey (p.data(), (std::int64_t) p.size(), 44100, KeyProfile::krumhansl, KeyMethod::v060);
        INFO ("I-IV-V-I on " << tonic << ": gate " << r.gate);
        CHECK (r.scalePairs.size() == 1);
        CHECK (r.oneChord == false);
        CHECK (((r.gate == "ok" && r.tonic == tonic && r.minor == false)
                || (r.gate == "relative_ambiguous" && r.relativePair.size() == 2 && r.relativePair[0].tonic == tonic)));
    }
    // F-D12: one detuned chord (four notes, four saws each, +/-13 cents): no key.
    const auto chord = syn::mix ({ syn::detunedSaws (syn::midiHz (43), 3.4, 48000, 13, 4), syn::detunedSaws (syn::midiHz (47), 3.4, 48000, 13, 4),
                                   syn::detunedSaws (syn::midiHz (50), 3.4, 48000, 13, 4), syn::detunedSaws (syn::midiHz (54), 3.4, 48000, 13, 4) });
    const auto c = detectKey (chord.data(), (std::int64_t) chord.size(), 48000, KeyProfile::krumhansl, KeyMethod::v060);
    INFO ("detuned G maj7: gate " << c.gate);
    CHECK (c.gate != "ok");
    CHECK (c.gate != "relative_ambiguous");
    // key/0.5.0 is unchanged: no scale pairs, no one-chord test; the default stays key/0.3.0 (E-116).
    const auto p = syn::progression (0, false, 44100, false);
    const auto o = detectKey (p.data(), (std::int64_t) p.size(), 44100, KeyProfile::krumhansl, KeyMethod::v050);
    CHECK (o.scalePairs.empty());
    CHECK_FALSE (o.oneChord.has_value());
    CHECK (detectKey (p.data(), (std::int64_t) p.size(), 44100).method == std::string (keyVersion));
}

TEST_CASE ("root-note/0.6.0: a measured pitch that is a harmonic of one detuned series is withdrawn; clean tones are unchanged", "[ai-dsp][dsp-port]")
{
    // F-D29. Wide detuned saws: whatever is measured, 0.6.0 never reports a root or pitch class other than the note's.
    // A withdrawn third or fifth harmonic is series_harmonic with the candidates of the series' centre.
    for (int midi : { 37, 43, 48 })
        for (auto [nSaws, cents] : { std::pair<int, double> { 12, 40.0 }, std::pair<int, double> { 8, 33.0 } })
        {
            const auto x = syn::detunedSaws (syn::midiHz (midi), 1.1, 44100, cents, nSaws);
            const auto b = estimateRootNote (x.data(), (std::int64_t) x.size(), 44100, true, RootNoteMethod::v060);
            INFO ("MIDI " << midi << ", " << nSaws << " saws: gate " << b.gate << ", root " << (b.rootMidi ? *b.rootMidi : -1));
            CHECK (b.method == std::string (rootNoteVersion060));
            if (b.gate == "ok") CHECK (b.rootMidi == midi);
            if (b.gate == "octave_ambiguous") CHECK (b.pitchClass == midi % 12);
            if (b.gate == "series_harmonic")
            {
                CHECK_FALSE (b.rootMidi.has_value());
                CHECK_FALSE (b.pitchClass.has_value());
                REQUIRE (b.octaveCandidates.size() == 3);
                CHECK (b.octaveCandidates[1].midi == midi);
            }
        }
    for (int midi : { 35, 45 })
    {
        const auto x = syn::additive (syn::midiHz (midi), 1.1, 48000, syn::sawAmps (30));
        const auto a = estimateRootNote (x.data(), (std::int64_t) x.size(), 48000, true, RootNoteMethod::v050);
        const auto b = estimateRootNote (x.data(), (std::int64_t) x.size(), 48000, true, RootNoteMethod::v060);
        CHECK (a.gate == b.gate);
        CHECK (a.rootMidi == b.rootMidi);
        CHECK (b.rootMidi == midi);
    }
}

TEST_CASE ("tempo/0.7.0: loops keep their exact snap; excerpts cut off the grid lose a wrong one; no snap is added", "[ai-dsp][dsp-port]")
{
    TempoSettings v060, v070;
    v060.method = TempoMethod::v060;
    v070.method = TempoMethod::v070;
    // Loops trimmed to their grid: as 0.6.0, and the hits are on the grid.
    for (int pattern : { 0, 1, 2 })
        for (double bpm : { 128.0, 165.0, 172.0 })
        {
            const auto x = syn::drumLoop (bpm, 2, 44100, pattern, 300u + (std::uint32_t) pattern);
            const auto a = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v060);
            const auto b = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v070);
            INFO ("pattern " << pattern << ", " << bpm << " BPM: 0.6.0 snapped " << a.snapped << ", 0.7.0 snapped " << b.snapped);
            CHECK (b.method == std::string (tempoVersion070));
            CHECK (a.gate == b.gate);
            CHECK (a.snapped == b.snapped);
            CHECK (a.bpm == b.bpm);
            CHECK_FALSE (b.snapVetoed);
            if (b.snapped) { REQUIRE (b.gridPhase.has_value()); CHECK (std::abs (*b.gridPhase) <= 0.020); }
        }
    // Excerpts of an 8-bar loop starting half a 16th note into a step, cut 0.1 to 0.3 % away from a whole number of beats:
    // a snap would be a wrong exact tempo (F-D28). 0.7.0 only ever removes a snap, and removes the wrong ones it sees.
    int removed = 0;
    for (int pattern : { 1, 2, 0 })
        for (double e : { 0.001, 0.002, -0.003 })
        {
            const double bpm = 165.0, step = 15.0 / bpm;
            const auto loop = syn::drumLoop (bpm, 8, 44100, pattern, 400u + (std::uint32_t) pattern);
            const auto off = (std::size_t) std::llround ((5.5 * step) * 44100);
            const auto len = (std::size_t) std::llround (16 * 60.0 / bpm * (1 + e) * 44100);
            const std::vector<float> x (loop.begin() + (std::ptrdiff_t) off, loop.begin() + (std::ptrdiff_t) (off + len));
            const auto a = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v060);
            const auto b = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v070);
            INFO ("pattern " << pattern << ", e " << e << ": 0.6.0 snapped " << a.snapped << ", 0.7.0 snapped " << b.snapped << " vetoed " << b.snapVetoed);
            if (b.snapped) { CHECK (a.snapped); CHECK (a.bpm == b.bpm); }
            if (a.snapped && ! b.snapped)
            {
                ++removed;
                CHECK (b.snapVetoed);
                REQUIRE (b.gridPhase.has_value());
                CHECK (std::abs (*b.gridPhase) > 0.020);
                CHECK (b.bpm == a.unsnappedBpm);
            }
        }
    CHECK (removed > 0);
    const auto loop = syn::drumLoop (165.0, 2, 44100, 1, 300u);
    CHECK (estimateTempo (loop.data(), (std::int64_t) loop.size(), 44100).method == std::string (tempoVersion));   // default 0.4.0 (E-116)
}

// SV-BETA-007. Synthetic drums only: what these show is that the rule does what it says, not real-world accuracy.
TEST_CASE ("tempo/0.8.0: a one-bar loop under 2 s gets its tempo; length alone gives none; from 2 s it is tempo/0.4.0 bit for bit", "[ai-dsp][dsp-port][short-loop]")
{
    TempoSettings s;
    s.method = TempoMethod::v080;
    auto run = [&] (const std::vector<float>& x, const TempoSettings& t) { return estimateTempo (x.data(), (std::int64_t) x.size(), 44100, t); };
    for (double bpm : { 125.0, 140.0, 174.0 })
    {
        const auto x = syn::drumLoop (bpm, 1, 44100, 0, 980);       // kick, snare on 2 and 4, hats
        INFO ("one bar at " << bpm);
        CHECK (run (x, {}).gate == "too_short");                    // what the app's method answers
        const auto r = run (x, s);
        CHECK (r.method == std::string ("tempo/0.8.0"));
        CHECK (r.gate == "ok");
        REQUIRE (r.bpm);
        CHECK (std::abs (*r.bpm - bpm) <= 0.01);
        REQUIRE (r.candidates.size() == 2);
        CHECK (std::abs (r.candidates[0].bpm - bpm / 2) <= 0.01);   // the half stays visible
    }
    // the same lengths without the evidence: noise, silence, a tone, hits at random times
    const double bar = 240.0 / 140.0;
    CHECK_FALSE (run (syn::noise (bar, 44100, 981), s).bpm);
    CHECK_FALSE (run (std::vector<float> ((std::size_t) (bar * 44100), 0.0f), s).bpm);
    CHECK (run (std::vector<float> ((std::size_t) (bar * 44100), 0.0f), s).gate == "silent");
    for (std::uint32_t k = 0; k < 8; ++k)
    {
        const auto r = run (syn::randomHits (bar, 44100, 8, 990 + k), s);
        INFO ("random hits " << k << ": " << r.gate);
        CHECK_FALSE (r.bpm);
    }
    CHECK (run (syn::drumLoop (140, 1, 44100, 0, 982), { 88.0, true, TempoMethod::v040 }).gate == "too_short");
    CHECK (run (std::vector<float> (4410, 0.1f), s).gate == "too_short");      // 0.1 s cannot be a bar at 118 to 200 BPM
    // the longer path
    for (int pattern = 0; pattern < 8; ++pattern)
        for (int bars : { 2, 4 })
        {
            const auto x = syn::drumLoop (120 + 7 * pattern, bars, 44100, pattern, 983);
            const auto a = run (x, {}), b = run (x, s);
            CHECK (a.gate == b.gate);
            CHECK (a.bpm == b.bpm);
            CHECK (a.score == b.score);
            CHECK (a.familyScore == b.familyScore);
            CHECK (a.unsnappedBpm == b.unsnappedBpm);
            CHECK (a.seamCorrelation == b.seamCorrelation);
            CHECK (a.snapped == b.snapped);
            REQUIRE (a.candidates.size() == b.candidates.size());
            for (std::size_t i = 0; i < a.candidates.size(); ++i) CHECK ((a.candidates[i].bpm == b.candidates[i].bpm && a.candidates[i].salience == b.candidates[i].salience));
        }
    CHECK (suggestionTempoMethod == TempoMethod::v040);             // not the app's method until the reviewer has decided
    CHECK (std::string (suggestionTempoVersion) == "tempo/0.4.0");
}
