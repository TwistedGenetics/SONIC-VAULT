// The transient shaper, tg.transient/1 (SPEC-TRANSIENT-1 with addendum 1): criteria T2 to T14 on a set small enough for every run. The comparison with the
// independent reference (T1) and the separate sounds are measured from outside by tests/dsp/transient/measure.py.
#include "EffectTestSupport.h"

using namespace svtest::effects;

namespace {

constexpr double pi = 3.14159265358979323846;

rc::Effect shaper (double attack, double sustain, std::optional<double> speed = 0.5, const std::string& algorithm = "tg.transient/1")
{ return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", false, algorithm, std::nullopt, rc::TransientParams { attack, sustain, speed } }; }

Channels through (const std::vector<std::vector<float>>& x, const rc::Effect& e, int rate = 44100)
{
    const auto out = renderWith (toPcm (x, rate), { e });
    REQUIRE (out.ok());
    REQUIRE (out->frames() == (std::int64_t) x[0].size());
    return out->channels;
}
/** T5's hit: at 100 ms, 0.8 s long. */
std::vector<float> hit (double tone, double decayMs, int fs = 44100)
{
    std::vector<float> x;
    for (int n = 0; n < (int) (0.8 * fs); ++n)
    {
        const double t = (double) n / fs - 0.1;
        x.push_back (t < 0 ? 0.0f : (float) (0.5 * std::min (1.0, t * 1000 / 0.2) * std::exp (-t * 1000 / decayMs) * std::sin (2 * pi * tone * t + 1.2)));
    }
    return x;
}
template <class V> double level (const V& x, int fs, double aMs, double bMs, int at)
{
    double sum = 0; int count = 0;
    for (int n = at + (int) (aMs * fs / 1000); n < at + (int) (bMs * fs / 1000); ++n, ++count) sum += (double) x[(std::size_t) n] * (double) x[(std::size_t) n];
    return 10 * std::log10 (sum / count + 1e-15);
}
std::vector<double> asDouble (const std::vector<float>& x) { return { x.begin(), x.end() }; }

} // namespace

TEST_CASE ("transient T2 T9: bypass and 0 dB keep every byte; so does a sound that is never over -60 dBFS; silence stays silence", "[editor][dsp][transient]")
{
    auto a = noise (6000, 5), b = noise (6000, 9);
    a[10] = -0.0f; b[4000] = -0.0f;
    auto off = shaper (12, -12);
    off.bypass = true;
    for (const auto& e : { off, shaper (0, 0), shaper (0, 0, std::nullopt), shaper (-0.0, 0, 1) })
    {
        const auto two = through ({ a, b }, e), one = through ({ a }, e);
        CHECK (sameBits (two[0], asDouble (a)));
        CHECK (sameBits (two[1], asDouble (b)));
        CHECK (sameBits (one[0], asDouble (a)));
    }
    auto quiet = noise (44100, 7, 0.00099f);
    quiet[100] = -0.0f;
    for (double p : { 0.0, 0.5, 1.0 })
        for (const auto& [at, su] : { std::pair { 12.0, 12.0 }, { 12.0, -12.0 }, { -12.0, 12.0 }, { -12.0, -12.0 } })
        {
            CHECK (sameBits (through ({ quiet }, shaper (at, su, p))[0], asDouble (quiet)));
            CHECK (sameBits (through ({ std::vector<float> (5000, 0.0f) }, shaper (at, su, p))[0], std::vector<double> (5000, 0.0)));
            auto end = hit (200, 20);
            end.resize (44100 * 3, 0.0f);
            const auto y = through ({ end }, shaper (at, su, p))[0];
            CHECK (std::all_of (y.begin() + 44100, y.end(), [] (double v) { return v == 0; }));
        }
}

TEST_CASE ("transient T3 T12: never more than 12 dB, and never a jump", "[editor][dsp][transient]")
{
    std::vector<float> x;
    for (int n = 0; n < 3 * 44100; ++n) x.push_back ((n / 2000) % 2 ? 1.0f : 1e-4f);
    for (double v : { 12.0, -12.0 })
    {
        const auto y = through ({ x }, shaper (v, v, 1))[0];
        double most = 0, move = 0, before = 0;
        for (std::size_t n = 0; n < y.size(); ++n)
        {
            const double g = 20 * std::log10 (y[n] / (double) x[n]);
            most = std::max (most, std::abs (g));
            if (n > 0) move = std::max (move, std::abs (g - before));
            before = g;
        }
        CHECK (most <= 12 + 1e-9);
        CHECK (most > 11);
        CHECK (move <= 0.6);
    }
}

TEST_CASE ("transient T4: a steady tone of 30 Hz and above is left alone, bit for bit", "[editor][dsp][transient]")
{
    for (double f : { 30.0, 40.0, 55.0, 110.0, 440.0, 5000.0 })
        for (double p : { 0.0, 0.5, 1.0 })
        {
            std::vector<float> x;
            for (int n = 0; n < 3 * 44100; ++n) x.push_back ((float) (0.5 * std::sin (2 * pi * f * n / 44100)));
            const auto y = through ({ x }, shaper (12, 12, p))[0];
            bool same = true;
            for (std::size_t n = 2 * 44100; n < y.size() - 44; ++n) same = same && y[n] == (double) x[n];
            INFO (f << " Hz, speed " << p);
            CHECK (same);
        }
}

TEST_CASE ("transient T5 T6 T7: Attack changes the beginning of a hit, Sustain what comes after, also in a fast break", "[editor][dsp][transient]")
{
    const int at = 4410;
    for (const auto& [tone, decay] : { std::pair { 60.0, 120.0 }, { 200.0, 60.0 }, { 3000.0, 30.0 }, { 8000.0, 10.0 } })
    {
        const auto x = hit (tone, decay);
        auto change = [&, &x = x] (double a, double s, double from, double to) { return level (through ({ x }, shaper (a, s))[0], 44100, from, to, at) - level (x, 44100, from, to, at); };
        INFO (tone << " Hz");
        CHECK (change (12, 0, 0, 10) >= 11);
        CHECK (change (-12, 0, 0, 10) <= -11);
        CHECK (std::abs (change (12, 0, 60, 200)) < 0.1);
        CHECK (std::abs (change (-12, 0, 60, 200)) < 0.1);
        CHECK (change (0, 12, 60, 200) >= 6);
        CHECK (change (0, -12, 60, 200) <= -6);
        CHECK (std::abs (change (0, 12, 0, 10)) < 0.1);
        CHECK (std::abs (change (0, -12, 0, 10)) < 0.1);
    }
    std::vector<float> hits;
    const int one = (int) (0.088 * 44100);
    for (int i = 0; i < 12; ++i)
        for (int n = 0; n < one; ++n)
        {
            const double t = n / 44100.0;
            hits.push_back ((float) (0.5 * std::min (1.0, t * 1000 / 0.2) * std::exp (-t * 1000 / 40) * std::sin (2 * pi * 200 * t + 1.2)));
        }
    CHECK (level (through ({ hits }, shaper (12, 0))[0], 44100, 0, 5, 8 * one) - level (hits, 44100, 0, 5, 8 * one) >= 9);
}

TEST_CASE ("transient T8: one gain for both channels, decided by the louder", "[editor][dsp][transient]")
{
    const auto a = hit (200, 60), b = noise ((int) a.size(), 9, 0.1f);
    std::vector<float> turned;
    for (float v : a) turned.push_back (-v);
    for (const auto& e : { shaper (12, -12), shaper (-12, 12, 1) })
    {
        const auto ab = through ({ a, b }, e), ba = through ({ b, a }, e), aa = through ({ a, a }, e), opposed = through ({ a, turned }, e), alone = through ({ a }, e);
        CHECK (sameBits (ab[0], ba[1]));
        CHECK (sameBits (ab[1], ba[0]));
        CHECK (sameBits (aa[0], aa[1]));
        CHECK (sameBits (aa[0], alone[0]));
        double off = 0; bool opposite = true;
        for (std::size_t n = 0; n < a.size(); ++n)
        {
            opposite = opposite && opposed[0][n] == -opposed[1][n];
            if (std::abs (ab[0][n]) > 1e-6 && std::abs (ab[1][n]) > 1e-6 && std::abs (a[n]) > 1e-6f && std::abs (b[n]) > 1e-6f)
                off = std::max (off, std::abs (ab[0][n] / (double) a[n] - ab[1][n] / (double) b[n]));
        }
        CHECK (off <= 1e-12);
        CHECK (opposite);
    }
}

TEST_CASE ("transient T10: the same change in dB at 44.1, 48 and 96 kHz", "[editor][dsp][transient]")
{
    for (const auto& [a, s] : { std::pair { 12.0, -12.0 }, { -12.0, 12.0 } })
        for (const auto& [from, to] : { std::pair { 0.0, 10.0 }, { 20.0, 60.0 }, { 60.0, 200.0 } })
        {
            double lo = 1e9, hi = -1e9;
            for (int fs : { 44100, 48000, 96000 })
            {
                const auto x = hit (200, 60, fs);
                const double c = level (through ({ x }, shaper (a, s), fs)[0], fs, from, to, fs / 10) - level (x, fs, from, to, fs / 10);
                lo = std::min (lo, c); hi = std::max (hi, c);
            }
            CHECK (hi - lo <= 0.1);
        }
}

TEST_CASE ("transient: only the last millisecond before a hit is touched, and nothing is late", "[editor][dsp][transient]")
{
    std::vector<float> x (44100, 0.003f);                       // quiet, above the floor
    for (std::size_t n = 20000; n < 20400; ++n) x[n] = n % 2 ? 0.9f : -0.9f;
    for (double a : { 12.0, -12.0 })
    {
        const auto y = through ({ x }, shaper (a, 0))[0];
        bool before = true;
        for (std::size_t n = 10000; n < 20000 - 44; ++n) before = before && y[n] == (double) x[n];
        CHECK (before);
        CHECK (y[19999] != (double) x[19999]);                  // the look-ahead: said in the specification, not hidden
    }
    std::vector<float> one (4000, 0.0f);
    one[2000] = 1;
    const auto y = through ({ one }, shaper (12, 12))[0];
    for (std::size_t n = 0; n < y.size(); ++n) if (y[n] != 0) CHECK (n == 2000);
    CHECK (y[2000] > 1);                                       // over full scale is kept: nothing clips here
    for (int frames : { 1, 2, 43, 44, 45 }) CHECK (through ({ noise (frames, 3) }, shaper (12, -12))[0].size() == (std::size_t) frames);
}

TEST_CASE ("transient T14: beyond 12 dB, and another algorithm, are refused with the reason, by render() and keyFor() alike", "[editor][render][transient][refusals]")
{
    const auto pcm = toPcm ({ noise (2000, 3) });
    auto ask = [&] (const rc::Effect& e) { auto r = recipeFor (pcm); r.effects = { e }; return refusal (pcm, r); };
    auto has = [] (const std::string& text, const char* words) { INFO (text); return text.find (words) != std::string::npos; };
    for (double v : { 12.000001, -12.000001, 24.0, -24.0 })
    {
        CHECK (has (ask (shaper (v, 0)), "unsupported_stage: a transient shaper with attack"));
        CHECK (has (ask (shaper (0, v)), "unsupported_stage: a transient shaper with sustain"));
    }
    CHECK (has (ask (shaper (24.5, 0)), "invalid_recipe"));
    for (double v : { 12.0, -12.0 }) { CHECK (ask (shaper (v, -v, 0)) == "RENDERED"); CHECK (ask (shaper (v, v, std::nullopt)) == "RENDERED"); }
    CHECK (has (ask (shaper (6, 0, 0.5, "tg.transient/2")), "unsupported_algorithm"));
    auto r = recipeFor (pcm);
    r.effects = { shaper (6, 0, 0.5, "tg.transient/2") };
    rd::RenderOptions any;
    any.acceptVersionMismatch = true;
    CHECK_FALSE (rd::renderAudio (pcm, r, any).ok());
    r.effects[0].bypass = true;
    CHECK (rd::renderAudio (pcm, r).ok());
    // an absent speed is 0.5
    CHECK (sameBits (through ({ noise (2000, 3) }, shaper (6, -6, std::nullopt))[0], through ({ noise (2000, 3) }, shaper (6, -6, 0.5))[0]));
}

TEST_CASE ("transient T11: the same input gives the same bytes, here and on every platform", "[editor][render][transient][golden][print-on-pass]")
{
    std::vector<std::pair<std::string, std::string>> made;
    for (const int fs : { 44100, 48000, 96000 })
        for (const double p : { 0.0, 0.5, 1.0 })
            for (const auto& [a, s] : { std::pair { 12.0, -7.5 }, { -9.0, 12.0 } })
            {
                // 16-bit noise in bursts of 2,500 frames, each falling in ten steps by whole shifts: the same numbers everywhere
                std::vector<std::vector<float>> x;
                for (int seed : { 101, 102 })
                {
                    auto v = noise (20000, seed);
                    for (std::size_t n = 0; n < v.size(); ++n) v[n] = std::ldexp (v[n], -(int) (n % 2500 / 250));
                    x.push_back (v);
                }
                const auto pcm = toPcm (x, fs);
                const auto one = renderWith (pcm, { shaper (a, s, p) }), two = renderWith (pcm, { shaper (a, s, p) });
                REQUIRE ((one.ok() && two.ok()));
                REQUIRE (hashOf (one->channels) == hashOf (two->channels));
                CHECK (one->methods == std::vector<std::string> { "tg.transient/1" });
                made.emplace_back ("attack " + std::to_string ((int) a) + " speed " + std::to_string ((int) (p * 10)) + "/10 at " + std::to_string (fs), hashOf (one->channels));
            }
    checkGolden ("transient_golden.json", made);
}
