// SV-BETA-002 (owner's test of 22 December 2026; D-57, D-58): stereo width measured on deterministic stereo signals of
// KNOWN mid and side (pure mid, pure side, both, uncorrelated), through the whole path the editor uses: the
// window's commands (effect-add, width, effect on/off), the editor's preview clip (EditorDocument::processedClip) and
// a rendered WAV read back from disk. Mid M = (L + R) / 2, side S = (L - R) / 2, computed here in double from the
// samples themselves (no product DSP). Expected from the definition: M unchanged, S multiplied by the width.
#include "EditorTestSupport.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/EditorDocument.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>

using namespace sv::editor;
namespace rd = sv::render;
namespace rc = sv::recipe;

namespace {

constexpr double pi = 3.14159265358979323846;
constexpr int rate = 44100;
constexpr std::int64_t frames = 44100;

double noise (std::uint64_t seed, std::int64_t n)
{
    std::uint64_t z = seed + (std::uint64_t) (n + 1) * 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    z ^= z >> 31;
    return (double) (z >> 11) / 9007199254740992.0 * 2.0 - 1.0;
}

struct Signal { const char* name; std::function<double (std::int64_t)> mid, side; };

const std::vector<Signal>& signals()
{
    static const std::vector<Signal> s = {
        { "pure mid (440 Hz)", [] (std::int64_t n) { return 0.3 * std::sin (2 * pi * 440 * (double) n / rate); }, [] (std::int64_t) { return 0.0; } },
        { "pure side (1 kHz)", [] (std::int64_t) { return 0.0; }, [] (std::int64_t n) { return 0.2 * std::sin (2 * pi * 1000 * (double) n / rate); } },
        { "mid 440 Hz and side 1 kHz", [] (std::int64_t n) { return 0.3 * std::sin (2 * pi * 440 * (double) n / rate); }, [] (std::int64_t n) { return 0.15 * std::sin (2 * pi * 1000 * (double) n / rate); } },
        { "uncorrelated noise", [] (std::int64_t n) { return 0.2 * (noise (1, n) + noise (2, n)) / 2; }, [] (std::int64_t n) { return 0.2 * (noise (1, n) - noise (2, n)) / 2; } },
    };
    return s;
}

std::shared_ptr<rd::SourcePcm> sourceOf (const Signal& s)
{
    auto p = std::make_shared<rd::SourcePcm>();
    p->sampleRate = rate;
    p->channels.assign (2, std::vector<float> ((std::size_t) frames));
    for (std::int64_t n = 0; n < frames; ++n)
    {
        const double m = s.mid (n), d = s.side (n);
        p->channels[0][(std::size_t) n] = (float) (m + d);
        p->channels[1][(std::size_t) n] = (float) (m - d);
    }
    return p;
}

using Stereo = std::vector<std::vector<double>>;
struct Energy { double mid = 0, side = 0; };
Energy energy (const Stereo& x)
{
    Energy e;
    for (std::size_t n = 0; n < x[0].size(); ++n)
    {
        const double m = (x[0][n] + x[1][n]) / 2, s = (x[0][n] - x[1][n]) / 2;
        e.mid += m * m;
        e.side += s * s;
    }
    return e;
}
Stereo of (const rd::SourcePcm& p)
{
    Stereo s;
    for (const auto& c : p.channels) s.emplace_back (c.begin(), c.end());
    return s;
}
Stereo of (const sv::engine::ClipPtr& c)
{
    Stereo s ((std::size_t) c->channels);
    for (std::size_t i = 0; i < c->samples.size(); ++i) s[i % (std::size_t) c->channels].push_back (c->samples[i]);
    return s;
}

rc::Recipe neutralFor (const rd::SourcePcm& p)
{
    return rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", rd::pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
}

Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {})
{
    Command c;
    c.name = std::move (name);
    c.a = a;
    c.b = b;
    c.text = std::move (text);
    return c;
}

