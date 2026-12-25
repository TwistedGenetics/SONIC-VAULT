// tg.channels/1 (DSP-SPECIFICATIONS §2), measured for use by default: targets (Ca) to (Ch) of §2.1, committed
// before these tests (2f14ebd5). Every check runs with validated() options: the default options once
// sv::render::channelsByDefault is true, proposed methods enabled while it is held (the recipes here use no other
// proposed stage, so the bytes are the same either way). While held, the default path is checked to refuse.
// (Ca)'s reconstruction clause: §2's property is checked (exact wherever L + R and L - R are exact in double,
// otherwise within 1 ulp of max(|L|, |R|)), and the frames failing the clause as written (unconditionally exact)
// are counted and printed (§2.1, measured: not met as written; the amendment waits for the lead). References are
// the formulas themselves evaluated in double (exact for float32 and 24-bit inputs, §2), and levels from a
// projection onto the known frequency over a whole number of cycles (no leakage), checked against the
// analytic |cos(phi/2)|, |sin(phi/2)| and 1/2. With SV_CHANNELS_DUMP=<dir> the inputs and outputs are written
// for tools/check_channels.py (NumPy recomputation bit for bit, SciPy curve_fit levels).
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <complex>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iomanip>

using namespace sv::render;
namespace rc = sv::recipe;

