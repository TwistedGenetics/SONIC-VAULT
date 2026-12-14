// Validation report of the C++ DSP ports (tempo/0.4.0, key/0.3.0, octave-check/0.2.0, root-note/0.3.0) against analytic
// references: every expected value is a parameter of a fixture generated here (Synth.h, written independently
// of the Python generators). Printed as a Markdown table; each row is PASS, FAIL or ERROR (a missing value is
// ERROR, never PASS). Exit status 1 when any row is not PASS. Stream D. Not an accuracy claim about real
// sample libraries.
#include "Synth.h"
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_RootNote.h"
#include "sv/analysis/ml_Tempo.h"
#include "sv/analysis/ml_WrittenNote.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

using namespace sv::analysis::ml;
namespace syn = sv::test::aidsp;

namespace {
struct Row { std::string id, quantity, reference, measured, tolerance, status; bool gating = true; std::string note; };
std::vector<Row> rows;
const char* patternNames[4] = { "four_floor", "two_step", "break", "half_time" };
const char* pcNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

std::string fmt (double v, int digits = 4)
{
    char b[64];
    std::snprintf (b, sizeof b, "%.*f", digits, v);
    return b;
}
void add (std::string id, std::string q, std::string ref, std::optional<std::string> got, std::string tol, bool ok)
{
    rows.push_back ({ std::move (id), std::move (q), std::move (ref), got ? *got : "(missing)", std::move (tol), ! got ? "ERROR" : ok ? "PASS" : "FAIL", true, {} });
}
/** A characterisation row: reported, never gating. Used only for probes of a finding that the Python validation
    shows as open (the role follows the finding's status, decided before the row's result is known), with the
    finding named in the note. */
void characterise (std::string id, std::string q, std::string ref, std::optional<std::string> got, std::string tol, bool ok, std::string note)
{
    add (std::move (id), std::move (q), std::move (ref), std::move (got), std::move (tol), ok);
    rows.back().gating = false;
    rows.back().note = std::move (note);
}
} // namespace

