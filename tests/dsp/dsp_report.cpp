// Phase 1 DSP validation report: each production measurement against an independent analytic
// reference, printed as a Markdown table with the tolerance and PASS/FAIL. Missing data is ERROR.
// usage: sv_dsp_report [--json FILE]
#include "sv/analysis/Features.h"
#include "sv/engine/Audition.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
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
        auto mk = [] (std::vector<float> v) { auto c = std::make_shared<sv::engine::AudioClip>(); c->sampleRate = 48000; c->channels = 1; c->samples.assign (v.begin(), v.end()); return sv::engine::ClipPtr (c); };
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
    // ---- SV-R05: resampler characterisation over several ratios (provisional D-16 targets) --------
    struct Ratio { double from, to; };
    for (auto [from, to] : { Ratio { 44100, 48000 }, { 48000, 44100 }, { 96000, 48000 }, { 48000, 96000 }, { 22050, 44100 }, { 88200, 44100 }, { 44100, 88200 } })
    {
        char tag[48]; std::snprintf (tag, sizeof tag, "%.1f->%.1f kHz", from / 1000, to / 1000);
        const double nyq = std::min (from, to) / 2;
        auto fitAmp = [&] (const std::vector<float>& y, double hz, double rate, double& residualDb)
        {
            const std::size_t a = (std::size_t) (0.1 * rate), b = (std::size_t) (0.9 * rate);
            double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0;
            for (std::size_t n = a; n < b && n < y.size(); ++n)
            { const double sn = std::sin (2 * pi * hz * (double) n / rate), cs = std::cos (2 * pi * hz * (double) n / rate); ss += sn * sn; cc += cs * cs; sc += sn * cs; ys += y[n] * sn; yc += y[n] * cs; }
            const double det = ss * cc - sc * sc, A = (ys * cc - yc * sc) / det, B = (yc * ss - ys * sc) / det;
            double err = 0, sig = 0;
            for (std::size_t n = a; n < b && n < y.size(); ++n)
            { const double fit = A * std::sin (2 * pi * hz * (double) n / rate) + B * std::cos (2 * pi * hz * (double) n / rate); err += (y[n] - fit) * (y[n] - fit); sig += fit * fit; }
            residualDb = 10 * std::log10 (err / std::max (sig, 1e-30));
            return std::sqrt (A * A + B * B);
        };
        // Passband: amplitude flatness from 20 Hz to 0.45 x the lower rate (near-Nyquist included).
        double worstRipple = 0, worstResidual = -300;
        for (double frac : { 0.0005, 0.01, 0.05, 0.1, 0.2, 0.3, 0.4, 0.45 })
        {
            const double hz = std::max (20.0, frac * 2 * nyq);
            double res;
            const auto y = sv::engine::resampleInterleaved (sine (hz, 0.5, 1.0, (int) from), 1, from, to);
            const double amp = fitAmp (y, hz, to, res);
            worstRipple = std::max (worstRipple, std::abs (20 * std::log10 (amp / 0.5)));
            worstResidual = std::max (worstResidual, res);
        }
        char m[64];
        std::snprintf (m, sizeof m, "%.5f dB", worstRipple);
        rows.push_back ({ "DSP-R05-PB", std::string ("Passband ripple 20 Hz..0.45 fs(min), ") + tag, "<= 0.01 dB", m, "provisional", worstRipple <= 0.01 ? "PASS" : "FAIL" });
        std::snprintf (m, sizeof m, "%.1f dB", worstResidual);
        rows.push_back ({ "DSP-R05-RES", std::string ("Worst residual (distortion, imaging, noise) re tone, ") + tag, "<= -100 dB", m, "provisional", worstResidual <= -100 ? "PASS" : "FAIL" });
        if (to < from)
        {
            // Stopband / aliasing: a tone above the new Nyquist must vanish.
            double worst = -300;
            // Tones between the new Nyquist and the old one (anything above the old one is not representable).
            for (double hz : { to / 2 + 0.25 * (from / 2 - to / 2), to / 2 + 0.5 * (from / 2 - to / 2), from / 2 * 0.98 })
            {
                const auto y = sv::engine::resampleInterleaved (sine (hz, 0.5, 1.0, (int) from), 1, from, to);
                double e = 0;
                for (std::size_t n = (std::size_t) (0.1 * to); n < (std::size_t) (0.9 * to) && n < y.size(); ++n) e += (double) y[n] * y[n];
                const double rms = std::sqrt (e / (0.8 * to));
                worst = std::max (worst, 20 * std::log10 (std::max (rms, 1e-12) / (0.5 / std::sqrt (2.0))));
            }
            std::snprintf (m, sizeof m, "%.1f dB", worst);
            rows.push_back ({ "DSP-R05-SB", std::string ("Stopband (alias) level of tones above new Nyquist, ") + tag, "<= -100 dB", m, "provisional", worst <= -100 ? "PASS" : "FAIL" });
        }
    }
    {
        // Impulse response: centred (no added delay), symmetric (linear phase); step overshoot; stereo identity.
        std::vector<float> imp (44100, 0.0f); imp[22050] = 1.0f;
        const auto y = sv::engine::resampleInterleaved (imp, 1, 44100, 48000);
        std::size_t peak = 0; for (std::size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[peak])) peak = i;
        const double expected = 22050.0 * 48000 / 44100;
        char m[64]; std::snprintf (m, sizeof m, "%.2f samples", (double) peak - expected);
        rows.push_back ({ "DSP-R05-IR", "Impulse peak position vs expected (latency removed), 44.1->48", "|offset| <= 1 sample", m, "maximum", std::abs ((double) peak - expected) <= 1.0 ? "PASS" : "FAIL" });
        std::vector<float> step (44100, 0.0f); for (std::size_t i = 22050; i < step.size(); ++i) step[i] = 0.5f;
        const auto ys = sv::engine::resampleInterleaved (step, 1, 44100, 48000);
        double mx = 0; for (float v : ys) mx = std::max (mx, (double) v);
        std::snprintf (m, sizeof m, "%.2f %%", (mx / 0.5 - 1) * 100);
        rows.push_back ({ "DSP-R05-STEP", "Step overshoot (Gibbs ringing of a band-limited step), 44.1->48", "informative (~9 % expected)", m, "none", "INFO" });
        std::vector<float> st (2 * 44100);
        for (std::size_t i = 0; i < 44100; ++i) { st[2 * i] = (float) (0.4 * std::sin (2 * pi * 997 * (double) i / 44100)); st[2 * i + 1] = st[2 * i]; }
        const auto yst = sv::engine::resampleInterleaved (st, 2, 44100, 48000);
        double diff = 0; for (std::size_t i = 0; i + 1 < yst.size(); i += 2) diff = std::max (diff, (double) std::abs (yst[i] - yst[i + 1]));
        std::snprintf (m, sizeof m, "%.3g", diff);
        rows.push_back ({ "DSP-R05-ST", "Stereo coherence: identical channels stay identical, 44.1->48", "0", m, "exact", diff == 0 ? "PASS" : "FAIL" });
    }

    // ---- SV-R16: clipping classification on validation signals -----------------------------------
    {
        auto q16 = [] (std::vector<float> x) { for (auto& v : x) v = (float) (std::clamp (std::lround ((double) v * 32768.0), -32768L, 32767L) / 32768.0); return x; };
        auto status = [] (const std::vector<float>& x, sv::analysis::SourceFormat f)
        {
            sv::analysis::Analyser a (44100, 1, f);
            a.add (x.data(), (std::int64_t) x.size());
            const auto r = a.finish();
            return r.clipStatus + " (" + std::to_string (r.hardClipEvents) + " flat tops, longest full-scale run " + std::to_string (r.maxFullScaleRun) + ")";
        };
        const sv::analysis::SourceFormat pcm16 { 16, false, false };
        auto sig = [] (double hz, double amp, double sec) { std::vector<float> v ((std::size_t) (sec * 44100)); for (std::size_t i = 0; i < v.size(); ++i) v[i] = (float) (amp * std::sin (2 * pi * hz * (double) i / 44100)); return v; };
        auto add = [&] (const char* id, const char* what, const std::string& expect, const std::string& got)
        { rows.push_back ({ id, what, expect, got, "exact class", got.rfind (expect, 0) == 0 ? "PASS" : "FAIL" }); };
        add ("DSP-R16-1", "1 kHz sine at -0.1 dBFS, 16-bit", "none", status (q16 (sig (1000, std::pow (10, -0.1 / 20), 1)), pcm16));
        add ("DSP-R16-2", "40 Hz sub normalised to full scale, 16-bit (a normal mastered sample)", "full_scale_peak", status (q16 (sig (40, 1.0, 2)), pcm16));
        { auto x = sig (100, 3.0, 1); for (auto& v : x) v = std::clamp (v, -1.0f, 1.0f);
          add ("DSP-R16-3", "100 Hz sine driven 3x into full scale, 16-bit", "suspected_hard_clipping", status (q16 (x), pcm16)); }
        { auto x = sig (100, 1.0, 1); for (auto& v : x) v = (float) (0.97 * std::tanh (4.0 * v) / std::tanh (4.0));
          add ("DSP-R16-4", "tanh(4x) saturation peaking at -0.26 dBFS, 16-bit", "none", status (q16 (x), pcm16)); }
        { std::vector<float> x (44100); const double a = std::pow (10, -0.5 / 20) / std::sin (pi / 4);
          for (std::size_t i = 0; i < x.size(); ++i) x[i] = (float) (a * std::sin (pi / 2 * (double) i + pi / 4));
          add ("DSP-R16-5", "fs/4 sine at 45 deg, sample peak -0.5 dBFS (+2.5 dBTP)", "true_peak_over", status (q16 (x), pcm16)); }
        add ("DSP-R16-6", "Float file peaking at 1.5", "over_full_scale_float", status (sig (200, 1.5, 0.5), { 32, true, false }));
        add ("DSP-R16-7", "Decoded lossy audio reaching full scale", "inconclusive", status (sig (200, 1.0, 0.5), { 0, false, true }));
        // Round 4, Q1: same-polarity plateaus.
        { std::vector<float> x (4410); for (std::size_t i = 0; i < x.size(); ++i) x[i] = (i & 1) ? -1.0f : 1.0f;
          add ("DSP-R16-8", "Alternating +/- full-scale samples, 16-bit (opposite polarities never form a plateau)", "full_scale_peak", status (q16 (x), pcm16)); }
        { std::vector<float> x (44100); for (std::size_t i = 0; i < x.size(); ++i) x[i] = (i / 220) % 2 ? -1.0f : 1.0f;
          add ("DSP-R16-9", "Full-scale square wave, 16-bit (indistinguishable from clipping: suspected only)", "suspected_hard_clipping", status (q16 (x), pcm16)); }
        { auto x = sig (40, 0.99999, 1);
          add ("DSP-R16-10", "Float 40 Hz crest at 0.99999 (crosses the threshold, never flat)", "full_scale_peak (0 flat tops", status (x, { 32, true, false })); }

        // Round 6 corpus: material producers use, processed hard on purpose or not at all. The class is
        // a waveform measurement; none of these is "defective" because of it.
        auto normalise = [] (std::vector<float> x, double peak)
        { float m = 0; for (auto v : x) m = std::max (m, std::abs (v)); for (auto& v : x) v = (float) (v / m * peak); return x; };
        auto drive = [] (std::vector<float> x, double gain) { for (auto& v : x) v = std::clamp ((float) (v * gain), -1.0f, 1.0f); return x; };
        auto kick = [&] (bool asymmetric)
        {
            std::vector<float> v (44100 / 2); double ph = 0;
            for (std::size_t i = 0; i < v.size(); ++i)
            {
                const double t = (double) i / 44100;
                ph += 2 * pi * (48 + 160 * std::exp (-t / 0.015)) / 44100;
                double s = std::exp (-t / 0.09) * std::sin (ph);
                if (asymmetric) s = s > 0 ? s : 0.55 * s;          // a lopsided first cycle, as in many kicks
                v[i] = (float) s;
            }
            return v;
        };
        auto eight08 = [&]
        {
            std::vector<float> v (44100 * 2); double ph = 0;
            for (std::size_t i = 0; i < v.size(); ++i) { const double t = (double) i / 44100; ph += 2 * pi * (44 + 30 * std::exp (-t / 0.04)) / 44100; v[i] = (float) (std::exp (-t / 0.7) * std::sin (ph)); }
            return v;
        };
        auto reese = [&]
        {
            std::vector<float> v (44100); auto sw = [] (double p) { return 2 * (p - std::floor (p)) - 1; };
            for (std::size_t i = 0; i < v.size(); ++i) { const double t = (double) i / 44100; v[i] = (float) (0.5 * (sw (46.25 * 1.006 * t) + sw (46.25 / 1.006 * t))); }
            return v;
        };
        auto jungleBreak = [&]
        {
            // Kick and snare hits on a 170 BPM grid: decaying low sine plus noise bursts (fixed seed).
            std::vector<float> v (44100 * 2); std::uint32_t seed = 1234567;
            auto noise = [&] { seed = seed * 1664525u + 1013904223u; return (double) (seed >> 8) / 8388608.0 - 1.0; };
            const std::size_t beat = (std::size_t) (44100 * 60.0 / 170.0 / 2);
            for (std::size_t i = 0; i < v.size(); ++i)
            {
                const std::size_t step = i / beat, k = i % beat; const double t = (double) k / 44100;
                const bool isKick = step % 4 == 0, isSnare = step % 4 == 2;
                double s = 0.15 * noise() * std::exp (-t / 0.01);                          // hats
                if (isKick) s += std::exp (-t / 0.08) * std::sin (2 * pi * 60 * t);
                if (isSnare) s += 0.8 * noise() * std::exp (-t / 0.05) + 0.4 * std::sin (2 * pi * 190 * t) * std::exp (-t / 0.04);
                v[i] = (float) s;
            }
            return v;
        };
        auto saturate = [] (std::vector<float> x, double gain, double peak)
        { for (auto& v : x) v = (float) (std::tanh (gain * v)); float m = 0; for (auto v : x) m = std::max (m, std::abs (v)); for (auto& v : x) v = (float) (v / m * peak); return x; };
        add ("DSP-R16-11", "Asymmetric kick normalised to full scale, 16-bit", "full_scale_peak", status (q16 (normalise (kick (true), 1.0)), pcm16));
        add ("DSP-R16-12", "Asymmetric kick driven 2.5x into full scale (hard-clipped on purpose), 16-bit", "suspected_hard_clipping", status (q16 (drive (normalise (kick (true), 1.0), 2.5)), pcm16));
        add ("DSP-R16-13", "808 with pitch glide, normalised to full scale, 16-bit", "full_scale_peak", status (q16 (normalise (eight08(), 1.0)), pcm16));
        add ("DSP-R16-14", "808 saturated with tanh(6x), peak -0.1 dBFS, 16-bit (soft saturation: not detected, a documented limitation)", "none", status (q16 (saturate (eight08(), 6, std::pow (10, -0.1 / 20))), pcm16));
        // Expected from the signal, not from the detector: naive saws jump by twice their amplitude,
        // and the reconstructed waveform overshoots such an edge by about 9 % of the jump (Gibbs), so
        // a sample peak of -0.3 dBFS has a true peak above 0 dBTP. Not clipping.
        add ("DSP-R16-15", "Reese (2 naive detuned saws) at -0.3 dBFS sample peak, 16-bit (inter-sample overshoot of the saw edges)", "true_peak_over", status (q16 (normalise (reese(), std::pow (10, -0.3 / 20))), pcm16));
        add ("DSP-R16-15b", "Reese (2 naive detuned saws) at -3 dBFS sample peak, 16-bit", "none", status (q16 (normalise (reese(), std::pow (10, -3.0 / 20))), pcm16));
        add ("DSP-R16-16", "Reese driven 2x into full scale, 16-bit", "suspected_hard_clipping", status (q16 (drive (normalise (reese(), 1.0), 2.0)), pcm16));
        // Noise bursts have inter-sample peaks above their sample peaks; at -0.5 dBFS that crosses
        // 0 dBTP. Saturation itself (no flat tops) is not detected.
        add ("DSP-R16-17", "Jungle break saturated with tanh(4x), sample peak -0.5 dBFS, 16-bit", "true_peak_over", status (q16 (saturate (jungleBreak(), 4, std::pow (10, -0.5 / 20))), pcm16));
        // Saturation turns the noise bursts into a near-binary sequence whose reconstruction overshoots
        // by more than 5 dB: an independent 8x polyphase computation (scipy,
        // tests/dsp/independent/true_peak_saturated_break.py) gives +2.61 dBTP at -3.00 dBFS.
        add ("DSP-R16-17b", "Jungle break saturated with tanh(4x), sample peak -3 dBFS, 16-bit (independent: +2.61 dBTP)", "true_peak_over", status (q16 (saturate (jungleBreak(), 4, std::pow (10, -3.0 / 20))), pcm16));
        add ("DSP-R16-17c", "Jungle break saturated with tanh(4x), sample peak -8 dBFS, 16-bit", "none", status (q16 (saturate (jungleBreak(), 4, std::pow (10, -8.0 / 20))), pcm16));
        add ("DSP-R16-18", "Jungle break driven 3x into full scale (clipped on purpose), 16-bit", "suspected_hard_clipping", status (q16 (drive (normalise (jungleBreak(), 1.0), 3.0)), pcm16));
        { std::vector<float> x (44100); for (std::size_t i = 0; i < x.size(); ++i) x[i] = (float) (((i / 220) % 2 ? -1.0 : 1.0) * std::pow (10, -1.0 / 20));
          // A step from -0.89 to +0.89 overshoots by about 9 % of 1.78 when reconstructed: true peak
          // about +0.4 dBTP. Its flat tops are below full scale, so it is not called clipping.
          add ("DSP-R16-19", "Square wave at -1 dBFS, 16-bit (flat tops below full scale; edges overshoot when reconstructed)", "true_peak_over", status (q16 (x), pcm16)); }
        { std::vector<float> x (44100); for (std::size_t i = 0; i < x.size(); ++i) x[i] = (float) (((i / 220) % 2 ? -1.0 : 1.0) * std::pow (10, -3.0 / 20));
          add ("DSP-R16-19b", "Square wave at -3 dBFS, 16-bit", "none", status (q16 (x), pcm16)); }
        add ("DSP-R16-20", "Clean 1 kHz sine normalised to exactly full scale, 24-bit", "full_scale_peak", status (normalise (sig (1000, 1.0, 1), 1.0), { 24, false, false }));
    }

    // ---- Round 4, Q2: DC offset per channel with partial-cycle bound -------------------------------
    {
        auto measure = [] (const std::vector<float>& x)
        {
            sv::analysis::Analyser a (48000, 1, {});
            a.add (x.data(), (std::int64_t) x.size());
            return a.finish();
        };
        auto sig48 = [] (double hz, double amp, double sec, double dc) { std::vector<float> v ((std::size_t) (sec * 48000)); for (std::size_t i = 0; i < v.size(); ++i) v[i] = (float) (dc + amp * std::sin (2 * pi * hz * (double) i / 48000)); return v; };
        auto level = [&] (const std::vector<float>& x)
        {
            const auto f = measure (x);
            char b[160];
            std::snprintf (b, sizeof b, "%s (dc %.4f +/- %.4f, %s)", sv::analysis::dcLevelName (sv::analysis::dcLevel (f.dcOffset, f.dcUncertainty)), f.dcOffset, f.dcUncertainty, f.dcMethod.c_str());
            return std::string (b);
        };
        auto add = [&] (const char* id, const char* what, const std::string& expect, const std::string& got)
        { rows.push_back ({ id, what, expect, got, "level (provisional thresholds 0.001/0.005/0.010/0.020)", got.rfind (expect, 0) == 0 ? "PASS" : "FAIL" }); };
        add ("DSP-DC-1", "100 Hz tone, 2 s, +0.025 offset", "significant", level (sig48 (100, 0.5, 2, 0.025)));
        // Levels use the lower bound |dc| - uncertainty: an offset exactly at a threshold reads one
        // level lower (here 0.0192 against 0.020). Recorded as a property, not a failure.
        add ("DSP-DC-1b", "100 Hz tone, 2 s, exactly +0.020 offset (on the threshold)", "warning", level (sig48 (100, 0.5, 2, 0.02)));
        add ("DSP-DC-2", "100 Hz tone, 2 s, +0.012 offset", "warning", level (sig48 (100, 0.5, 2, 0.012)));
        { auto x = sig48 (0, 0, 0.5, 0.006); auto b = sig48 (440, 0.5, 0.2, 0.006); x.insert (x.end(), b.begin(), b.end());
          add ("DSP-DC-3", "+0.006 offset in near-silence, then a burst (quiet-passage estimate)", "potential offset", level (x)); }
        { std::vector<float> x (19200); double ph = 0;
          for (std::size_t i = 0; i < x.size(); ++i) { const double t = (double) i / 48000; ph += 2 * pi * (50 + 120 * std::exp (-t / 0.02)) / 48000; x[i] = (float) (0.9 * std::exp (-t / 0.12) * std::sin (ph)); }
          add ("DSP-DC-4", "808-style kick, 0.4 s, no offset (asymmetric decaying cycles)", "none", level (x)); }
        add ("DSP-DC-5", "Half a cycle of 30 Hz, no offset (incomplete low-frequency cycle)", "none", level (sig48 (30, 0.8, 1.0 / 60.0, 0)));
    }

    // ---- SV-R04: pitch characterisation on bass and non-tonal material (measured, not gated) -------
    struct PitchCase { std::string name; double f0; std::vector<float> x; };
    std::vector<PitchCase> cases;
    const int pr = 44100;
    auto gen = [&] (double secs, const std::function<double (double)>& fn) { std::vector<float> v ((std::size_t) (secs * pr)); for (std::size_t i = 0; i < v.size(); ++i) v[i] = (float) fn ((double) i / pr); return v; };
    auto saw = [] (double ph) { return 2 * (ph - std::floor (ph)) - 1; };
    for (double f : { 46.25, 55.0, 73.42 })
        cases.push_back ({ "Detuned Reese (2 saws, +/-10 ct) " + std::to_string ((int) f) + " Hz", f, gen (1.0, [&] (double t) { return 0.25 * (saw (f * std::pow (2, 10 / 1200.0) * t) + saw (f * std::pow (2, -10 / 1200.0) * t)); }) });
    cases.push_back ({ "FM bass (ratio 1, index 2) 55 Hz", 55, gen (1.0, [] (double t) { return 0.5 * std::sin (2 * pi * 55 * t + 2 * std::sin (2 * pi * 55 * t)); }) });
    cases.push_back ({ "Sub bass 41.2 Hz, 0.3 s", 41.2, gen (0.3, [] (double t) { return 0.7 * std::sin (2 * pi * 41.2 * t); }) });
    cases.push_back ({ "Missing fundamental (harmonics 2-6 of 110 Hz)", 110, gen (1.0, [] (double t) { double v = 0; for (int h = 2; h <= 6; ++h) v += 0.15 * std::sin (2 * pi * 110 * h * t); return v; }) });
    cases.push_back ({ "Distorted bass tanh(4 saw) 55 Hz", 55, gen (1.0, [&] (double t) { return 0.6 * std::tanh (4 * saw (55 * t)); }) });
    cases.push_back ({ "Supersaw stack (7 saws, +/-20 ct) 110 Hz", 110, gen (1.0, [&] (double t) { double v = 0; for (int k = -3; k <= 3; ++k) v += saw (110 * std::pow (2, 6.6 * k / 1200.0) * t + 0.13 * k); return 0.12 * v; }) });
    cases.push_back ({ "Short sine 220 Hz, 60 ms", 220, gen (0.06, [] (double t) { return 0.5 * std::sin (2 * pi * 220 * t); }) });
    cases.push_back ({ "808 pitch drop 150->50 Hz (settles at 50)", 50, gen (0.8, [] (double t) { const double ph = 50 * t + 100 * 0.04 * (1 - std::exp (-t / 0.04)); return 0.8 * std::sin (2 * pi * ph) * std::exp (-t * 2); }) });
    // Vibrato: 220 Hz with +/-30 cents at 5.5 Hz (phase is the integral of the instantaneous frequency).
    cases.push_back ({ "Vibrato 220 Hz, +/-30 ct at 5.5 Hz", 220, gen (1.0, [] (double t) {
        const double depth = std::pow (2.0, 30.0 / 1200.0) - 1.0, rate = 5.5;
        const double ph = 220 * t - 220 * depth * (std::cos (2 * pi * rate * t) - 1) / (2 * pi * rate);
        return 0.5 * std::sin (2 * pi * ph); }) });
    cases.push_back ({ "Chord C-E-G (C4 = 261.6 Hz)", -1, gen (1.0, [] (double t) { return 0.2 * (std::sin (2 * pi * 261.63 * t) + std::sin (2 * pi * 329.63 * t) + std::sin (2 * pi * 392.0 * t)); }) });
    {
        std::mt19937 g (9); std::uniform_real_distribution<double> u (-1, 1);
        cases.push_back ({ "Snare (noise + 180 Hz body)", -1, gen (0.3, [&] (double t) { return (0.6 * u (g) + 0.4 * std::sin (2 * pi * 180 * t)) * std::exp (-t * 18); }) });
        cases.push_back ({ "Closed hi-hat (noise burst)", -1, gen (0.1, [&] (double t) { return 0.6 * u (g) * std::exp (-t * 60); }) });
        cases.push_back ({ "White noise 1 s", -1, gen (1.0, [&] (double) { return 0.4 * u (g); }) });
    }
    int tonal = 0, pcCorrect = 0, octaveErrors = 0, nonTonal = 0, falseTonal = 0;
    std::vector<Row> pitchRows;
    for (auto& c : cases)
    {
        const auto f = analyse (c.x, pr, 1);
        std::string outcome, measured = f.f0Hz ? std::to_string (*f.f0Hz).substr (0, 6) + " Hz, conf " + std::to_string (f.f0Confidence.value_or (0)).substr (0, 4) + ", gate " + f.pitchGate : "none, gate " + f.pitchGate;
        if (c.f0 > 0)
        {
            ++tonal;
            if (f.pitchGate != "ok" || ! f.f0Hz) outcome = "no pitch reported";
            else
            {
                const double semis = 12 * std::log2 (*f.f0Hz / c.f0);
                const double pcErr = std::abs (semis - 12 * std::round (semis / 12));
                if (pcErr < 0.5) { ++pcCorrect; if (std::abs (semis) >= 6) { ++octaveErrors; outcome = "octave error (" + std::to_string ((int) std::lround (semis / 12)) + ")"; } else outcome = "correct"; }
                else outcome = "wrong pitch class";
            }
        }
        else
        {
            ++nonTonal;
            if (f.pitchGate == "ok") { ++falseTonal; outcome = "FALSE TONAL"; } else outcome = "correctly not tonal";
        }
        pitchRows.push_back ({ "SV-R04", c.name, c.f0 > 0 ? std::to_string (c.f0).substr (0, 6) + " Hz" : "not tonal", measured, outcome, "MEASURED" });
    }
    char summary[200];
    std::snprintf (summary, sizeof summary, "pitch class correct %d/%d, octave errors %d/%d, false tonal %d/%d", pcCorrect, tonal, octaveErrors, tonal, falseTonal, nonTonal);

    std::printf ("| ID | Quantity | Reference | Measured | Tolerance | Status |\n|---|---|---|---|---|---|\n");
    bool ok = true;
    for (auto& r : rows) { std::printf ("| %s | %s | %s | %s | %s | %s |\n", r.id.c_str(), r.quantity.c_str(), r.reference.c_str(), r.measured.c_str(), r.tolerance.c_str(), r.status.c_str()); ok = ok && (r.status == "PASS" || r.status == "INFO"); }
    std::printf ("\nPitch characterisation (SV-R04; measured, no acceptance gate yet): %s\n\n| Case | Reference | Measured | Outcome |\n|---|---|---|---|\n", summary);
    for (auto& r : pitchRows) std::printf ("| %s | %s | %s | %s |\n", r.quantity.c_str(), r.reference.c_str(), r.measured.c_str(), r.tolerance.c_str());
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