namespace {

constexpr double pi = 3.14159265358979323846;

rc::Recipe recipeFor (const SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

SourcePcm pcmOf (int rate, std::int64_t frames, int channels, const std::function<double (int, std::int64_t)>& f)
{
    SourcePcm p;
    p.sampleRate = rate;
    p.channels.assign ((std::size_t) channels, std::vector<float> ((std::size_t) frames));
    for (int c = 0; c < channels; ++c)
        for (std::int64_t n = 0; n < frames; ++n) p.channels[(std::size_t) c][(std::size_t) n] = (float) f (c, n);
    return p;
}

/** The default options if channelsByDefault, otherwise proposed methods enabled (DSP-SPECIFICATIONS 2.1, held). */
RenderOptions validated()
{
    RenderOptions o;
    o.enableProposedMethods = ! channelsByDefault;
    return o;
}

/** a + b's rounding error in double (TwoSum; exact without contraction, -ffp-contract=off): 0 iff a + b is exact. */
double sumError (double a, double b)
{
    const double s = a + b, bb = s - a;
    return (a - (s - bb)) + (b - bb);
}

std::vector<std::vector<double>> render (const SourcePcm& p, rc::ChannelMode mode, std::optional<std::vector<bool>> flip = std::nullopt)
{
    auto r = recipeFor (p);
    r.channels.mode = mode;
    r.channels.invertPolarity = std::move (flip);
    auto out = renderAudio (p, r, validated());
    INFO ((out.ok() ? std::string() : out.error().code + ": " + out.error().message));
    REQUIRE (out.ok());
    return out->channels;
}

/** Amplitude of the tone at f over [a, a + n), n a whole number of its cycles: |2/n sum y e^{-i w t}|. */
double amplitude (const std::vector<double>& y, double f, int fs, std::size_t a, std::size_t n)
{
    std::complex<double> acc = 0;
    for (std::size_t k = 0; k < n; ++k) acc += y[a + k] * std::polar (1.0, -2 * pi * f * (double) (a + k) / fs);
    return 2.0 * std::abs (acc) / (double) n;
}

double db (double x) { return 20 * std::log10 (x); }

void dump (const std::string& name, const std::vector<std::vector<double>>& in, const std::vector<std::vector<double>>& out, const std::string& meta)
{
    const char* dir = std::getenv ("SV_CHANNELS_DUMP");
    if (dir == nullptr) return;
    auto write = [&] (const std::string& suffix, const std::vector<std::vector<double>>& chans)
    {
        std::ofstream b (std::string (dir) + "/" + name + suffix, std::ios::binary);
        for (const auto& c : chans) b.write (reinterpret_cast<const char*> (c.data()), (std::streamsize) (c.size() * sizeof (double)));
    };
    write (".in.f64", in);
    write (".out.f64", out);
    std::ofstream m (std::string (dir) + "/" + name + ".txt");
    m << std::setprecision (17) << "channels_in " << in.size() << "\nchannels_out " << out.size() << "\nframes " << (in.empty() ? 0 : in[0].size()) << "\n" << meta << "\n";
}

std::vector<std::vector<double>> asDouble (const SourcePcm& p)
{
    std::vector<std::vector<double>> v;
    for (const auto& c : p.channels) v.emplace_back (c.begin(), c.end());
    return v;
}

} // namespace

TEST_CASE ("channels tg.channels/1: every mode equals its formula bit for bit; reconstruction; keys before rendering (DSP-SPECIFICATIONS 2.1 Ca)", "[editor][channels]")
{
    const int fs = 44100;
    const auto ints = svtest::editor::integerSignal ("lcg", 8820, 2, 31);
    std::vector<std::pair<std::string, SourcePcm>> sources = {
        { "sines", pcmOf (fs, 8820, 2, [] (int c, std::int64_t n) { return 0.5 * std::sin (2 * pi * 1000.0 * (double) n / 44100.0 + 1.1 * c); }) },
        { "noise", pcmOf (fs, 8820, 2, [] (int c, std::int64_t n)
          {
              std::uint64_t s = (std::uint64_t) n * 2862933555777941757ull + 3037000493ull * (std::uint64_t) (c + 1);
              s ^= s >> 29; s *= 0xbf58476d1ce4e5b9ull; s ^= s >> 32;
              return ((double) (s >> 11) / 9007199254740992.0 - 0.5) * 1.9;
          }) },
        { "24-bit", pcmOf (fs, 4410, 2, [&ints] (int c, std::int64_t n) { return (double) (ints[(std::size_t) (2 * n + c)] * 256 + 77 * c) / 8388608.0; }) },
    };
    for (const auto& [name, p] : sources)
    {
        INFO (name);
        const auto in = asDouble (p);
        const auto& L = in[0];
        const auto& R = in[1];
        const auto mid = render (p, rc::ChannelMode::mid), side = render (p, rc::ChannelMode::side), mono = render (p, rc::ChannelMode::monoSum);
        const auto left = render (p, rc::ChannelMode::left), right = render (p, rc::ChannelMode::right), swapped = render (p, rc::ChannelMode::swap);
        const auto kept = render (p, rc::ChannelMode::preserve, std::vector<bool> { true, false });
        REQUIRE ((mid.size() == 1 && side.size() == 1 && mono.size() == 1 && left.size() == 1 && right.size() == 1 && swapped.size() == 2 && kept.size() == 2));
        std::size_t bad = 0, asWritten = 0, inexact = 0;
        double worstUlp = 0;
        for (std::size_t n = 0; n < L.size(); ++n)
        {
            bad += mid[0][n] == (L[n] + R[n]) / 2.0 ? 0 : 1;
            bad += side[0][n] == (L[n] - R[n]) / 2.0 ? 0 : 1;
            // reconstruction: §2's property (exact wherever L + R and L - R are exact, otherwise within one rounding,
            // here 1 ulp of max(|L|, |R|)); the unconditional clause as (Ca) was written is counted, not hidden
            const bool exactRecon = mid[0][n] + side[0][n] == L[n] && mid[0][n] - side[0][n] == R[n];
            asWritten += exactRecon ? 0 : 1;
            if (sumError (L[n], R[n]) == 0 && sumError (L[n], -R[n]) == 0)
                bad += exactRecon ? 0 : 1;
            else
            {
                ++inexact;
                const double big = std::max (std::abs (L[n]), std::abs (R[n]));
                const double ulp = std::nextafter (big, 2 * big + 1) - big;
                worstUlp = std::max ({ worstUlp, std::abs ((mid[0][n] + side[0][n]) - L[n]) / ulp, std::abs ((mid[0][n] - side[0][n]) - R[n]) / ulp });
            }
            bad += mono[0][n] == ((0.0 + L[n]) + R[n]) / 2.0 ? 0 : 1;
            bad += (left[0][n] == L[n] && right[0][n] == R[n] && swapped[0][n] == R[n] && swapped[1][n] == L[n]) ? 0 : 1;
            bad += (kept[0][n] == -L[n] && kept[1][n] == R[n]) ? 0 : 1;
        }
        CHECK (bad == 0);
        CHECK (worstUlp <= 1.0);
        if (name == "24-bit") CHECK (inexact == 0);   // 24-bit material: L + R and L - R always exact (§2)
        std::printf ("channels (Ca) %s: %zu frames; formulas and polarity bit for bit except at %zu checks; L +/- R inexact in double at %zu frames, "
                     "reconstruction there within %.3g ulp of max(|L|,|R|); (Ca) as written (M + S = L and M - S = R exactly, unconditionally): "
                     "fails at %zu frames\n", name.c_str(), L.size(), bad, inexact, worstUlp, asWritten);
        dump ("ca-" + name, in, { mid[0], side[0], mono[0] }, "modes mid side mono_sum");
        // the default path while channelsByDefault is held: refused, the same from renderAudio and checkRenderable
        if (! channelsByDefault)
        {
            auto r = recipeFor (p);
            r.channels.mode = rc::ChannelMode::mid;
            const auto refused = renderAudio (p, r);
            REQUIRE_FALSE (refused.ok());
            CHECK (refused.error().code == "unsupported_stage");
            const auto errs = checkRenderable (r);
            CHECK (std::any_of (errs.begin(), errs.end(), [] (const sv::Error& e) { return e.code == "unsupported_stage"; }));
        }
        // through FileRenderer: keyFor() before rendering equals the render's key; the bytes are those of the same
        // recipe rendered with proposed methods enabled (enabling by default would change no output)
        const MemoryPcmSource src (p);
        FileRenderer byDefault ({}, validated());
        RenderOptions on;
        on.enableProposedMethods = true;
        FileRenderer proposed ({}, on);
        svtest::TempDir tmp;
        sv::contracts::CancelToken cancel;
        for (auto mode : { rc::ChannelMode::monoSum, rc::ChannelMode::mid, rc::ChannelMode::side, rc::ChannelMode::swap })
        {
            auto r = recipeFor (p);
            r.channels.mode = mode;
            const auto key = byDefault.keyFor (src.info(), r, {});
            const auto a = byDefault.render (src, r, {}, tmp.path, cancel), b = proposed.render (src, r, {}, tmp.path, cancel);
            REQUIRE ((key.ok() && a.ok() && b.ok()));
            CHECK (*key == a->key);
            CHECK (a->key == b->key);
            CHECK (a->outputSha256 == b->outputSha256);
        }
    }
    // mono to stereo: two identical copies
    const auto m = pcmOf (fs, 4410, 1, [] (int, std::int64_t n) { return 0.3 * std::sin ((double) n * 0.05); });
    const auto st = render (m, rc::ChannelMode::monoToStereo);
    REQUIRE (st.size() == 2);
    CHECK (st[0] == asDouble (m)[0]);
    CHECK (st[1] == st[0]);
}

TEST_CASE ("channels tg.channels/1: levels against |cos(phi/2)|, |sin(phi/2)| and 1/2; exact cancellation; four channels (DSP-SPECIFICATIONS 2.1 Cb Cc Cd)", "[editor][channels]")
{
    const double A = 0.5;
    double worst = 0;
    int measured = 0;
    for (int fs : { 44100, 48000 })
        for (double phi : { 0.0, pi / 3, pi / 2, 2 * pi / 3, 5 * pi / 6 })
        {
            const auto p = pcmOf (fs, fs, 2, [fs, phi, A] (int c, std::int64_t n) { return A * std::sin (2 * pi * 1000.0 * (double) n / fs + (c == 1 ? phi : 0.0)); });
            const auto mono = render (p, rc::ChannelMode::monoSum), mid = render (p, rc::ChannelMode::mid), side = render (p, rc::ChannelMode::side);
            const auto in = asDouble (p);
            const double aIn = amplitude (in[0], 1000, fs, 0, (std::size_t) fs);   // the source's own amplitude (float32)
            const double wantMid = db (std::abs (std::cos (phi / 2))), wantSide = db (std::abs (std::sin (phi / 2)));
            const double gotMono = db (amplitude (mono[0], 1000, fs, 0, (std::size_t) fs) / aIn), gotMid = db (amplitude (mid[0], 1000, fs, 0, (std::size_t) fs) / aIn);
            INFO (fs << " Hz, phi " << phi << ": mono " << gotMono << " mid " << gotMid << " dB, expected " << wantMid);
            CHECK (std::abs (gotMono - wantMid) < 1e-4);
            CHECK (std::abs (gotMid - wantMid) < 1e-4);
            worst = std::max ({ worst, std::abs (gotMono - wantMid), std::abs (gotMid - wantMid) });
            measured += 2;
            if (phi > 0)
            {
                const double gotSide = db (amplitude (side[0], 1000, fs, 0, (std::size_t) fs) / aIn);
                INFO ("side " << gotSide << " dB, expected " << wantSide);
                CHECK (std::abs (gotSide - wantSide) < 1e-4);
                worst = std::max (worst, std::abs (gotSide - wantSide));
                ++measured;
            }
            else
            {
                // R = L exactly: side is exactly 0 and mid is L exactly
                CHECK (std::all_of (side[0].begin(), side[0].end(), [] (double v) { return v == 0.0; }));
                CHECK (mid[0] == in[0]);
            }
            dump ("cb-" + std::to_string (fs) + "-" + std::to_string ((int) std::lround (phi * 1000)), in, { mono[0], mid[0], side[0] },
                  "rate " + std::to_string (fs) + "\nphi " + std::to_string (phi) + "\nfreq 1000");
        }
    // R = -L exactly: mid is exactly 0
    const auto anti = pcmOf (44100, 4410, 2, [] (int c, std::int64_t n) { const double v = 0.7 * std::sin ((double) n * 0.03); return c == 0 ? v : -v; });
    const auto aMid = render (anti, rc::ChannelMode::mid);
    CHECK (std::all_of (aMid[0].begin(), aMid[0].end(), [] (double v) { return v == 0.0; }));
    std::printf ("channels (Cb): %d levels at 44.1 and 48 kHz, largest difference from |cos(phi/2)| or |sin(phi/2)| %.2g dB\n", measured, worst);

    // (Cc) orthogonal tones: each at A/2 in mono_sum
    const auto orth = pcmOf (44100, 44100, 2, [A] (int c, std::int64_t n) { return A * std::sin (2 * pi * (c == 0 ? 440.0 : 3000.0) * (double) n / 44100.0); });
    const auto om = render (orth, rc::ChannelMode::monoSum);
    const auto oin = asDouble (orth);
    const double a440 = db (amplitude (om[0], 440, 44100, 0, 44100) / amplitude (oin[0], 440, 44100, 0, 44100));
    const double a3k = db (amplitude (om[0], 3000, 44100, 0, 44100) / amplitude (oin[1], 3000, 44100, 0, 44100));
    std::printf ("channels (Cc): 440 Hz %.6f dB, 3 kHz %.6f dB re the input (expected %.6f dB)\n", a440, a3k, db (0.5));
    CHECK (std::abs (a440 - db (0.5)) < 1e-4);
    CHECK (std::abs (a3k - db (0.5)) < 1e-4);
    dump ("cc-orthogonal", oin, { om[0] }, "rate 44100\nfreqs 440 3000");

    // (Cd) four channels: the mean in channel order, bit for bit; identical channels keep their amplitude
    const auto four = pcmOf (44100, 44100, 4, [] (int c, std::int64_t n) { return (0.2 + 0.1 * c) * std::sin (2 * pi * 1000.0 * (double) n / 44100.0 + 0.4 * c); });
    const auto fm = render (four, rc::ChannelMode::monoSum);
    const auto fin = asDouble (four);
    std::size_t bad = 0;
    for (std::size_t n = 0; n < fin[0].size(); ++n) bad += fm[0][n] == ((((0.0 + fin[0][n]) + fin[1][n]) + fin[2][n]) + fin[3][n]) / 4.0 ? 0 : 1;
    CHECK (bad == 0);
    const auto same = pcmOf (44100, 44100, 4, [] (int, std::int64_t n) { return 0.6 * std::sin (2 * pi * 1000.0 * (double) n / 44100.0); });
    const auto sm = render (same, rc::ChannelMode::monoSum);
    const double keep = db (amplitude (sm[0], 1000, 44100, 0, 44100) / amplitude (asDouble (same)[0], 1000, 44100, 0, 44100));
    std::printf ("channels (Cd): four identical channels keep their amplitude: %.3g dB\n", keep);
    CHECK (std::abs (keep) < 1e-4);
    dump ("cd-four", fin, { fm[0] }, "rate 44100\nfreq 1000");
}

TEST_CASE ("channels tg.channels/1 in convert(): C -> 1 and 1 -> 2, with and without a rate change; refusals (DSP-SPECIFICATIONS 2.1 Ce Cf)", "[editor][channels]")
{
    const double A = 0.5, phi = pi / 3;
    const auto p = pcmOf (44100, 44100, 2, [A, phi] (int c, std::int64_t n) { return A * std::sin (2 * pi * 1000.0 * (double) n / 44100.0 + (c == 1 ? phi : 0.0)); });
    RenderedAudio a;
    a.sampleRate = 44100;
    a.channels = asDouble (p);
    // without a rate change: the formula, bit for bit
    REQUIRE (checkConversion (44100, 2, 44100, 1, validated()).ok());
    REQUIRE (checkConversion (44100, 1, 44100, 2, validated()).ok());
    // the default path while channelsByDefault is held: refused (unsupported_settings)
    CHECK (checkConversion (44100, 2, 44100, 1).ok() == channelsByDefault);
    CHECK (checkConversion (44100, 1, 48000, 2).ok() == channelsByDefault);
    const auto mono = convertAudio (a, 44100, 1);
    REQUIRE (mono.ok());
    std::size_t bad = 0;
    for (std::size_t n = 0; n < a.channels[0].size(); ++n) bad += mono->channels[0][n] == ((0.0 + a.channels[0][n]) + a.channels[1][n]) / 2.0 ? 0 : 1;
    CHECK (bad == 0);
    // with a rate change: r8brain's conversion of the formula's result, sample for sample
    RenderedAudio formula;
    formula.sampleRate = 44100;
    formula.channels = { mono->channels[0] };
    const auto viaChannels = convertAudio (a, 48000, 1), viaFormula = convertAudio (formula, 48000, 1);
    REQUIRE ((viaChannels.ok() && viaFormula.ok()));
    CHECK (viaChannels->channels == viaFormula->channels);
    CHECK (viaChannels->methods == std::vector<std::string> { "tg.channels/1", "r8brain.24/7.7" });
    // its level: A cos(pi/6), within 0.01 dB (the conversion's passband target), over 0.9 s of whole cycles
    const double level = db (amplitude (viaChannels->channels[0], 1000, 48000, 2400, 43200) / amplitude (a.channels[0], 1000, 44100, 0, 44100));
    std::printf ("channels (Ce): stereo (phi = pi/3) to mono, 44.1 -> 48 kHz: %.6f dB (expected %.6f dB)\n", level, db (std::cos (phi / 2)));
    CHECK (std::abs (level - db (std::cos (phi / 2))) < 0.01);
    // 1 -> 2 with a rate change: two identical channels, equal to the mono rate change
    const auto up = convertAudio (formula, 96000, 2), rateOnly = convertAudio (formula, 96000, 1);
    REQUIRE ((up.ok() && rateOnly.ok()));
    CHECK ((up->channels.size() == 2 && up->channels[0] == up->channels[1] && up->channels[0] == rateOnly->channels[0]));
    // through FileRenderer with validated() options: conversionKeyFor() equals each conversion's key
    const MemoryPcmSource src (p);
    FileRenderer f ({}, validated());
    svtest::TempDir tmp;
    sv::contracts::CancelToken cancel;
    for (const auto& [rate, channels] : std::vector<std::pair<double, int>> { { 0, 1 }, { 48000, 1 }, { 96000, 1 } })
    {
        RenderSettings s;
        s.sampleRate = rate;
        s.channels = channels;
        const auto key = f.conversionKeyFor (src.info(), s);
        const auto res = f.convert (src, s, tmp.path, cancel);
        INFO (rate << " Hz, " << channels << " channel(s): " << (res.ok() ? std::string ("ok") : res.error().message));
        REQUIRE ((key.ok() && res.ok()));
        CHECK (*key == res->key);
    }
    // still refused: 2 -> 3 and 3 -> 2
    CHECK (checkConversion (44100, 2, 44100, 3, validated()).error().code == "unsupported_settings");
    CHECK (checkConversion (44100, 3, 44100, 2, validated()).error().code == "unsupported_settings");

    // (Cf) recipe modes that do not fit, and too many polarity entries: the same from render() and keyFor()
    const auto m1 = pcmOf (44100, 4410, 1, [] (int, std::int64_t n) { return 0.2 * std::sin ((double) n); });
    struct Refusal { std::string name; const SourcePcm* pcm; rc::ChannelMode mode; std::optional<std::vector<bool>> flip; std::string code; };
    const std::vector<Refusal> refusals = {
        { "mid of mono", &m1, rc::ChannelMode::mid, std::nullopt, "channel_mode_mismatch" },
        { "swap of mono", &m1, rc::ChannelMode::swap, std::nullopt, "channel_mode_mismatch" },
        { "left of mono", &m1, rc::ChannelMode::left, std::nullopt, "channel_mode_mismatch" },
        { "mono to stereo of stereo", &p, rc::ChannelMode::monoToStereo, std::nullopt, "channel_mode_mismatch" },
        { "two flips for one output", &p, rc::ChannelMode::mid, std::vector<bool> { true, true }, "polarity_mismatch" },
    };
    for (const auto& rf : refusals)
    {
        INFO (rf.name);
        const MemoryPcmSource s (*rf.pcm);
        auto r = recipeFor (*rf.pcm);
        r.channels.mode = rf.mode;
        r.channels.invertPolarity = rf.flip;
        const auto key = f.keyFor (s.info(), r, {});
        const auto res = f.render (s, r, {}, tmp.path, cancel);
        REQUIRE_FALSE (key.ok());
        REQUIRE_FALSE (res.ok());
        CHECK (key.error().code == rf.code);
        CHECK (res.error().code == rf.code);
        CHECK (key.error().message == res.error().message);
    }
}
