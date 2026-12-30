// The filter, tg.svf/1 (SPEC-SVF-1 with addendum 1): criteria F1 to F13 on a set small enough for every run. The whole set is measured from outside
// by tests/dsp/svf/measure.py. The expected response is the analytic one of section 4, which shares nothing with the recursion.
#include "EffectTestSupport.h"
#include <complex>

using namespace svtest::effects;

namespace {

constexpr double pi = 3.14159265358979323846;
using rc::FilterShape;
constexpr FilterShape shapes[] = { FilterShape::lowpass, FilterShape::highpass, FilterShape::bandpass, FilterShape::notch };

rc::Effect filter (FilterShape s, double fc, double r, int slope, const std::string& algorithm = "tg.svf/1")
{ return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, algorithm, std::nullopt, rc::FilterParams { s, fc, r, slope } }; }

std::complex<double> analytic (FilterShape shape, double f, double fc, double r, int slope, double fs)
{
    const std::complex<double> s (0, std::tan (pi * f / fs) / std::tan (pi * fc / fs));
    const double q = 0.5 * std::pow (40.0, r), qa = 1 / (2 * std::cos (pi / 8)), w = std::sqrt (std::sqrt (2.0) - 1);
    std::complex<double> h = 1;
    for (int i = 0; i < slope / 12; ++i)
    {
        const double k = slope == 12 ? q : shape == FilterShape::bandpass ? q * w : shape == FilterShape::notch ? q / w : i == 0 ? qa : q / qa;
        h *= (shape == FilterShape::lowpass ? 1.0 : shape == FilterShape::highpass ? s * s : shape == FilterShape::bandpass ? s / k : s * s + 1.0) / (s * s + s / k + 1.0);
    }
    return h;
}

std::vector<double> through (const std::vector<float>& x, const rc::Effect& e, int rate = 44100)
{
    const auto out = renderWith (toPcm ({ x }, rate), { e });
    REQUIRE (out.ok());
    return out->channels[0];
}

} // namespace

TEST_CASE ("filter F1 F2 F4: the response is the analytic one, every shape and slope", "[editor][dsp][filter]")
{
    double worst = 0, small = 0;
    for (const int fs : { 8000, 44100, 96000 })
        for (const double fc : { 100.0, 1000.0, 0.45 * fs > 30000 ? 30000 : 0.45 * fs })
            for (const auto shape : shapes)
                for (const int slope : { 12, 24 })
                    for (const double r : { 0.0, 0.0939509, 0.5 })
                    {
                        std::vector<float> x ((std::size_t) fs, 0.0f);      // 53 nepers of the slowest setting: long enough that nothing is cut off
                        x[0] = 1;
                        const auto h = through (x, filter (shape, fc, r, slope), fs);
                        for (double f = 20; f < 0.4 * fs; f *= 1.7)
                        {
                            for (const double at : { f, fc })
                            {
                                if (at > 0.4 * fs) continue;
                                const std::complex<double> turn = std::polar (1.0, -2 * pi * at / fs);
                                std::complex<double> sum = 0;
                                for (std::size_t n = h.size(); n-- > 0;) sum = sum * turn + h[n];
                                const auto a = analytic (shape, at, fc, r, slope, fs);
                                if (std::abs (a) >= 1e-3) worst = std::max (worst, std::abs (20 * std::log10 (std::abs (sum) / std::abs (a))));
                                else small = std::max (small, std::abs (sum - a));
                            }
                        }
                    }
    INFO ("worst " << worst << " dB; under -60 dB " << small);
    CHECK (worst <= 0.01);
    CHECK (small <= 1.15e-6);
}

TEST_CASE ("filter F7 F9: after full-scale sound it comes to exact silence, with no tiny values, and silence stays silence", "[editor][dsp][filter]")
{
    for (const auto shape : shapes)
        for (const int slope : { 12, 24 })
            for (const double fc : { 100.0, 3600.0 })
                for (const double r : { 0.0, 1.0 })
                {
                    auto x = noise (8000, 77);
                    x.resize (8000 * 14);                     // the bound of the addendum at 100 Hz and 8 kHz is 12.0 s
                    const auto y = through (x, filter (shape, fc, r, slope), 8000);
                    bool finite = true, tiny = false;
                    for (double v : y) { finite = finite && std::isfinite (v); tiny = tiny || (v != 0 && std::abs (v) < std::ldexp (1.0, -126)); }
                    INFO (rc::toString (shape) << " " << slope << " " << fc << " " << r);
                    CHECK (finite);
                    CHECK_FALSE (tiny);
                    CHECK (std::all_of (y.begin() + 8000 * 13, y.end(), [] (double v) { return v == 0; }));
                    const auto silent = through (std::vector<float> (4000, 0.0f), filter (shape, fc, r, slope), 8000);
                    CHECK (std::all_of (silent.begin(), silent.end(), [] (double v) { return v == 0; }));
                }
}

