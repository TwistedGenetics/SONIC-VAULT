// Export conversion in convert() (DSP-SPECIFICATIONS.md §9, seventh increment; §9.1 source rates from 8 to
// 192 kHz, 14 December 2026), measured as §9 specifies,
// against analytic references, through the core's convertAudio (what convert() runs between reading and
// encoding) and, for the byte-level checks, through FileRenderer::convert itself. The targets (Xa)-(Xj)
// were committed before these measurements (f1c7265). With SV_CONVERT_DUMP=<dir> the float64 outputs
// and this test's values are written in the format of tools/check_resampling.py (with the ratio column),
// so SciPy can re-measure them.
#include "EditorTestSupport.h"
#include "SineFit.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <vector>

using namespace sv::render;
using namespace svtest::sinefit;

namespace {

struct Pair { int source, target; };
// §9: the six pairs between the export rates; §9.1: eleven other source rates (8 to 192 kHz, among them the
// Amiga's 8,363 Hz, the SP-1200's 26,040 Hz and the S900's 40 kHz), each to the three export rates
const std::vector<Pair> pairs = []
{
    std::vector<Pair> v { { 44100, 48000 }, { 44100, 96000 }, { 48000, 44100 }, { 48000, 96000 }, { 96000, 44100 }, { 96000, 48000 } };
    for (int s : { 8000, 8363, 11025, 16000, 22050, 26040, 32000, 40000, 88200, 176400, 192000 })
        for (int t : exportRates) v.push_back ({ s, t });
    return v;
}();

std::string tag (const Pair& p) { return std::to_string (p.source) + "_" + std::to_string (p.target); }
double lowerNyquist (const Pair& p) { return std::min (p.source, p.target) / 2.0; }
double db (double x) { return 20 * std::log10 (x); }

/** One second of a float32 tone a sin(2 pi f n / fs), held as double (what convert() reads). */
std::vector<double> tone (double hz, double amplitude, int rate)
{
    std::vector<double> x ((std::size_t) rate);
    for (int n = 0; n < rate; ++n) x[(std::size_t) n] = (double) (float) (amplitude * std::sin (2 * pi * hz * (double) n / rate));
    return x;
}

std::vector<double> convertMono (const std::vector<double>& x, const Pair& p)
{
    RenderedAudio a;
    a.sampleRate = p.source;
    a.channels = { x };
    auto r = convertAudio (std::move (a), p.target, 1);
    if (! r) FAIL (r.error().code << ": " << r.error().message);
    return std::move (r).value().channels[0];
}

// Dumps for tools/check_resampling.py: <name>.f64 and a row: name, kind, output rate, 0, 0, input Hz,
// amplitude, this test's value, ratio (input time per output sample, in the repitch tool's sense: the
// impulse is expected at 20000 / ratio; 1 for the phase delay, whose ideal phase is 2 pi f m / target).
void dump (const std::string& name, const std::string& kind, int rate, double hz, double amplitude, double value, double ratio, const std::vector<double>& y)
{
    const char* dir = std::getenv ("SV_CONVERT_DUMP");
    if (! dir) return;
    std::ofstream (std::string (dir) + "/" + name + ".f64", std::ios::binary).write ((const char*) y.data(), (std::streamsize) (y.size() * sizeof (double)));
    std::ofstream (std::string (dir) + "/measures.tsv", std::ios::app) << std::setprecision (17) << name << "\t" << kind << "\t" << rate << "\t0\t0\t" << hz
                                                                       << "\t" << amplitude << "\t" << value << "\t" << ratio << "\n";
}

} // namespace

