// Validation report of the C++ DSP ports (tempo/0.2.0, key/0.2.0, octave-check/0.2.0) against analytic
// references: every expected value is a parameter of a fixture generated here (Synth.h, written independently
// of the Python generators). Printed as a Markdown table; each row is PASS, FAIL or ERROR (a missing value is
// ERROR, never PASS). Exit status 1 when any row is not PASS. Stream D. Not an accuracy claim about real
// sample libraries.
#include "Synth.h"
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_Tempo.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

using namespace sv::analysis::ml;
namespace syn = sv::test::aidsp;

namespace {
struct Row { std::string id, quantity, reference, measured, tolerance, status; };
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
    rows.push_back ({ std::move (id), std::move (q), std::move (ref), got ? *got : "(missing)", std::move (tol), ! got ? "ERROR" : ok ? "PASS" : "FAIL" });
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

    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    int pass = 0, fail = 0, error = 0;
    std::printf ("# C++ DSP port validation (tempo/0.2.0, key/0.2.0, octave-check/0.2.0)\n\n");
    std::printf ("Analytic references: fixture parameters (tests/streams/ai-dsp/Synth.h). Synthetic material only; not an accuracy claim.\n\n");
    std::printf ("| ID | Quantity | Reference | Measured | Tolerance | Status |\n|---|---|---|---|---|---|\n");
    for (const auto& r : rows)
    {
        std::printf ("| %s | %s | %s | %s | %s | %s |\n", r.id.c_str(), r.quantity.c_str(), r.reference.c_str(), r.measured.c_str(), r.tolerance.c_str(), r.status.c_str());
        pass += r.status == "PASS";
        fail += r.status == "FAIL";
        error += r.status == "ERROR";
    }
    std::printf ("\n**%d PASS, %d FAIL, %d ERROR** of %zu rows (%.1f s on this machine; not a performance figure).\n", pass, fail, error, rows.size(), seconds);
    return fail == 0 && error == 0 && ! rows.empty() ? 0 : 1;
}