/** The recipe through FileRenderer to a 32-bit float WAV, read back through the app's reader. */
Stereo exported (const std::shared_ptr<rd::SourcePcm>& pcm, const rc::Recipe& r, const std::filesystem::path& dir)
{
    const rd::MemoryPcmSource src (*pcm);
    rd::RenderSettings s;
    s.bitDepth = 32;
    s.floatOutput = true;
    rd::FileRenderer renderer;
    sv::contracts::CancelToken cancel;
    const auto made = renderer.render (src, r, s, dir, cancel);
    REQUIRE (made.ok());
    auto reader = sv::audio::PcmReader::open (made->file);
    REQUIRE (reader.ok());
    auto back = rd::readAll (**reader);
    REQUIRE (back.ok());
    return of (*back);
}

/** With SV_WIDTH_DUMP=<dir>, the exported files and their recipes for an independent measurement (DSP-Lab, workstream D):
    <signal>-input.wav, <signal>-width-<percent>.wav and .json, 32-bit float, 44.1 kHz. */
void dumpFor (const std::shared_ptr<rd::SourcePcm>& pcm, const rc::Recipe& r, std::string signal, double width)
{
    const char* dir = std::getenv ("SV_WIDTH_DUMP");
    if (dir == nullptr) return;
    for (auto& ch : signal) if (! std::isalnum ((unsigned char) ch)) ch = '_';
    svtest::TempDir tmp;
    auto put = [&] (const rc::Recipe& recipe, const std::string& name)
    {
        const rd::MemoryPcmSource src (*pcm);
        rd::RenderSettings s;
        s.bitDepth = 32;
        s.floatOutput = true;
        sv::contracts::CancelToken cancel;
        const auto made = rd::FileRenderer().render (src, recipe, s, tmp.path, cancel);
        REQUIRE (made.ok());
        std::filesystem::copy_file (made->file, std::filesystem::path (dir) / (name + ".wav"), std::filesystem::copy_options::overwrite_existing);
        std::ofstream (std::filesystem::path (dir) / (name + ".json")) << rc::canonicalJson (recipe);
    };
    put (neutralFor (*pcm), signal + "-input");
    put (r, signal + "-width-" + std::to_string ((int) std::lround (width * 100)));
}

double worstDifference (const Stereo& a, const Stereo& b)
{
    if (a.size() != b.size() || a[0].size() != b[0].size()) return 1e9;
    double w = 0;
    for (std::size_t c = 0; c < a.size(); ++c)
        for (std::size_t n = 0; n < a[c].size(); ++n) w = std::max (w, std::abs (a[c][n] - b[c][n]));
    return w;
}

double db (double ratio) { return ratio > 0 ? 10 * std::log10 (ratio) : -999; }

} // namespace

