// Phase 1 DSP validation report: each production measurement against an independent analytic
// reference, printed as a Markdown table with the tolerance and PASS/FAIL. Missing data is ERROR.
// usage: sv_dsp_report [--json FILE]
#include "sv/analysis/Features.h"
#include "sv/engine/Audition.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace {
constexpr double pi = 3.14159265358979323846;
std::vector<float> sine (double hz, double a, double secs, int rate, int ch = 1)
{
    const auto n = (std::size_t) std::llround (secs * rate);
    std::vector<float> v (n * (std::size_t) ch);
    for (std::size_t i = 0; i < n; ++i) for (int c = 0; c < ch; ++c) v[i * (std::size_t) ch + (std::size_t) c] = (float) (a * std::sin (2 * pi * hz * (double) i / rate));
    return v;
}
sv::analysis::Features analyse (const std::vector<float>& v, int rate, int ch)
{
    sv::analysis::Analyser a (rate, ch);
    a.add (v.data(), (std::int64_t) (v.size() / (std::size_t) ch));
    return a.finish();
}
struct Row { std::string id, quantity, reference, measured, tolerance, status; };
std::vector<Row> rows;
void check (const std::string& id, const std::string& what, double ref, std::optional<double> got, double tol, const std::string& unit)
{
    char r[64], g[64], t[64];
    std::snprintf (r, sizeof r, "%.4f %s", ref, unit.c_str());
    if (got) std::snprintf (g, sizeof g, "%.4f %s", *got, unit.c_str()); else std::snprintf (g, sizeof g, "missing");
    std::snprintf (t, sizeof t, "± %.4g %s", tol, unit.c_str());
    rows.push_back ({ id, what, r, g, t, ! got ? "ERROR" : std::abs (*got - ref) <= tol ? "PASS" : "FAIL" });
}
} // namespace