TEST_CASE ("conversion: output length, silence, channels, and keys (DSP-SPECIFICATIONS 9 Xi Xj)", "[editor][render][convert]")
{
    // (Xj) lengths: round-half-even(N x target / source), from Python's round(Fraction(N * target, source));
    // 96 -> 48 kHz at N = 1 and 147 and 48007 are exact ties (0.5, 73.5, 24003.5 -> 0, 74, 24004)
    struct Lengths { int source, target; std::array<std::int64_t, 6> out; };
    const std::array<std::int64_t, 6> ns { 1, 2, 147, 160, 44100, 48007 };
    const std::array<Lengths, 39> lengths { {
        { 44100, 48000, { 1, 2, 160, 174, 48000, 52253 } },
        { 44100, 96000, { 2, 4, 320, 348, 96000, 104505 } },
        { 48000, 44100, { 1, 2, 135, 147, 40517, 44106 } },
        { 48000, 96000, { 2, 4, 294, 320, 88200, 96014 } },
        { 96000, 44100, { 0, 1, 68, 74, 20258, 22053 } },
        { 96000, 48000, { 0, 1, 74, 80, 22050, 24004 } },
        // §9.1, from Python's round(Fraction(N * target, source)) (14 December 2026)
        { 8000, 44100, { 6, 11, 810, 882, 243101, 264639 } },
        { 8000, 48000, { 6, 12, 882, 960, 264600, 288042 } },
        { 8000, 96000, { 12, 24, 1764, 1920, 529200, 576084 } },
        { 8363, 44100, { 5, 11, 775, 844, 232549, 253152 } },
        { 8363, 48000, { 6, 11, 844, 918, 253115, 275539 } },
        { 8363, 96000, { 11, 23, 1687, 1837, 506230, 551079 } },
        { 11025, 44100, { 4, 8, 588, 640, 176400, 192028 } },
        { 11025, 48000, { 4, 9, 640, 697, 192000, 209010 } },
        { 11025, 96000, { 9, 17, 1280, 1393, 384000, 418020 } },
        { 16000, 44100, { 3, 6, 405, 441, 121551, 132319 } },
        { 16000, 48000, { 3, 6, 441, 480, 132300, 144021 } },
        { 16000, 96000, { 6, 12, 882, 960, 264600, 288042 } },
        { 22050, 44100, { 2, 4, 294, 320, 88200, 96014 } },
        { 22050, 48000, { 2, 4, 320, 348, 96000, 104505 } },
        { 22050, 96000, { 4, 9, 640, 697, 192000, 209010 } },
        { 26040, 44100, { 2, 3, 249, 271, 74685, 81302 } },
        { 26040, 48000, { 2, 4, 271, 295, 81290, 88492 } },
        { 26040, 96000, { 4, 7, 542, 590, 162581, 176984 } },
        { 32000, 44100, { 1, 3, 203, 220, 60775, 66160 } },
        { 32000, 48000, { 2, 3, 220, 240, 66150, 72010 } },
        { 32000, 96000, { 3, 6, 441, 480, 132300, 144021 } },
        { 40000, 44100, { 1, 2, 162, 176, 48620, 52928 } },
        { 40000, 48000, { 1, 2, 176, 192, 52920, 57608 } },
        { 40000, 96000, { 2, 5, 353, 384, 105840, 115217 } },
        { 88200, 44100, { 0, 1, 74, 80, 22050, 24004 } },
        { 88200, 48000, { 1, 1, 80, 87, 24000, 26126 } },
        { 88200, 96000, { 1, 2, 160, 174, 48000, 52253 } },
        { 176400, 44100, { 0, 0, 37, 40, 11025, 12002 } },
        { 176400, 48000, { 0, 1, 40, 44, 12000, 13063 } },
        { 176400, 96000, { 1, 1, 80, 87, 24000, 26126 } },
        { 192000, 44100, { 0, 0, 34, 37, 10129, 11027 } },
        { 192000, 48000, { 0, 0, 37, 40, 11025, 12002 } },
        { 192000, 96000, { 0, 1, 74, 80, 22050, 24004 } },
    } };
    for (const auto& l : lengths)
        for (std::size_t k = 0; k < ns.size(); ++k)
        {
            INFO (l.source << " -> " << l.target << ", N = " << ns[k]);
            CHECK (convertedFrames (ns[k], l.source, l.target) == l.out[k]);
            std::vector<double> x ((std::size_t) ns[k], 0.25);
            CHECK ((std::int64_t) convertMono (x, { l.source, l.target }).size() == l.out[k]);
        }
    CHECK (convertedFrames (3, 96000, 48000) == 2);   // 1.5 -> 2
    CHECK (convertedFrames (5, 96000, 48000) == 2);   // 2.5 -> 2

    // (Xi) silence in, silence out
    for (const auto& p : pairs)
    {
        const auto y = convertMono (std::vector<double> ((std::size_t) p.source, 0.0), p);
        INFO (tag (p));
        CHECK (std::all_of (y.begin(), y.end(), [] (double v) { return v == 0.0; }));
    }

    // channels, bit for bit against tg.channels/1 (§2): from 16-bit integer sources, (L + R)/2 is exact
    const auto ints = svtest::editor::integerSignal ("lcg", 4410, 2, 9);
    SourcePcm stereo;
    stereo.sampleRate = 44100;
    stereo.channels.assign (2, {});
    for (std::size_t i = 0; i < ints.size(); ++i) stereo.channels[i % 2].push_back ((float) ints[i] / 32768.0f);
    RenderedAudio a;
    a.sampleRate = 44100;
    for (const auto& c : stereo.channels) a.channels.emplace_back (c.begin(), c.end());
    const auto mono = convertAudio (a, 44100, 1);
    REQUIRE (mono.ok());
    REQUIRE (mono->channels.size() == 1);
    bool exact = true;
    for (std::size_t n = 0; n < mono->channels[0].size(); ++n)
        exact = exact && mono->channels[0][n] == ((double) stereo.channels[0][n] + (double) stereo.channels[1][n]) / 2.0;
    CHECK (exact);
    RenderedAudio single;
    single.sampleRate = 44100;
    single.channels = { a.channels[0] };
    const auto up = convertAudio (single, 44100, 2);
    REQUIRE (up.ok());
    REQUIRE (up->channels.size() == 2);
    CHECK (up->channels[0] == a.channels[0]);
    CHECK (up->channels[1] == a.channels[0]);

    // through convert(): stereo -> mono at 48 kHz equals the same rate change of a source that already
    // holds (L + R)/2 (exact in float32 for 16-bit material), byte for byte; 1 -> 2 at 96 kHz gives two
    // identical channels equal to the mono rate change
    SourcePcm summed;
    summed.sampleRate = 44100;
    summed.channels.assign (1, {});
    for (std::size_t n = 0; n < stereo.channels[0].size(); ++n)
    {
        const double m = ((double) stereo.channels[0][n] + (double) stereo.channels[1][n]) / 2.0;
        REQUIRE ((double) (float) m == m);
        summed.channels[0].push_back ((float) m);
    }
    RenderOptions proposed;
    proposed.enableProposedMethods = true;
    FileRenderer f ({}, proposed);
    svtest::TempDir tmp;
    sv::contracts::CancelToken cancel;
    const MemoryPcmSource stereoSrc (stereo), summedSrc (summed);
    RenderSettings toMono48;
    toMono48.sampleRate = 48000;
    toMono48.channels = 1;
    RenderSettings to48;
    to48.sampleRate = 48000;
    const auto viaSum = f.convert (stereoSrc, toMono48, tmp.path, cancel), viaMono = f.convert (summedSrc, to48, tmp.path, cancel);
    REQUIRE ((viaSum.ok() && viaMono.ok()));
    CHECK (viaSum->outputSha256 == viaMono->outputSha256);
    CHECK (viaSum->frames == 4800);   // 4410 frames at 44.1 kHz
    // keys: conversionKeyFor gives each convert()'s key (render/1.2)
    CHECK (*f.conversionKeyFor (stereoSrc.info(), toMono48) == viaSum->key);
    CHECK (*f.conversionKeyFor (summedSrc.info(), to48) == viaMono->key);
    RenderedAudio m48;
    m48.sampleRate = 44100;
    m48.channels = { std::vector<double> (summed.channels[0].begin(), summed.channels[0].end()) };
    const auto upAndRate = convertAudio (m48, 96000, 2), rateOnly = convertAudio (m48, 96000, 1);
    REQUIRE ((upAndRate.ok() && rateOnly.ok()));
    CHECK (upAndRate->channels[0] == upAndRate->channels[1]);
    CHECK (upAndRate->channels[0] == rateOnly->channels[0]);
    CHECK (upAndRate->methods == std::vector<std::string> { "tg.channels/1", "r8brain.24/7.7" });
}