TEST_CASE ("filter F8: nothing in it limits or turns down; what is over full scale is counted by the encoder", "[editor][dsp][filter]")
{
    const double limits[] = { 28.8, 28.8, 2.2, 8.4 };
    int i = 0;
    for (const auto shape : shapes)
    {
        for (const int slope : { 12, 24 })
        {
            const auto e = filter (shape, 1000, 1, slope);
            std::vector<float> x (44100, 0.0f);
            x[0] = 1;
            const auto h = through (x, e);
            double sum = 0;
            for (std::size_t n = 0; n < h.size(); ++n) { sum += std::abs (h[n]); x[h.size() - 1 - n] = h[n] < 0 ? -1.0f : 1.0f; }     // the sound that grows most
            const auto pcm = toPcm ({ x });
            const auto loud = renderWith (pcm, { e });
            REQUIRE (loud.ok());
            CHECK (std::abs (20 * std::log10 (loud->peakBeforeNormalise / sum)) <= 0.01);
            CHECK (20 * std::log10 (sum) < limits[i]);
            std::int64_t over = 0;
            for (double v : loud->channels[0]) { const double q = std::nearbyint (v * 32768); over += q > 32767 || q < -32768; }
            rd::EncodeStats stats;
            rd::encodeWav (*loud, { 44100, 16, false, 1, "none", "wav", {} }, &stats);
            CHECK (over > 0);
            CHECK (stats.clippedSamples == over);
            auto half = x;
            for (auto& v : half) v *= 0.5f;
            const auto quiet = through (half, e);
            double off = 0;
            for (std::size_t n = 0; n < quiet.size(); ++n) off = std::max (off, std::abs (2 * quiet[n] - loud->channels[0][n]));
            CHECK (off <= 1e-12);
        }
        ++i;
    }
}

TEST_CASE ("filter F10 F11: channels alike stay alike, exchanged channels are exchanged, bypass is the input", "[editor][dsp][filter]")
{
    auto a = noise (6000, 5), b = noise (6000, 9);
    a[10] = -0.0f;
    for (const auto shape : shapes)
        for (const int slope : { 12, 24 })
        {
            auto e = filter (shape, 900, 0.8, slope);
            const auto ab = renderWith (toPcm ({ a, b }), { e }), ba = renderWith (toPcm ({ b, a }), { e }), aa = renderWith (toPcm ({ a, a }), { e });
            REQUIRE ((ab.ok() && ba.ok() && aa.ok()));
            CHECK (sameBits (ab->channels[0], ba->channels[1]));
            CHECK (sameBits (ab->channels[1], ba->channels[0]));
            CHECK (sameBits (aa->channels[0], aa->channels[1]));
            CHECK (sameBits (aa->channels[0], ab->channels[0]));
            CHECK (ab->methods == std::vector<std::string> { "tg.svf/1" });
            e.bypass = true;
            const auto off = renderWith (toPcm ({ a, b }), { e });
            REQUIRE (off.ok());
            CHECK (sameBits (off->channels[0], std::vector<double> (a.begin(), a.end())));
            CHECK (off->methods.empty());
        }
}