TEST_CASE ("SV-BETA-002: stereo width by known mid and side, through the commands, the preview and an exported file", "[editor][width][d57]")
{
    svtest::TempDir tmp;
    for (const auto& sig : signals())
    {
        const auto pcm = sourceOf (sig);
        const Energy in = energy (of (*pcm));
        const auto neutral48 = EditorDocument::processedClip (pcm, neutralFor (*pcm), 48000, 1);
        REQUIRE (neutral48.ok());
        const Energy in48 = energy (of (*neutral48));
        EditorController c (neutralFor (*pcm), pcm);
        REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
        REQUIRE (c.view().refusals.empty());
        // as added, the stage is at 100 %: it changes nothing, and the interface says so
        CHECK (worstDifference (of (*EditorDocument::processedClip (pcm, c.recipe(), rate, 1)), of (*pcm)) <= 1.2e-7);
        CHECK (c.view().effects[0].detail.find ("no change") != std::string::npos);
        for (const double w : { 0.0, 0.5, 1.0, 1.5, 2.0 })
        {
            INFO (sig.name << ", width " << w);
            const auto set = c.apply (cmd ("width", 0, 0, std::to_string (w)));
            REQUIRE (set.kind != Applied::Kind::refused);
            REQUIRE (std::get<rc::StereoWidthParams> (c.recipe().effects[0].params).width == w);   // the parameter arrives
            auto clip = EditorDocument::processedClip (pcm, c.recipe(), rate, 1);
            REQUIRE (clip.ok());
            const Stereo preview = of (*clip), file = exported (pcm, c.recipe(), tmp.path);
            CHECK (worstDifference (preview, file) == 0.0);   // what is heard is what is written, sample for sample
            dumpFor (pcm, c.recipe(), sig.name, w);
            const Energy out = energy (file);
            const double floor = 1e-10 * (in.mid + in.side);
            CHECK (std::abs (out.mid - in.mid) <= 1e-6 * in.mid + floor);
            CHECK (std::abs (out.side - w * w * in.side) <= 1e-6 * std::max (1.0, w * w) * in.side + floor);
            std::printf ("width paths: %-26s %3.0f %%: mid %+8.4f dB, side %+9.4f dB re the input's (expected %+9.4f); preview and file differ by %g\n", sig.name, w * 100,
                         in.mid > floor ? db (out.mid / in.mid) : 0.0, in.side > floor ? db (out.side / in.side) : 0.0, in.side > floor ? db (w * w) : 0.0, worstDifference (preview, file));
            // the preview at another device rate: resampled, which takes the same share from mid and side (the noise goes up to
            // the band's edge), so against the bypassed preview at that rate the side has w squared, the mid is unchanged
            auto at48 = EditorDocument::processedClip (pcm, c.recipe(), 48000, 1);
            REQUIRE (at48.ok());
            const Energy dev = energy (of (*at48));
            const double floor48 = 1e-6 * (in48.mid + in48.side);
            CHECK (std::abs (dev.mid - in48.mid) <= 1e-6 * in48.mid + floor48);
            if (std::string (sig.name).find ("noise") == std::string::npos)   // the tones are far inside the pass band: the energy per second itself
                CHECK (std::abs (dev.side * 44100.0 / 48000.0 - out.side) <= 0.01 * out.side + 1e-6 * (in.mid + in.side));
            CHECK (std::abs (dev.side - w * w * in48.side) <= 1e-6 * std::max (1.0, w * w) * in48.side + floor48);
        }
        // bypassed: the input comes back, in both paths
        REQUIRE (c.apply (cmd ("effect", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
        CHECK (worstDifference (of (*EditorDocument::processedClip (pcm, c.recipe(), rate, 1)), of (*pcm)) == 0.0);
        CHECK (worstDifference (exported (pcm, c.recipe(), tmp.path), of (*pcm)) == 0.0);
    }
}

TEST_CASE ("SV-BETA-002: at a 48 kHz device the side of a 44.1 kHz edit keeps its level up to 20 kHz, and is 3 dB down where the converter documents it", "[editor][width][d57]")
{
    // r8brain's CDSPResampler24 as used for the device: a transition band of 2 % of the input's spectral space between the filter's
    // -3 dB point and the Nyquist frequency (CDSPResampler.h, ReqTransBand), so -3 dB at 0.98 x 22,050 = 21,609 Hz
    struct Point { double hz, expected, tolerance; };
    for (const auto& p : { Point { 1000, 0, 0.01 }, Point { 10000, 0, 0.01 }, Point { 20000, 0, 0.01 }, Point { 21609, -3.0103, 0.1 } })
    {
        const double f = p.hz;
        const Signal tone { "side tone", [] (std::int64_t) { return 0.0; }, [f] (std::int64_t n) { return 0.2 * std::sin (2 * pi * f * (double) n / rate); } };
        const auto pcm = sourceOf (tone);
        EditorController c (neutralFor (*pcm), pcm);
        REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
        REQUIRE (c.apply (cmd ("width", 0, 0, "2")).kind == Applied::Kind::recipe);
        const auto clip = EditorDocument::processedClip (pcm, c.recipe(), 48000, 1);
        REQUIRE (clip.ok());
        auto x = of (*clip);
        for (auto& ch : x) { ch.erase (ch.begin(), ch.begin() + 12000); ch.resize (24000); }   // the steady half second
        const double level = db (energy (x).side / 24000 / (0.4 * 0.4 / 2));
        std::printf ("width at 48 kHz: side tone %.0f Hz at width 200 %%: %+.4f dB re its level (expected %+.4f)\n", f, level, p.expected);
        CHECK (std::abs (level - p.expected) <= p.tolerance);
    }
}

TEST_CASE ("SV-BETA-002: stereo width on a mono source is refused by name in the preview and the export, never passed off as processed", "[editor][width][d57]")
{
    auto pcm = std::make_shared<rd::SourcePcm>();
    pcm->sampleRate = rate;
    pcm->channels.assign (1, std::vector<float> (4410, 0.1f));
    EditorController c (neutralFor (*pcm), pcm);
    REQUIRE (c.apply (cmd ("effect-add", 0, 0, "Stereo width")).kind == Applied::Kind::recipe);
    const auto v = c.view();
    REQUIRE (v.refusals.size() == 1);
    CHECK (v.refusals[0].find ("stereo width") != std::string::npos);
    CHECK_FALSE (v.effects[0].unavailable.empty());
    const auto clip = EditorDocument::processedClip (pcm, c.recipe(), rate, 1);
    REQUIRE_FALSE (clip.ok());
    CHECK (clip.error().message.find ("stereo width") != std::string::npos);
    svtest::TempDir tmp;
    const rd::MemoryPcmSource src (*pcm);
    sv::contracts::CancelToken cancel;
    const auto file = rd::FileRenderer().render (src, c.recipe(), {}, tmp.path, cancel);
    REQUIRE_FALSE (file.ok());
    CHECK (file.error().message.find ("stereo width") != std::string::npos);
}

TEST_CASE ("D-59: stereo width reaches the device's two channels as the formula says; a device of one channel gets the middle (D-63, ADR-0039)", "[editor][width][d59]")
{
    const auto& sig = signals()[2];                  // mid 440 Hz and side 1 kHz
    const auto pcm = sourceOf (sig);
    for (const double w : { 0.0, 0.25, 0.5, 1.0, 1.5, 2.0 })
    {
        INFO ("width " << w);
        auto r = neutralFor (*pcm);
        rc::Effect e;
        e.id = "00000000-0000-4000-8000-0000000000d9";
        e.algorithm = "tg.width/1";
        e.params = rc::StereoWidthParams { w, std::nullopt };
        r.effects.push_back (e);
        for (const int outputs : { 2, 1 })
        {
            sv::engine::AuditionEngine engine;
            engine.prepare (rate, 512);
            engine.setVolume (1.0f);
            const auto clip = EditorDocument::processedClip (pcm, r, rate, 1);
            REQUIRE (clip.ok());
            std::vector<float> l (512), right (512);
            float* out[2] { l.data(), right.data() };
            engine.process (out, outputs, 512);      // the volume settles on silence
            engine.play (*clip, false);
            double worst = 0;
            bool same = true;
            for (std::int64_t at = 0; at + 512 <= frames; at += 512)
            {
                engine.process (out, outputs, 512);
                for (std::int64_t i = 0; i < 512; ++i)
                {
                    const auto n = at + i;
                    if (n < 441) continue;           // the engine's 5 ms fade at a start
                    const double m = sig.mid (n), s = w * sig.side (n);
                    worst = std::max (worst, std::abs (l[(std::size_t) i] - (outputs == 1 ? m : m + s)));     // one channel: (L + R) / 2, at every width
                    if (outputs == 2) worst = std::max (worst, std::abs (right[(std::size_t) i] - (m - s)));
                    same = same && l[(std::size_t) i] == right[(std::size_t) i];
                }
            }
            CHECK (worst <= 1.2e-7);
            if (outputs == 2) CHECK (same == (w == 0.0));
            engine.stop();
            engine.process (out, outputs, 512);
            engine.collectGarbage();
        }
    }
}

// ADR-0038: which exchanges may use the equal-gain curve. Two renders of a break-like and a pad-like sound are exchanged in the engine at the same
// place, with both curves. The level over the 5 ms is compared with the two sounds' own: above both is a swell, below both a dip.
// (A first version compared with the powers mixed in proportion. From 0 to -24 dB equal gain is 2.7 dB below that, yet always between the two.)
TEST_CASE ("ADR-0038: gain, width, fades, equaliser and vintage exchange nearer to the sound's own level with equal gain; what moves a sound is not declared the same", "[editor][width][adr38]")
{
    auto pcm = std::make_shared<rd::SourcePcm>();
    pcm->sampleRate = rate;
    pcm->channels.assign (2, std::vector<float> ((std::size_t) (2 * frames)));
    for (std::int64_t n = 0; n < 2 * frames; ++n)
    {
        const double t = (double) (n % 11025) / rate, x = 2 * pi * (double) n / rate;
        const double pad = 0.08 * (std::sin (110 * x) + std::sin (220.7 * x + 1) + std::sin (331 * x + 2) + 0.5 * std::sin (1320 * x)), hit = 0.4 * noise (3, n) * std::exp (-t * 18) + 0.3 * std::sin (2 * pi * 60 * t) * std::exp (-t * 12);
        const double side = 0.06 * std::sin (1050 * x) + 0.1 * noise (4, n) * std::exp (-t * 30);
        pcm->channels[0][(std::size_t) n] = (float) (pad + hit + side);
        pcm->channels[1][(std::size_t) n] = (float) (pad + hit - side);
    }
    struct Case { const char* name; std::vector<Command> before, after; bool same, holds; };
    const auto eq = [] (const char* band) { return cmd ("eq-band", 0, 0, band); };
    const Case cases[] = {
        { "gain, 1 dB",                    { cmd ("gain", 0, 0, "0") },                                                     { cmd ("gain", 0, 0, "-1") }, true, true },
        { "gain, 0 to -24 dB",             { cmd ("gain", 0, 0, "0") },                                                     { cmd ("gain", 0, 0, "-24") }, true, true },
        { "width, 200 to 185 %",           { cmd ("effect-add", 0, 0, "Stereo width"), cmd ("width", 0, 0, "2") },          { cmd ("width", 0, 0, "1.85") }, true, true },
        { "width, 200 to 0 %",             { cmd ("effect-add", 0, 0, "Stereo width"), cmd ("width", 0, 0, "2") },          { cmd ("width", 0, 0, "0") }, true, true },
        { "fade out, 0.5 to 0.6 s",        { cmd ("fade-out", 22050, 0, "exponential") },                                   { cmd ("fade-out", 26460, 0, "exponential") }, true, true },
        { "equaliser, 800 to 900 Hz",      { cmd ("effect-add", 0, 0, "Equaliser"), eq ("peak 800 12 1") },                 { eq ("peak 900 12 1") }, true, true },
        { "equaliser, 200 to 4000 Hz",     { cmd ("effect-add", 0, 0, "Equaliser"), eq ("peak 200 12 1") },                 { eq ("peak 4000 12 1") }, true, true },
        { "vintage SP-1200, drive +0.1",   { cmd ("effect-add", 0, 0, "Vintage sampler"), cmd ("vintage", 0, 0, "sp1200 0.3 0.8") }, { cmd ("vintage", 0, 0, "sp1200 0.4 0.8") }, true, true },
        { "vintage SP-1200, mix 0 to 1",   { cmd ("effect-add", 0, 0, "Vintage sampler"), cmd ("vintage", 0, 0, "sp1200 0.3 0") },   { cmd ("vintage", 0, 0, "sp1200 0.3 1") }, true, true },
        { "vintage SP-1200 to S1000",      { cmd ("effect-add", 0, 0, "Vintage sampler"), cmd ("vintage", 0, 0, "sp1200 0.3 1") },   { cmd ("vintage", 0, 0, "s1000 0.3 1") }, true, true },
        { "pitch, 0 to 1 semitone",        {},                                                                               { cmd ("pitch", 1, 0, "0") }, false, false },
        { "pitch, 0 to 5 cents",           {},                                                                               { cmd ("pitch", 0, 0, "5") }, false, false },
        { "crop, start 0 to 1000",         {},                                                                               { cmd ("region", 1000, 2 * frames) }, false, false },
    };
    for (const auto& c : cases)
    {
        INFO (c.name);
        EditorController ctl (neutralFor (*pcm), pcm);
        for (const auto& x : c.before) REQUIRE (ctl.apply (x).kind != Applied::Kind::refused);
        const auto ra = ctl.recipe();
        for (const auto& x : c.after) REQUIRE (ctl.apply (x).kind == Applied::Kind::recipe);
        const auto rb = ctl.recipe();
        CHECK (sameSoundSamePlace (ra, rb) == c.same);
        const auto a = EditorDocument::processedClip (pcm, ra, rate, 1), b = EditorDocument::processedClip (pcm, rb, rate, 1);
        REQUIRE (a.ok()); REQUIRE (b.ok());
        double worst[2] { 0, 0 };
        for (const int curve : { 0, 1 })           // 0 equal power, 1 equal gain
            for (std::int64_t block = 12; block < 150; block += 7)
            {
                const std::int64_t at = block * 512;
                sv::engine::AuditionEngine e;
                e.prepare (rate, 512);
                std::vector<float> l (512), r (512);
                float* out[2] { l.data(), r.data() };
                e.play (*a, false, at - 512);
                e.process (out, 2, 512);           // its own fade in is over after 5 ms
                if (curve == 1) e.exchange (*b, false, at); else e.play (*b, false, at);
                e.process (out, 2, 512);
                double got = 1e-9, first = 1e-9, second = 1e-9;
                for (int i = 40; i < 181; ++i)     // the middle of the 220 frames
                {
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const double x = (*a)->samples[(std::size_t) ((at + i) * 2 + ch)], y = (*b)->samples[(std::size_t) ((at + i) * 2 + ch)], z = out[ch][i];
                        got += z * z; first += x * x; second += y * y;
                    }
                }
                worst[curve] = std::max ({ worst[curve], 10 * std::log10 (got / std::max (first, second)), 10 * std::log10 (std::min (first, second) / got) });
            }
        std::printf ("exchange: %-30s at most %5.2f dB above or below both sounds with equal power, %5.2f dB with equal gain%s\n", c.name, worst[0], worst[1], c.same ? "" : "  (not declared the same: equal power is used)");
        if (c.holds) { CHECK (worst[1] <= worst[0]); if (std::string (c.name) != "equaliser, 200 to 4000 Hz") CHECK (worst[1] < 0.5); }   // that jump: 1.5 dB, against 2.2
        else CHECK (worst[1] > worst[0]);      // these are better left with equal power
    }
    // the rest of what the engine must not be told is the same
    const auto plain = neutralFor (*pcm);
    CHECK (sameSoundSamePlace (plain, plain));
    auto x = plain; x.region.endFrame -= 1; CHECK_FALSE (sameSoundSamePlace (plain, x));
    x = plain; x.source.audioHash = "xxh3-128:00000000000000000000000000000000"; CHECK_FALSE (sameSoundSamePlace (plain, x));
    x = plain; x.loop.enabled = ! x.loop.enabled; CHECK_FALSE (sameSoundSamePlace (plain, x));
    rc::Effect filter; filter.algorithm = "tg.svf/1"; filter.params = rc::FilterParams {};
    x = plain; x.effects.push_back (filter); CHECK_FALSE (sameSoundSamePlace (plain, x));
}