TEST_CASE ("conversion: source rates from 8 to 192 kHz to an export rate; others refused (DSP-SPECIFICATIONS 9.1)", "[editor][render][convert]")
{
    for (int source : { 8000, 8363, 11025, 22050, 26040, 32000, 40000, 88200, 176400, 192000 })
        for (int target : exportRates)
        {
            INFO (source << " -> " << target);
            CHECK (checkConversion (source, 2, target, 2).ok());
        }
    auto refused = [] (int source, double target, const std::string& says)
    {
        const auto r = checkConversion (source, 2, target, 2);
        INFO (source << " -> " << target << ": " << (r ? std::string ("accepted") : r.error().message));
        return ! r && r.error().code == "unsupported_settings" && r.error().message.find (says) != std::string::npos;
    };
    CHECK (refused (7999, 44100, "8000 to 192000 Hz"));     // below the range
    CHECK (refused (192001, 48000, "8000 to 192000 Hz"));   // above it
    CHECK (refused (4000, 96000, "8000 to 192000 Hz"));
    CHECK (refused (32000, 22050, "only to 44100, 48000 or 96000 Hz"));   // the targets are still the export rates
    CHECK (refused (44100, 88200, "only to 44100, 48000 or 96000 Hz"));
    CHECK (refused (32000, 44100.5, "non-integer"));
    CHECK (checkConversion (4000, 1, 4000, 1).ok());        // no change at all always passes, whatever the rate
    CHECK (checkConversion (500000, 2, 500000, 2).ok());
}