int main()
{
    const auto t0 = std::chrono::steady_clock::now();
    // Tempo: trimmed loops (exact tempo, snapped), swung excerpts (Accuracy 1), gates.
    std::uint32_t seed = 100;
    for (double rate : { 44100.0, 48000.0 })
        for (double bpm : { 96.0, 128.0, 140.0, 170.0, 174.0 })
            for (int p = 0; p < 4; ++p)
                for (int bars : { 2, 4 })
                {
                    const auto x = syn::drumLoop (bpm, bars, rate, p, ++seed);
                    const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), rate);
                    const bool ok = r.gate == "ok" && r.bpm && r.snapped && std::abs (*r.bpm - bpm) <= 0.01;
                    add ("CPP-TEMPO-LOOP-" + fmt (bpm, 0) + "-" + patternNames[p] + "-" + std::to_string (bars) + "bar-" + fmt (rate, 0),
                         "BPM of a trimmed loop", fmt (bpm, 2), r.bpm ? std::optional<std::string> (fmt (*r.bpm) + (r.snapped ? " snapped" : " not snapped")) : std::nullopt,
                         "+/- 0.01, snapped", ok);
                }
    for (double bpm : { 100.0, 140.0, 172.0 })
        for (int p : { 1, 2 })
        {
            const auto loop = syn::drumLoop (bpm, 8, 44100, p, ++seed, 0.12);
            const std::vector<float> ex (loop.begin() + 9000, loop.begin() + 9000 + (std::ptrdiff_t) (4.6 * 44100));
            const auto r = estimateTempo (ex.data(), (std::int64_t) ex.size(), 44100);
            const bool ok = r.gate == "ok" && r.bpm && ! r.snapped && std::abs (*r.bpm - bpm) <= 0.04 * bpm;
            add ("CPP-TEMPO-EXCERPT-" + fmt (bpm, 0) + "-" + patternNames[p], "BPM of a swung 4.6 s excerpt", fmt (bpm, 2),
                 r.bpm ? std::optional<std::string> (fmt (*r.bpm) + (r.snapped ? " snapped" : "")) : std::optional<std::string> ("gate " + r.gate), "Accuracy 1 (4 %), not snapped", ok);
        }
    // tempo/0.3.1. Roles decided before the first run: 2-bar half-time loops with off-beat kicks and 8th-note hats are
    // gating (F-D14: dnb 2/2, fresh4 HT2 28/28 with 0.3.1); short excerpts are characterisation (F-D7 is only partly
    // fixed: fresh4 EXC 21/24, fresh5 EXC 19/24).
    for (int p : { 4, 5 })
        for (double bpm : { 160.0, 165.0, 170.0, 174.0 })
            for (double rate : { 44100.0, 48000.0 })
            {
                const auto x = syn::drumLoop (bpm, 2, rate, p, ++seed);
                const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), rate);
                const bool ok = r.gate == "ok" && r.bpm && r.snapped && std::abs (*r.bpm - bpm) <= 0.01;
                add ("CPP-TEMPO31-HT2-p" + std::to_string (p) + "-" + fmt (bpm, 0) + "-" + fmt (rate, 0), "BPM of a 2-bar half-time loop (off-beat kicks)",
                     fmt (bpm, 2), r.bpm ? std::optional<std::string> (fmt (*r.bpm) + (r.snapped ? " snapped" : " not snapped")) : std::optional<std::string> ("gate " + r.gate),
                     "+/- 0.01, snapped", ok);
            }
    {
        int i = 0;
        for (auto [p, bpm] : { std::pair { 2, 92.0 }, std::pair { 2, 96.0 }, std::pair { 2, 100.0 }, std::pair { 2, 104.0 }, std::pair { 1, 110.0 }, std::pair { 1, 118.0 } })
        {
            const auto loop = syn::drumLoop (bpm, 8, 44100, p, ++seed, 0.06);
            const auto a = (std::ptrdiff_t) ((0.15 + 0.1 * i) * 44100), len = (std::ptrdiff_t) ((2.6 + 0.15 * i) * 44100);
            const std::vector<float> ex (loop.begin() + a, loop.begin() + a + len);
            const auto r = estimateTempo (ex.data(), (std::int64_t) ex.size(), 44100);
            characterise ("CPP-TEMPO31-EXC-" + std::string (patternNames[p]) + "-" + fmt (bpm, 0), "BPM of a short excerpt (" + fmt (len / 44100.0, 2) + " s)",
                          fmt (bpm, 2), std::optional<std::string> (r.bpm ? fmt (*r.bpm) + (r.halfBeat ? " (half-beat)" : "") : "gate " + r.gate),
                          "Accuracy 1 (4 %)", r.bpm && std::abs (*r.bpm - bpm) <= 0.04 * bpm,
                          "F-D7 is partly fixed (fresh4 EXC 21/24, fresh5 EXC 19/24 with tempo/0.3.1-proto)");
            ++i;
        }
    }
    // tempo/0.4.0. Roles decided before the first run: sparse half-time loops (kick and snare only) are
    // characterisation (F-D22 is partly fixed: fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto); random
    // drum hits are gating for the claim that the sparse-loop test does not accept them (the gate outcome is shown).
    for (int p : { 6, 7 })
        for (double bpm : { 160.0, 166.0, 171.0, 174.0 })
            for (int bars : { 2, 4 })
            {
                const auto x = syn::drumLoop (bpm, bars, 44100, p, ++seed);
                const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100);
                characterise ("CPP-TEMPO40-SPARSE-p" + std::to_string (p) + "-" + fmt (bpm, 0) + "-" + std::to_string (bars) + "bar",
                              "BPM of a sparse half-time loop (kick and snare only)", fmt (bpm, 2),
                              std::optional<std::string> (r.bpm ? fmt (*r.bpm) + (r.sparseLoop ? " (sparse loop)" : "") : "gate " + r.gate),
                              "+/- 0.01, snapped", r.gate == "ok" && r.bpm && r.snapped && std::abs (*r.bpm - bpm) <= 0.01,
                              "F-D22 is partly fixed (fresh5 HT2 20/32, fresh6 SPARSE2 35/36 with tempo/0.4.0-proto)");
            }
    for (int k = 0; k < 10; ++k)
    {
        const auto x = syn::randomHits (2.4 + 0.4 * k, 44100, 8 + 3 * k, 700u + (std::uint32_t) k);
        const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100);
        add ("CPP-TEMPO40-RANDOMHITS-" + std::to_string (k), "the sparse-loop test does not accept random hits", "not a sparse loop",
             std::optional<std::string> ((r.sparseLoop ? "sparse loop " : "gate ") + r.gate + (r.bpm ? " " + fmt (*r.bpm) : "")), "sparseLoop false",
             ! r.sparseLoop);
    }
    {
        const auto nz = syn::noise (4.0, 44100, 77);
        const auto r = estimateTempo (nz.data(), (std::int64_t) nz.size(), 44100);
        add ("CPP-TEMPO-GATE-noise", "gate", "not ok", std::optional<std::string> (r.gate), "any gate except ok", r.gate != "ok");
        std::vector<float> silence (3 * 44100, 0.0f);
        const auto s = estimateTempo (silence.data(), (std::int64_t) silence.size(), 44100);
        add ("CPP-TEMPO-GATE-silence", "gate", "silent", std::optional<std::string> (s.gate), "exact", s.gate == "silent");
    }

    // Key: I-IV-V-I in all 24 keys, saw at 44.1 kHz and square at 48 kHz; gates.
    for (int tonic = 0; tonic < 12; ++tonic)
        for (bool minor : { false, true })
            for (auto [rate, square] : { std::pair { 44100.0, false }, std::pair { 48000.0, true } })
            {
                const auto x = syn::progression (tonic, minor, rate, square);
                const auto r = detectKey (x.data(), (std::int64_t) x.size(), rate);
                const std::string ref = std::string (pcNames[tonic]) + (minor ? " minor" : " major");
                add ("CPP-KEY-" + std::string (pcNames[tonic]) + (minor ? "-minor-" : "-major-") + (square ? "square-" : "saw-") + fmt (rate, 0),
                     "key of an I-IV-V-I progression", ref, std::optional<std::string> (r.gate == "ok" ? r.name() : "gate " + r.gate), "exact",
                     r.gate == "ok" && r.name() == ref);
            }
    {
        const auto drums = syn::drumLoop (168, 2, 44100, 2, 501);
        const auto d = detectKey (drums.data(), (std::int64_t) drums.size(), 44100);
        add ("CPP-KEY-GATE-drums", "gate", "no key", std::optional<std::string> (d.gate), "any gate except ok", d.gate != "ok");
        const auto nz = syn::noise (3.0, 44100, 502);
        const auto n = detectKey (nz.data(), (std::int64_t) nz.size(), 44100);
        add ("CPP-KEY-GATE-noise", "gate", "no key", std::optional<std::string> (n.gate), "any gate except ok", n.gate != "ok");
        const auto note = syn::additive (220.0, 3.0, 44100, syn::sawAmps (20));
        const auto s = detectKey (note.data(), (std::int64_t) note.size(), 44100);
        add ("CPP-KEY-GATE-single-note", "gate", "no key", std::optional<std::string> (s.gate), "any gate except ok", s.gate != "ok");
    }

    // key/0.3.0: natural-minor i-VI-III-VII loops (opening bass, F-D11) and single detuned notes (single
    // harmonic series, F-D12). The single-note rows are gating (Review 02, E-115): they were first written as
    // gating, made characterisation after one failed (fourth increment), and are restored. A failure here is
    // the open finding F-D12 and is reported as a failure.
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        const auto x = syn::chordLoop ({ { tonic, true }, { (tonic + 8) % 12, false }, { (tonic + 3) % 12, false }, { (tonic + 10) % 12, false } },
                                       tonic % 2 ? 48000.0 : 44100.0, tonic % 3 == 0);
        const auto r = detectKey (x.data(), (std::int64_t) x.size(), tonic % 2 ? 48000.0 : 44100.0);
        const std::string ref = std::string (pcNames[tonic]) + " minor";
        add ("CPP-KEY3-AEOLIAN-" + std::string (pcNames[tonic]) + "-i-VI-III-VII", "key of a natural-minor loop starting on i", ref,
             std::optional<std::string> (r.gate == "ok" ? r.name() + " (" + r.tonicEvidence + ")" : "gate " + r.gate), "exact", r.gate == "ok" && r.name() == ref);
    }
    for (int midi : { 26, 29, 33, 38 })
        for (auto [saws, cents] : { std::pair { 3, 10.0 }, std::pair { 5, 20.0 }, std::pair { 7, 25.0 } })
        {
            const auto x = syn::detunedSaws (syn::midiHz (midi), 3.0, 44100, cents, saws);
            const auto r = detectKey (x.data(), (std::int64_t) x.size(), 44100);
            add ("CPP-KEY3-SINGLE-reese-" + std::to_string (midi) + "-" + std::to_string (saws) + "saws-" + fmt (cents, 0) + "c", "a single detuned note has no key",
                 "no key", std::optional<std::string> (r.gate == "ok" ? "ok: " + r.name() : r.gate + (r.singleSeries && *r.singleSeries ? " (single series)" : "")),
                 "any gate except ok", r.gate != "ok");
        }

    // Octave check: the true f0, twice it and half of it, for three timbres; weak fundamentals; octave stacks.
    for (int timbre = 0; timbre < 3; ++timbre)
        for (int midi : { 28, 40, 52, 64, 76 })
        {
            const double f = syn::midiHz (midi + 0.05);
            const auto amps = timbre == 0 ? syn::sawAmps (40) : timbre == 1 ? syn::squareAmps (40) : std::vector<double> { 1.0 };
            const auto x = syn::additive (f, 0.5, 44100, amps);
            const char* tname = timbre == 0 ? "saw" : timbre == 1 ? "square" : "sine";
            for (auto [tag, g, expect] : { std::tuple { "true", f, "consistent" }, std::tuple { "x2", 2 * f, "suspect_high" }, std::tuple { "half", f / 2, "suspect_low" } })
            {
                const auto r = checkOctave (x.data(), (std::int64_t) x.size(), 44100, g);
                add (std::string ("CPP-OCT-") + tname + "-" + std::to_string (midi) + "-" + tag, "verdict for f0 = " + std::string (tag), expect,
                     std::optional<std::string> (r.verdict), "exact", r.verdict == expect);
            }
        }
    for (double f : { 36.71, 55.0, 73.42 })
        for (double db : { -15.0, -25.0 })
        {
            const auto x = syn::additive (f, 0.8, 44100, { std::pow (10.0, db / 20.0), 1.0 });
            const auto r = checkOctave (x.data(), (std::int64_t) x.size(), 44100, 2 * f);
            add ("CPP-OCT-WEAK-" + fmt (f, 2) + "-" + fmt (db, 0) + "dB", "verdict for the dominant 2nd harmonic", "weak_fundamental",
                 std::optional<std::string> (r.verdict), "exact", r.verdict == "weak_fundamental");
        }
    for (int pc : { 0, 5, 9 })
    {
        const auto x = syn::shepard (pc, 0.6, 44100);
        const auto r = checkOctave (x.data(), (std::int64_t) x.size(), 44100, syn::midiHz (60 + pc));
        add (std::string ("CPP-OCT-SHEPARD-") + pcNames[pc], "verdict for an octave stack", "ambiguous", std::optional<std::string> (r.verdict), "exact", r.verdict == "ambiguous");
    }

    // Root note (root-note/0.3.0 with pitch-track/0.2.0 and polyphony/0.2.0).
    auto rootRow = [&] (const std::string& id, const std::string& what, const std::vector<float>& x, double rate, int midi, std::optional<double> cents)
    {
        const auto r = estimateRootNote (x.data(), (std::int64_t) x.size(), rate);
        const bool rootOk = r.gate == "ok" && r.rootMidi == midi;
        const bool centsOk = ! cents || (r.cents && std::abs (*r.cents - *cents) <= 5.0);
        std::string got = r.gate == "ok" && r.rootMidi ? std::to_string (*r.rootMidi) + (r.cents ? " (" + fmt (*r.cents, 2) + " c)" : "") : "gate " + r.gate;
        add (id, what, std::to_string (midi) + (cents ? " (" + fmt (*cents, 2) + " c)" : ""), std::optional<std::string> (got),
             cents ? "exact MIDI, cents +/- 5" : "exact MIDI", rootOk && centsOk);
    };
    for (int timbre = 0; timbre < 3; ++timbre)
        for (int midi = 24; midi <= 84; midi += 6)
        {
            const char* tname = timbre == 0 ? "saw" : timbre == 1 ? "square" : "sine";
            const auto amps = timbre == 0 ? syn::sawAmps (40) : timbre == 1 ? syn::squareAmps (40) : std::vector<double> { 1.0 };
            for (double rate : { 44100.0, 48000.0 })
            {
                if (rate == 48000.0 && timbre != 0) continue;
                const auto x = syn::additive (syn::midiHz (midi + 0.23), 0.7, rate, amps);
                rootRow (std::string ("CPP-ROOT-") + tname + "-" + std::to_string (midi) + "-" + fmt (rate, 0), "root and cents of a steady tone",
                         x, rate, midi, 23.0);
            }
        }
    for (int midi : { 26, 31, 38 })
        for (int saws : { 3, 5, 7 })
        {
            const auto x = syn::detunedSaws (syn::midiHz (midi), 1.0, 44100, 15, saws);
            rootRow ("CPP-ROOT-REESE-" + std::to_string (midi) + "-" + std::to_string (saws) + "saws", "root of a Reese (+/- 15 cents)", x, 44100, midi, std::nullopt);
            rootRow ("CPP-ROOT-REESE-" + std::to_string (midi) + "-" + std::to_string (saws) + "saws-lp400", "root of a Reese low-passed at 400 Hz",
                     syn::lowpass2 (x, 44100, 400.0), 44100, midi, std::nullopt);
        }
    for (int midi : { 28, 31, 36 })
        for (int up : { 12, 24 })
            rootRow ("CPP-ROOT-808-" + std::to_string (midi) + "-up" + std::to_string (up), "held note after an 808 drop (tau 50 ms)",
                     syn::glide808 (syn::midiHz (midi + up), syn::midiHz (midi), 1.4, 44100, 0.05), 44100, midi, std::nullopt);
    for (int midi : { 40, 52 })
        rootRow ("CPP-ROOT-SETTLE-" + std::to_string (midi), "held note after a +7 semitone attack (tau 40 ms)",
                 syn::settlingSaw (syn::midiHz (midi), 1.0, 44100, 7.0, 0.04), 44100, midi, std::nullopt);
    rootRow ("CPP-ROOT-LONG-40", "root of a 6 s note (first 4 s analysed)", syn::additive (syn::midiHz (40), 6.0, 44100, syn::sawAmps (30)), 44100, 40, std::nullopt);
    {
        auto gateRow = [&] (const std::string& id, const std::string& what, const std::vector<float>& x, const std::string& expect)
        {
            const auto r = estimateRootNote (x.data(), (std::int64_t) x.size(), 44100);
            add (id, what, expect, std::optional<std::string> (r.gate + (r.pitchClass ? " pc " + std::to_string (*r.pitchClass) : "")), "exact gate",
                 r.gate == expect);
        };
        gateRow ("CPP-ROOT-GATE-weak-fundamental", "41.2 Hz 20 dB under its 2nd harmonic: pitch class, no octave", syn::additive (41.2, 0.8, 44100, { 0.1, 1.0 }), "octave_ambiguous");
        gateRow ("CPP-ROOT-GATE-power-chord", "C3 + G3 (saw)", syn::mix ({ syn::additive (syn::midiHz (48), 1.0, 44100, syn::sawAmps (20)),
                                                                            syn::additive (syn::midiHz (55), 1.0, 44100, syn::sawAmps (20)) }), "not_single_pitch");
        gateRow ("CPP-ROOT-GATE-noise", "white noise", syn::noise (1.0, 44100, 31), "atonal");
        gateRow ("CPP-ROOT-GATE-silence", "silence", std::vector<float> (44100, 0.0f), "silent");
        gateRow ("CPP-ROOT-GATE-60ms", "a 60 ms tone", syn::additive (220.0, 0.06, 44100, syn::sawAmps (10)), "too_short");
        const auto chord = syn::mix ({ syn::additive (syn::midiHz (57), 1.0, 44100, syn::sawAmps (20)), syn::additive (syn::midiHz (60), 1.0, 44100, syn::sawAmps (20)),
                                       syn::additive (syn::midiHz (64), 1.0, 44100, syn::sawAmps (20)) });
        const auto r = estimateRootNote (chord.data(), (std::int64_t) chord.size(), 44100);
        add ("CPP-ROOT-GATE-minor-triad", "A minor triad: no single root", "any gate except ok", std::optional<std::string> (r.gate), "gate not ok", r.gate != "ok");
    }

    // Eighth increment: the Review 02 versions (selectable; the C++ defaults are unchanged, E-116). Roles set before the
    // first run: every row below is gating except where characterise() says why.
    {
        // key/0.4.0: a loop and its rotation get the same answer, and it is never a wrong key (the minor key, or the
        // relative pair holding it); single detuned notes get no key (the same notes as CPP-KEY3-SINGLE).
        auto keyText = [] (const KeyResult& r)
        {
            if (r.gate == "ok") return r.name() + " (" + r.tonicEvidence + ")";
            if (r.gate == "relative_ambiguous" && r.relativePair.size() == 2)
                return "pair " + std::string (pcNames[r.relativePair[0].tonic]) + " major / " + std::string (pcNames[r.relativePair[1].tonic]) + " minor";
            return "gate " + r.gate;
        };
        for (int tonic = 0; tonic < 12; ++tonic)
        {
            const double rate = tonic % 2 ? 48000.0 : 44100.0;
            const bool square = tonic % 3 == 0;
            const auto a = syn::chordLoop ({ { tonic, true }, { (tonic + 8) % 12, false }, { (tonic + 3) % 12, false }, { (tonic + 10) % 12, false } }, rate, square);
            const auto b = syn::chordLoop ({ { (tonic + 3) % 12, false }, { (tonic + 10) % 12, false }, { tonic, true }, { (tonic + 8) % 12, false } }, rate, square);
            const auto ra = detectKey (a.data(), (std::int64_t) a.size(), rate, KeyProfile::krumhansl, KeyMethod::v040);
            const auto rb = detectKey (b.data(), (std::int64_t) b.size(), rate, KeyProfile::krumhansl, KeyMethod::v040);
            const std::string ta = keyText (ra), tb = keyText (rb);
            add ("CPP-KEY4-ROTATION-" + std::string (pcNames[tonic]), "i-VI-III-VII and the same chords from III: the same answer", "equal",
                 std::optional<std::string> (ta + " | " + tb), "identical gate and key", ra.gate == rb.gate && ra.tonic == rb.tonic && ra.minor == rb.minor);
            const bool right = ra.gate == "ok" && ra.tonic == tonic && ra.minor == true;
            const bool pair = ra.gate == "relative_ambiguous" && ra.relativePair.size() == 2 && ra.relativePair[1].tonic == tonic && ra.relativePair[0].tonic == (tonic + 3) % 12;
            const bool wrong = (ra.gate == "ok" && ! right) || (ra.gate == "relative_ambiguous" && ! pair);
            add ("CPP-KEY4-AEOLIAN-" + std::string (pcNames[tonic]), "natural-minor loop from i: no wrong key",
                 std::string (pcNames[tonic]) + " minor, or the pair", std::optional<std::string> (ta), "not a wrong key", ! wrong);
            // i-VI-i-VII: the minor tonic is the bass twice as long as anything else; whether the bass decides is reported.
            const auto c = syn::chordLoop ({ { tonic, true }, { (tonic + 8) % 12, false }, { tonic, true }, { (tonic + 10) % 12, false } }, rate, square);
            const auto rc = detectKey (c.data(), (std::int64_t) c.size(), rate, KeyProfile::krumhansl, KeyMethod::v040);
            const bool cRight = rc.gate == "ok" && rc.tonic == tonic && rc.minor == true;
            const bool cPair = rc.gate == "relative_ambiguous" && rc.relativePair.size() == 2 && rc.relativePair[1].tonic == tonic;
            add ("CPP-KEY4-TONICBASS-" + std::string (pcNames[tonic]), "i-VI-i-VII: no wrong key", std::string (pcNames[tonic]) + " minor, or the pair",
                 std::optional<std::string> (keyText (rc)), "not a wrong key", cRight || cPair || (rc.gate != "ok" && rc.gate != "relative_ambiguous"));
            characterise ("CPP-KEY4-TONICBASS-DECIDED-" + std::string (pcNames[tonic]), "i-VI-i-VII: the bass decides the pair", std::string (pcNames[tonic]) + " minor (bass)",
                          std::optional<std::string> (keyText (rc)), "decided, right", cRight, "how often the pair is decided is a property of the method, not a fault");
        }
        for (int midi : { 26, 29, 33, 38 })
            for (auto [saws, cents] : { std::pair { 3, 10.0 }, std::pair { 5, 20.0 }, std::pair { 7, 25.0 } })
            {
                const auto x = syn::detunedSaws (syn::midiHz (midi), 3.0, 44100, cents, saws);
                const auto r = detectKey (x.data(), (std::int64_t) x.size(), 44100, KeyProfile::krumhansl, KeyMethod::v040);
                add ("CPP-KEY4-SINGLE-reese-" + std::to_string (midi) + "-" + std::to_string (saws) + "saws-" + fmt (cents, 0) + "c", "a single detuned note has no key (key/0.4.0)",
                     "no key", std::optional<std::string> (r.gate == "ok" ? "ok: " + r.name() : r.gate), "any gate except ok or relative_ambiguous",
                     r.gate != "ok" && r.gate != "relative_ambiguous");
            }

        // tempo/0.4.1: three equally spaced hits (cut or faded) get no tempo; trimmed loops keep their tempo, with the
        // alternatives of the reported tempo.
        TempoSettings v041;
        v041.method = TempoMethod::v041;
        std::uint32_t hs = 900;
        for (int which : { 0, 1 })
            for (double spacing : { 0.3, 0.45, 0.6 })
                for (bool faded : { false, true })
                {
                    const double rate = faded ? 48000.0 : 44100.0;
                    const auto x = syn::evenHits (3, spacing, rate, which, faded, ++hs);
                    const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), rate, v041);
                    add ("CPP-TEMPO41-THREEHITS-" + std::string (which == 0 ? "kick" : "snare") + "-" + fmt (spacing, 2) + "s-" + (faded ? "faded" : "cut"),
                         "three equally spaced hits: no tempo", "no tempo",
                         std::optional<std::string> (r.gate == "ok" ? fmt (*r.bpm, 2) + " BPM" : r.gate + (r.hits ? ", hits " + std::to_string (*r.hits) : "")),
                         "any gate except ok", r.gate != "ok");
                }
        for (int count : { 4, 5 })
        {
            const auto x = syn::evenHits (count, 0.4, 44100, 0, false, 950 + (std::uint32_t) count);
            const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v041);
            characterise ("CPP-TEMPO41-HITS-" + std::to_string (count), std::to_string (count) + " equally spaced kicks", "reported only",
                          std::optional<std::string> (r.gate == "ok" ? fmt (*r.bpm, 2) + " BPM" : r.gate), "-", true,
                          "four or five hits keep a tempo under 0.4.1 (E-116), for the reviewer");
        }
        std::uint32_t ls = 960;
        for (double bpm : { 128.0, 170.0, 174.0 })
            for (int p : { 0, 1, 2, 3, 6, 7 })
            {
                const auto x = syn::drumLoop (bpm, 4, 44100, p, ++ls);
                const auto r = estimateTempo (x.data(), (std::int64_t) x.size(), 44100, v041);
                const bool ok = r.gate == "ok" && r.bpm && r.snapped && std::abs (*r.bpm - bpm) <= 0.01;
                add ("CPP-TEMPO41-LOOP-" + fmt (bpm, 0) + "-p" + std::to_string (p), "BPM of a trimmed 4-bar loop (tempo/0.4.1)", fmt (bpm, 2),
                     std::optional<std::string> (r.gate == "ok" ? fmt (*r.bpm, 4) + (r.snapped ? " snapped" : "") : "gate " + r.gate), "+/- 0.01, snapped", ok);
                const bool alt = r.gate == "ok" && r.candidates.size() == 3 && std::abs (r.candidates[0].bpm - *r.bpm / 2.0) <= 1e-9
                                 && std::abs (r.candidates[2].bpm - *r.bpm * 2.0) <= 1e-9;
                add ("CPP-TEMPO41-ALT-" + fmt (bpm, 0) + "-p" + std::to_string (p), "half-time and double-time alternatives of the reported tempo",
                     "T/2 and 2T", std::optional<std::string> (r.candidates.size() == 3 ? fmt (r.candidates[0].bpm, 3) + ", " + fmt (r.candidates[2].bpm, 3) : "none"),
                     "within 1e-9 BPM", alt);
            }

        // root-note/0.4.0: the written note and both neighbouring octaves among the candidates, for weak-fundamental tones
        // and Reese basses; every decision as root-note/0.3.0.
        auto rootRows = [&] (const std::string& id, const std::string& what, const std::vector<float>& x, double rate, int midi)
        {
            const auto a = estimateRootNote (x.data(), (std::int64_t) x.size(), rate);
            const auto b = estimateRootNote (x.data(), (std::int64_t) x.size(), rate, true, RootNoteMethod::v040);
            std::string cands;
            bool has = false, other = false;
            for (const auto& c : b.octaveCandidates)
            {
                cands += (cands.empty() ? "" : ", ") + std::to_string (c.midi);
                has = has || c.midi == midi;
                other = other || (c.midi != midi && (c.midi - midi) % 12 == 0);
            }
            add ("CPP-ROOT4-CANDIDATES-" + id, what + ": octave candidates", std::to_string (midi) + " and another octave",
                 std::optional<std::string> (cands.empty() ? "none (gate " + b.gate + ")" : cands), "the note and another octave", has && other);
            add ("CPP-ROOT4-SAME-" + id, what + ": decisions as root-note/0.3.0", a.gate + " " + (a.rootMidi ? std::to_string (*a.rootMidi) : std::string ("-")),
                 std::optional<std::string> (b.gate + " " + (b.rootMidi ? std::to_string (*b.rootMidi) : std::string ("-"))), "identical",
                 a.gate == b.gate && a.rootMidi == b.rootMidi && a.pitchClass == b.pitchClass);
        };
        for (int midi : { 33, 41, 47 })
            for (double db : { -12.0, -20.0 })
                rootRows ("weak-" + std::to_string (midi) + "-" + fmt (-db, 0) + "dB", "weak fundamental", syn::additive (syn::midiHz (midi), 0.8, 44100, { std::pow (10.0, db / 20.0), 1.0, 0.5, 0.33 }), 44100, midi);
        for (int midi : { 24, 28, 33 })
            for (auto [saws, cents] : { std::pair { 3, 9.0 }, std::pair { 7, 23.0 } })
            {
                const auto x = syn::detunedSaws (syn::midiHz (midi), 0.9, 44100, cents, saws);
                rootRows ("reese-" + std::to_string (midi) + "-" + std::to_string (saws) + "saws", "Reese", x, 44100, midi);
                rootRows ("reese-" + std::to_string (midi) + "-" + std::to_string (saws) + "saws-lp300", "low-passed Reese", syn::lowpass2 (x, 44100, 300.0), 44100, midi);
            }

        // written-compare/0.1.0 and 0.2.0: the decision table (as the Python NOTE-CMP rows) and the candidate rule.
        auto oc = [] (const char* v, std::optional<int> sh) { OctaveCheckResult r; r.verdict = v; r.shiftSemitones = sh; return r; };
        const auto ok = oc ("consistent", 0), low = oc ("suspect_low", 12), high = oc ("suspect_high", -12), amb = oc ("ambiguous", std::nullopt);
        const std::vector<OctaveCandidate> present { { 42, 1.0, std::nullopt }, { 54, 1.0, -3.0 }, { 66, 0.5, -6.0 } };
        const std::vector<OctaveCandidate> absent { { 42, 1.0, std::nullopt }, { 54, 1.0, -3.0 }, { 66, 0.5, std::nullopt } };
        const struct { const char* id; double m; const OctaveCheckResult* o; std::optional<int> octv; bool c3; const std::vector<OctaveCandidate>* c; const char* want; } table[] = {
            { "agree", 66.1, &ok, 3, true, nullptr, "agree" }, { "other-convention", 54.0, &ok, 3, true, nullptr, "other_convention" },
            { "octave-conflict", 30.0, &ok, 3, true, nullptr, "octave_conflict" }, { "pc-conflict", 31.0, &ok, 3, true, nullptr, "pitch_class_conflict" },
            { "no-octave", 30.0, &ok, std::nullopt, true, nullptr, "pitch_class_agrees" }, { "ki64-measured-low", 54.0, &low, 3, true, nullptr, "measurement_octave_error" },
            { "ki64-ambiguous", 54.0, &amb, 3, true, nullptr, "octave_undetermined" }, { "ki64-measured-high", 78.0, &high, 3, true, nullptr, "measurement_octave_error" },
            { "c4-pref-agree", 54.0, &ok, 3, false, nullptr, "agree" }, { "c4-pref-other", 66.0, &ok, 3, false, nullptr, "other_convention" },
            { "v020-supported", 54.0, &amb, 3, true, &present, "written_octave_supported" }, { "v020-no-partial", 54.0, &amb, 3, true, &absent, "octave_undetermined" },
            { "v020-consistent-check", 54.0, &ok, 3, true, &present, "other_convention" } };
        for (const auto& t : table)
        {
            const auto w = compareWithWritten (t.m, t.o, 6, t.octv, t.c3, t.c);
            add (std::string ("CPP-WRITTEN-") + t.id, "relation (" + w.method + ")", t.want, std::optional<std::string> (w.relation), "exact", w.relation == t.want);
        }
    }

    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    int pass = 0, fail = 0, error = 0;
    std::printf ("# C++ DSP port validation (defaults tempo/0.4.0, key/0.3.0, octave-check/0.2.0, root-note/0.3.0; selectable tempo/0.4.1, key/0.4.0, root-note/0.4.0, written-compare/0.2.0)\n\n");
    std::printf ("Analytic references: fixture parameters (tests/streams/ai-dsp/Synth.h). Synthetic material only; not an accuracy claim.\n\n");
    std::printf ("| ID | Quantity | Reference | Measured | Tolerance | Status |\n|---|---|---|---|---|---|\n");
    std::size_t gating = 0;
    for (const auto& r : rows)
    {
        if (! r.gating) continue;
        ++gating;
        std::printf ("| %s | %s | %s | %s | %s | %s |\n", r.id.c_str(), r.quantity.c_str(), r.reference.c_str(), r.measured.c_str(), r.tolerance.c_str(), r.status.c_str());
        pass += r.status == "PASS";
        fail += r.status == "FAIL";
        error += r.status == "ERROR";
    }
    std::printf ("\n**%d PASS, %d FAIL, %d ERROR** of %zu gating rows (%.1f s on this machine; not a performance figure).\n", pass, fail, error, gating, seconds);
    int cpass = 0, cfail = 0, cerror = 0;
    std::printf ("\n## Characterisation (reported, not gating)\n\n| ID | Quantity | Reference | Measured | Tolerance | Status | Why not gating |\n|---|---|---|---|---|---|---|\n");
    for (const auto& r : rows)
    {
        if (r.gating) continue;
        std::printf ("| %s | %s | %s | %s | %s | %s | %s |\n", r.id.c_str(), r.quantity.c_str(), r.reference.c_str(), r.measured.c_str(), r.tolerance.c_str(),
                     r.status.c_str(), r.note.c_str());
        cpass += r.status == "PASS";
        cfail += r.status == "FAIL";
        cerror += r.status == "ERROR";
    }
    std::printf ("\n**Characterisation: %d PASS, %d FAIL, %d ERROR** of %zu rows.\n", cpass, cfail, cerror, rows.size() - gating);
    return fail == 0 && error == 0 && gating > 0 ? 0 : 1;
}