TEST_CASE ("filter: its place is where the chain says, after pitch and before the fades and the gain", "[editor][render][filter]")
{
    const auto pcm = toPcm ({ noise (8000, 3, 0.2f) });
    const auto lp = filter (FilterShape::lowpass, 500, 0.6, 24);
    const rc::Effect sampler { "11111111-2222-4333-8444-555555555555", false, "tg.vintage/1", std::nullopt, rc::VintageSamplerParams { rc::SamplerMachine::sp1200, 0.5, 1 } };
    const auto one = renderWith (pcm, { lp, sampler }), two = renderWith (pcm, { sampler, lp });
    REQUIRE ((one.ok() && two.ok()));
    CHECK (one->channels != two->channels);
    CHECK (one->methods == std::vector<std::string> { "tg.svf/1", "tg.vintage/1" });
    CHECK (two->methods == std::vector<std::string> { "tg.vintage/1", "tg.svf/1" });
    // the same as filtering the pitched sound: nothing of the filter depends on the stages round it
    auto r = recipeFor (pcm);
    r.pitch.transposeSemitones = 12;
    const auto pitched = rd::renderAudio (pcm, r);
    r.effects = { lp };
    r.level.gainDb = -6;
    const auto whole = rd::renderAudio (pcm, r);
    REQUIRE ((pitched.ok() && whole.ok()));
    CHECK (whole->frames() == pitched->frames());
    const auto g = std::pow (10.0, -6 / 20.0);
    // a low tone passes, a high one does not: 24 dB per octave above the cut-off
    CHECK (whole->peakBeforeNormalise < g * pitched->peakBeforeNormalise);
}

TEST_CASE ("filter F13: what is outside its limits is refused with the reason, by render() and keyFor() alike", "[editor][render][filter][refusals]")
{
    auto ask = [] (int fs, const rc::Effect& e)
    {
        const auto pcm = toPcm ({ noise (2000, 3) }, fs);
        auto r = recipeFor (pcm);
        r.effects = { e };
        return refusal (pcm, r);
    };
    auto has = [] (const std::string& text, const char* words) { INFO (text); return text.find (words) != std::string::npos; };
    for (int slope : { 6, 18, 36, 48 })
    {
        const auto t = ask (44100, filter (FilterShape::lowpass, 1000, 0.5, slope));
        CHECK (has (t, "unsupported_stage"));
        CHECK (has (t, (std::to_string (slope) + " dB").c_str()));
    }
    CHECK (has (ask (44100, filter (FilterShape::lowpass, 19.99, 0.5, 12)), "20 Hz"));
    for (const auto& [fs, top] : std::vector<std::pair<int, double>> { { 8000, 3600 }, { 44100, 19845 }, { 48000, 21600 }, { 66000, 29700 }, { 96000, 30000 }, { 192000, 30000 } })
        for (const auto shape : shapes)
        {
            CHECK (ask (fs, filter (shape, top, 1, 24)) == "RENDERED");
            CHECK (ask (fs, filter (shape, 20, 1, 24)) == "RENDERED");
            const auto over = ask (fs, filter (shape, std::nextafter (top, 1e9), 0, 24));
            CHECK (has (over, top == 30000 ? "invalid_recipe" : "unsupported_stage"));      // 30 kHz is the schema's own limit
            if (top < 30000) CHECK (has (over, "of this rate"));
        }
    CHECK (has (ask (44100, filter (FilterShape::notch, 1000, 0, 12, "tg.svf/2")), "unsupported_algorithm"));
    // never another algorithm, also for a caller that takes other renderer versions
    const auto pcm = toPcm ({ noise (2000, 3) });
    auto r = recipeFor (pcm);
    r.effects = { filter (FilterShape::notch, 1000, 0, 12, "tg.svf/2") };
    rd::RenderOptions any;
    any.acceptVersionMismatch = true;
    CHECK_FALSE (rd::renderAudio (pcm, r, any).ok());
    // bypassed, it asks for nothing
    r.effects[0].bypass = true;
    CHECK (rd::renderAudio (pcm, r).ok());
}

TEST_CASE ("filter F12: the same input gives the same bytes, here and on every platform", "[editor][render][filter][golden][print-on-pass]")
{
    std::vector<std::pair<std::string, std::string>> made;
    for (const int fs : { 44100, 48000, 96000 })
        for (const auto shape : shapes)
            for (const int slope : { 12, 24 })
            {
                const auto pcm = toPcm ({ noise (20000, 101), noise (20000, 102) }, fs);
                const auto e = filter (shape, slope == 12 ? 320.5 : 6100, slope == 12 ? 0.3 : 0.9, slope);
                const auto a = renderWith (pcm, { e }), b = renderWith (pcm, { e });
                REQUIRE ((a.ok() && b.ok()));
                REQUIRE (hashOf (a->channels) == hashOf (b->channels));
                made.emplace_back (std::string (rc::toString (shape)) + " " + std::to_string (slope) + " at " + std::to_string (fs), hashOf (a->channels));
            }
    checkGolden ("filter_golden.json", made);
}