TEST_CASE ("conversion: passband, frequency and phase at every export rate pair (DSP-SPECIFICATIONS 9 Xa Xd Xg)", "[editor][render][convert]")
{
    std::ostringstream table;
    table << std::setprecision (4) << "pair | passband (Hz) | worst level error (dB) | worst frequency error (cents) | worst |phase delay| (samples)\n";
    double worstLevel = 0, worstCents = 0, worstPhase = 0;
    for (const auto& p : pairs)
    {
        const double top = 0.9 * lowerNyquist (p);
        double level = 0, cents = 0, phase = 0;
        for (int k = 0; k < 24; ++k)
        {
            const double f = 20.0 * std::pow (top / 20.0, k / 23.0);
            const auto y = convertMono (tone (f, 0.5, p.source), p);
            const auto fit = fitMiddle (y, f, p.target);
            const double l = db (fit.amplitude / 0.5), c = 1200 * std::log2 (fit.frequency / f), d = phaseDelay (fit, f, 1.0, p.target);
            level = std::max (level, std::abs (l));
            cents = std::max (cents, std::abs (c));
            phase = std::max (phase, std::abs (d));
            dump ("clevel_" + tag (p) + "_" + std::to_string (k), "level", p.target, f, 0.5, l, 1.0, y);
            dump ("cdelay_" + tag (p) + "_" + std::to_string (k), "delay", p.target, f, 0.5, d, 1.0, y);
        }
        table << p.source << " -> " << p.target << " | 20 - " << top << " | " << level << " | " << cents << " | " << phase << "\n";
        worstLevel = std::max (worstLevel, level);
        worstCents = std::max (worstCents, cents);
        worstPhase = std::max (worstPhase, phase);
    }
    WARN (table.str() << "worst |level error| " << worstLevel << " dB, |frequency error| " << worstCents << " cents, |phase delay| " << worstPhase << " samples");
    CHECK (worstLevel <= 0.01);   // §9 (Xa)
    CHECK (worstCents <= 0.1);    // §9 (Xd)
    CHECK (worstPhase <= 0.01);   // §9 (Xg)
}