int main (int argc, char** argv)
{
    const int fs = 48000;
    {   // levels
        const auto f = analyse (sine (997, 0.5, 2.0, fs), fs, 1);
        check ("DSP-P1-01", "Peak of 997 Hz sine, A = 0.5", 20 * std::log10 (0.5), f.peakDbfs, 0.01, "dBFS");
        check ("DSP-P1-02", "RMS of the same sine (A/sqrt 2)", 20 * std::log10 (0.5 / std::sqrt (2.0)), f.rmsDbfs, 0.01, "dBFS");
    }
    {   // loudness, EBU Tech 3341 case 1
        const double a = std::pow (10.0, -23.0 / 20.0);
        check ("DSP-P1-03", "Integrated loudness, 1 kHz -23 dBFS stereo 20 s (EBU 3341 #1)", -23.0, analyse (sine (1000, a, 20.0, fs, 2), fs, 2).loudnessLufs, 0.1, "LUFS");
        check ("DSP-P1-04", "Same tone in a mono file (dual mono)", -23.0, analyse (sine (1000, a, 20.0, fs, 1), fs, 1).loudnessLufs, 0.1, "LUFS");
    }
    {   // true peak: fs/4 sine at 45 degrees
        std::vector<float> v ((std::size_t) fs);
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = (float) (0.5 * std::sin (2 * pi * 0.25 * (double) i + pi / 4));
        check ("DSP-P1-05", "True peak of fs/4 sine, phase 45 deg, A = 0.5", 20 * std::log10 (0.5), analyse (v, fs, 1).truePeakDbtp, 0.3, "dBTP");
    }
    {   // DC
        auto v = sine (440, 0.3, 1.0, fs);
        for (auto& x : v) x += 0.1f;
        check ("DSP-P1-06", "DC offset of sine + 0.1", 0.1, analyse (v, fs, 1).dcOffset, 0.001, "");
    }
    for (double hz : { 46.25, 55.0, 110.0, 220.5, 440.0, 1046.5 })
    {   // pitch, cents error
        const auto f = analyse (sine (hz, 0.5, 1.0, 44100), 44100, 1);
        std::optional<double> cents;
        if (f.f0Hz) cents = 1200 * std::log2 (*f.f0Hz / hz);
        char id[32], what[96];
        std::snprintf (id, sizeof id, "DSP-P1-P%.0f", hz * 100);
        std::snprintf (what, sizeof what, "Pitch error, %.2f Hz sine (44.1 kHz)", hz);
        check (id, what, 0.0, cents, 5.0, "cents");
    }
    {   // resampler residual
        const int a = 44100, b = 48000;
        const auto in = sine (1000, 0.5, 1.0, a);
        const auto out = sv::engine::resampleInterleaved (in, 1, a, b);
        double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0;
        for (std::size_t n = 4800; n < 43200; ++n)
        {
            const double s = std::sin (2 * pi * 1000 * (double) n / b), c = std::cos (2 * pi * 1000 * (double) n / b);
            ss += s * s; cc += c * c; sc += s * c; ys += out[n] * s; yc += out[n] * c;
        }
        const double det = ss * cc - sc * sc, A = (ys * cc - yc * sc) / det, B = (yc * ss - ys * sc) / det;
        double err = 0, sig = 0;
        for (std::size_t n = 4800; n < 43200; ++n)
        {
            const double fit = A * std::sin (2 * pi * 1000 * (double) n / b) + B * std::cos (2 * pi * 1000 * (double) n / b);
            err += (out[n] - fit) * (out[n] - fit); sig += fit * fit;
        }
        const double snr = 10 * std::log10 (sig / err);
        rows.push_back ({ "DSP-P1-07", "Resampler 44.1->48 kHz, 1 kHz sine: residual below signal", ">= 100 dB", std::to_string (snr).substr (0, 6) + " dB", "minimum", snr >= 100 ? "PASS" : "FAIL" });
        check ("DSP-P1-08", "Resampler amplitude of 1 kHz sine", 0.5, std::sqrt (A * A + B * B), 1e-4, "");
    }
    {   // declick: largest step when switching between opposite-phase loud tones
        sv::engine::AuditionEngine e;
        e.prepare (fs, 256);
        auto mk = [] (std::vector<float> v) { auto c = std::make_shared<sv::engine::AudioClip>(); c->sampleRate = 48000; c->channels = 1; c->samples = std::move (v); return sv::engine::ClipPtr (c); };
        std::vector<float> b (48000);
        for (std::size_t i = 0; i < b.size(); ++i) b[i] = (float) (-0.8 * std::sin (2 * pi * 1000 * (double) i / 48000));
        std::vector<float> l (256), r (256), all;
        float* ch[2] = { l.data(), r.data() };
        e.play (mk (sine (1000, 0.8, 1.0, fs)), false);
        for (int k = 0; k < 4; ++k) { e.process (ch, 2, 256); all.insert (all.end(), l.begin(), l.end()); }
        e.play (mk (b), false);
        for (int k = 0; k < 8; ++k) { e.process (ch, 2, 256); all.insert (all.end(), l.begin(), l.end()); }
        double worst = 0;
        for (std::size_t i = 1; i < all.size(); ++i) worst = std::max (worst, (double) std::abs (all[i] - all[i - 1]));
        rows.push_back ({ "DSP-P1-09", "Largest sample step when switching mid-waveform (0.8 sine at 0.69) to a new sound; a hard cut steps 0.69", "< 0.25", std::to_string (worst).substr (0, 6), "maximum", worst < 0.25 ? "PASS" : "FAIL" });
        e.collectGarbage();
    }
    std::printf ("| ID | Quantity | Reference | Measured | Tolerance | Status |\n|---|---|---|---|---|---|\n");
    bool ok = true;
    for (auto& r : rows) { std::printf ("| %s | %s | %s | %s | %s | %s |\n", r.id.c_str(), r.quantity.c_str(), r.reference.c_str(), r.measured.c_str(), r.tolerance.c_str(), r.status.c_str()); ok = ok && r.status == "PASS"; }
    if (argc > 2 && std::string (argv[1]) == "--json")
    {
        std::ofstream o (argv[2]);
        o << "[";
        for (std::size_t i = 0; i < rows.size(); ++i)
            o << (i ? "," : "") << "{\"id\":\"" << rows[i].id << "\",\"measured\":\"" << rows[i].measured << "\",\"status\":\"" << rows[i].status << "\"}";
        o << "]\n";
    }
    return ok ? 0 : 1;
}