TEST_CASE ("conversion: stop band when downsampling, no images when upsampling (DSP-SPECIFICATIONS 9 Xb Xc)", "[editor][render][convert]")
{
    std::ostringstream table;
    table << std::setprecision (5);
    double worstStop = -400, worstImage = -400;
    for (const auto& p : pairs)
    {
        if (p.target < p.source)   // (Xb): tones above the output Nyquist
        {
            for (double x : { 1.0, 1.02, 1.05, 1.25, 1.5, 1.9 })
            {
                const double f = x * p.target / 2.0;
                if (f >= 0.95 * p.source / 2.0) continue;
                const auto y = convertMono (tone (f, 0.5, p.source), p);
                const std::size_t a = y.size() / 10, b = y.size() - y.size() / 10;
                double e = 0;
                for (std::size_t n = a; n < b; ++n) e += y[n] * y[n];
                const double level = 10 * std::log10 (e / (double) (b - a) + 1e-300) - db (0.5 / std::sqrt (2.0));
                table << p.source << " -> " << p.target << ": tone at " << x << " x output Nyquist (" << f << " Hz): " << level << " dB\n";
                worstStop = std::max (worstStop, level);
                dump ("cstop_" + tag (p) + "_" + std::to_string ((int) std::lround (x * 100)), "residual", p.target, f, 0.5, level, 1.0, y);
            }
        }
        else   // (Xc): tones near the input Nyquist; the residual after the fit holds any image
        {
            for (double x : { 0.9, 0.97 })
            {
                const double f = x * p.source / 2.0;
                const auto y = convertMono (tone (f, 0.5, p.source), p);
                const auto fit = fitMiddle (y, f, p.target);
                const double residual = db (fit.residualRms / (fit.amplitude / std::sqrt (2.0)));
                table << p.source << " -> " << p.target << ": tone at " << x << " x input Nyquist (" << f << " Hz): residual " << residual << " dB\n";
                worstImage = std::max (worstImage, residual);
                dump ("cimage_" + tag (p) + "_" + std::to_string ((int) std::lround (x * 100)), "thdn", p.target, f, 0.5, residual, 1.0, y);
            }
        }
    }
    WARN (table.str() << "worst stop-band level " << worstStop << " dB; worst residual near the input Nyquist " << worstImage << " dB");
    CHECK (worstStop <= -100.0);    // §9 (Xb)
    CHECK (worstImage <= -100.0);   // §9 (Xc)
}

TEST_CASE ("conversion: THD+N and the impulse position at every export rate pair (DSP-SPECIFICATIONS 9 Xe Xf)", "[editor][render][convert]")
{
    std::ostringstream table;
    table << std::setprecision (6);
    const double amp = std::pow (10.0, -1.0 / 20.0);
    double worstThdn = -400, worstOffset = 0;
    for (const auto& p : pairs)
    {
        const auto y = convertMono (tone (1000.0, amp, p.source), p);
        const auto fit = fitMiddle (y, 1000.0, p.target);
        const double thdn = db (fit.residualRms / (fit.amplitude / std::sqrt (2.0)));
        worstThdn = std::max (worstThdn, thdn);
        dump ("cthdn_" + tag (p), "thdn", p.target, 1000.0, amp, thdn, 1.0, y);

        // the impulse at input frame 20,000 (§9 (Xe)): one second of input, or 40,000 frames when the rate is lower
        // (8 to 16 kHz), so it lies well inside the input
        std::vector<double> imp ((std::size_t) std::max (p.source, 40000), 0.0);
        const std::int64_t k = 20000;
        imp[(std::size_t) k] = 0.5;
        const auto z = convertMono (imp, p);
        std::size_t i = 1;
        for (std::size_t n = 1; n + 1 < z.size(); ++n) if (std::abs (z[n]) > std::abs (z[i])) i = n;
        const double z0 = z[i - 1], z1 = z[i], z2 = z[i + 1], den = z0 - 2 * z1 + z2;
        const double peak = (double) i + (std::abs (den) > 1e-300 ? 0.5 * (z0 - z2) / den : 0.0);
        const double expected = (double) k * p.target / p.source, offset = peak - expected;
        worstOffset = std::max (worstOffset, std::abs (offset));
        dump ("cimpulse_" + tag (p), "impulse", p.target, 0, 0.5, offset, (double) p.source / p.target, z);
        table << p.source << " -> " << p.target << ": THD+N " << thdn << " dB; impulse peak at " << peak << ", expected " << expected << " (offset " << offset << ")\n";
    }
    for (int rate : { 8000, 8363, 11025, 16000, 22050, 26040, 32000, 40000, 44100, 48000, 88200, 96000, 176400, 192000 })   // the analysis floor: the same fit on the unprocessed float32 tone
    {
        const auto x = tone (1000.0, amp, rate);
        const auto fit = fitMiddle (x, 1000.0, rate);
        table << rate << " Hz analysis floor (float32 tone, no processing): " << db (fit.residualRms / (fit.amplitude / std::sqrt (2.0))) << " dB\n";
    }
    WARN (table.str() << "worst THD+N " << worstThdn << " dB; worst impulse offset " << worstOffset << " samples");
    CHECK (worstThdn < -100.0);    // §9 (Xf)
    CHECK (worstOffset < 0.5);     // §9 (Xe)
}

TEST_CASE ("conversion: the transition band at every export rate pair (DSP-SPECIFICATIONS 9 Xh)", "[editor][render][convert]")
{
    std::ostringstream table;
    table << std::setprecision (6) << "pair | worst |level| to 0.965 x (dB) | -3 dB point (x lower Nyquist)\n";
    double worstFlat = 0, lowestCut = 1, highestCut = 0;
    for (const auto& p : pairs)
    {
        const double nyq = lowerNyquist (p);
        double flat = 0, cut = -1, prevX = 0, prevLevel = 0;
        for (int step = 0; step <= 39; ++step)
        {
            const double x = 0.9 + 0.0025 * step, f = x * nyq;
            const double level = db (fitMiddle (convertMono (tone (f, 0.5, p.source), p), f, p.target).amplitude / 0.5);
            if (x <= 0.965 + 1e-12) flat = std::max (flat, std::abs (level));
            if (cut < 0 && step > 0 && prevLevel > -3.0 && level <= -3.0) cut = prevX + (x - prevX) * (prevLevel + 3.0) / (prevLevel - level);
            prevX = x;
            prevLevel = level;
        }
        table << p.source << " -> " << p.target << " | " << flat << " | " << cut << "\n";
        worstFlat = std::max (worstFlat, flat);
        if (cut > 0) { lowestCut = std::min (lowestCut, cut); highestCut = std::max (highestCut, cut); }
        else lowestCut = 0;   // no -3 dB crossing below 0.9975: fails (Xh)
    }
    WARN (table.str() << "worst |level| to 0.965 x: " << worstFlat << " dB; -3 dB points " << lowestCut << " to " << highestCut);
    CHECK (worstFlat <= 0.01);                            // §9 (Xh)
    CHECK ((lowestCut >= 0.975 && highestCut <= 0.985));  // §9 (Xh)
}
