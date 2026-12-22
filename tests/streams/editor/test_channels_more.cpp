// tg.channels/1: further validation for the reviewer package (docs/parallel/review-04/stream-C.md, item 2), targets
// (Ci) to (Cn) written there before these tests. The gate sv::render::channelsByDefault stays false: everything
// here runs with proposed methods enabled unless the gate is on. (Cm) records behaviour and asserts nothing.
#include "EditorTestSupport.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>

using namespace sv::render;
namespace rc = sv::recipe;

namespace {

RenderOptions validated()
{
    RenderOptions o;
    o.enableProposedMethods = ! channelsByDefault;
    return o;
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

double noise (int c, std::int64_t n)
{
    std::uint64_t s = (std::uint64_t) n * 2862933555777941757ull + 3037000493ull * (std::uint64_t) (c + 1);
    s ^= s >> 29; s *= 0xbf58476d1ce4e5b9ull; s ^= s >> 32;
    return ((double) (s >> 11) / 9007199254740992.0 - 0.5) * 1.9;
}

sv::Result<RenderedAudio> renderMode (const SourcePcm& p, rc::ChannelMode mode)
{
    auto r = rc::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (p), p.sampleRate, (std::int64_t) p.channels.size(), p.frames() });
    r.channels.mode = mode;
    return renderAudio (p, r, validated());
}

std::vector<double> meanOf (const SourcePcm& p)
{
    std::vector<double> m ((std::size_t) p.frames());
    for (std::size_t n = 0; n < m.size(); ++n)
    {
        double acc = 0.0;
        for (const auto& c : p.channels) acc = acc + (double) c[n];
        m[n] = acc / (double) p.channels.size();
    }
    return m;
}

} // namespace

TEST_CASE ("channels tg.channels/1, more validation (Ci, Cj, Ck, Cl, Cn): channel counts, rate changes, 16-bit, tiny values, bounds", "[editor][channels][channelsmore]")
{
    // (Ci) mono_sum of 3, 5, 6 and 8 channels: the mean in channel order, bit for bit
    for (int channels : { 3, 5, 6, 8 })
    {
        const auto p = pcmOf (44100, 4410, channels, noise);
        const auto out = renderMode (p, rc::ChannelMode::monoSum);
        INFO (channels << " channels" << (out.ok() ? "" : ": " + out.error().message));
        REQUIRE (out.ok());
        REQUIRE (out->channels.size() == 1);
        const bool same = out->channels[0] == meanOf (p);
        CHECK (same);
        std::printf ("channels (Ci): mono_sum of %d channels equals the mean in channel order bit for bit: %s\n", channels, same ? "yes" : "NO");
    }

    // (Cj) convert(): stereo to mono with every offered rate change equals the rate change of the formula's result;
    // six channels to mono without a rate change is the mean bit for bit
    const auto st44 = pcmOf (44100, 22050, 2, [] (int c, std::int64_t n) { return 0.4 * std::sin (2 * 3.14159265358979323846 * (c == 0 ? 997.0 : 1499.0) * (double) n / 44100.0); });
    const auto st48 = pcmOf (48000, 24000, 2, [] (int c, std::int64_t n) { return 0.4 * std::sin (2 * 3.14159265358979323846 * (c == 0 ? 997.0 : 1499.0) * (double) n / 48000.0); });
    int pairs = 0, pairsSame = 0;
    for (const auto* p : { &st44, &st48 })
        for (int target : { 44100, 48000, 96000 })
        {
            if (target == p->sampleRate) continue;
            RenderedAudio a;
            a.sampleRate = p->sampleRate;
            for (const auto& c : p->channels) a.channels.emplace_back (c.begin(), c.end());
            RenderedAudio formula;
            formula.sampleRate = p->sampleRate;
            formula.channels = { meanOf (*p) };
            REQUIRE (checkConversion (p->sampleRate, 2, target, 1, validated()).ok());
            const auto viaChannels = convertAudio (a, target, 1), viaFormula = convertAudio (formula, target, 1);
            REQUIRE ((viaChannels.ok() && viaFormula.ok()));
            const bool same = viaChannels->channels == viaFormula->channels;
            CHECK (same);
            ++pairs;
            pairsSame += same ? 1 : 0;
            std::printf ("channels (Cj): 2 -> 1 with %d -> %d Hz equals the rate change of the formula's result sample for sample: %s (%zu frames)\n",
                         p->sampleRate, target, same ? "yes" : "NO", viaChannels->channels[0].size());
        }
    CHECK (pairs == 4);
    {
        const auto six = pcmOf (48000, 4800, 6, noise);
        RenderedAudio a;
        a.sampleRate = 48000;
        for (const auto& c : six.channels) a.channels.emplace_back (c.begin(), c.end());
        const auto m = convertAudio (a, 48000, 1);
        REQUIRE (m.ok());
        const bool same = m->channels.size() == 1 && m->channels[0] == meanOf (six);
        CHECK (same);
        std::printf ("channels (Cj): 6 -> 1 without a rate change equals the mean bit for bit: %s\n", same ? "yes" : "NO");
    }

    // (Ck) 16-bit material: formulas bit for bit, L + R and L - R always exact, reconstruction exact at every frame
    {
        const auto p = pcmOf (44100, 8820, 2, [] (int c, std::int64_t n) { return std::floor (noise (c, n) * 32767.0 / 0.95) / 32768.0; });
        const auto mid = renderMode (p, rc::ChannelMode::mid), side = renderMode (p, rc::ChannelMode::side);
        REQUIRE ((mid.ok() && side.ok()));
        std::size_t bad = 0;
        for (std::size_t n = 0; n < (std::size_t) p.frames(); ++n)
        {
            const double L = p.channels[0][n], R = p.channels[1][n], M = mid->channels[0][n], S = side->channels[0][n];
            bad += (M == (L + R) / 2.0 && S == (L - R) / 2.0 && M + S == L && M - S == R) ? 0 : 1;
        }
        CHECK (bad == 0);
        std::printf ("channels (Ck): 16-bit material, formulas and exact reconstruction fail at %zu of %lld frames\n", bad, (long long) p.frames());
    }

    // (Cl) tiny values: float32 denormals and the smallest normal in one or both channels
    {
        const float tiny[] = { std::numeric_limits<float>::denorm_min(), 1e-40f, std::numeric_limits<float>::min(), -1e-42f, 0.0f, 0.25f };
        SourcePcm p;
        p.sampleRate = 44100;
        p.channels.assign (2, {});
        for (float a : tiny) for (float b : tiny) { p.channels[0].push_back (a); p.channels[1].push_back (b); }
        const auto mid = renderMode (p, rc::ChannelMode::mid), side = renderMode (p, rc::ChannelMode::side), mono = renderMode (p, rc::ChannelMode::monoSum);
        REQUIRE ((mid.ok() && side.ok() && mono.ok()));
        std::size_t bad = 0, notFinite = 0;
        for (std::size_t n = 0; n < p.channels[0].size(); ++n)
        {
            const double L = p.channels[0][n], R = p.channels[1][n];
            bad += (mid->channels[0][n] == (L + R) / 2.0 && side->channels[0][n] == (L - R) / 2.0 && mono->channels[0][n] == ((0.0 + L) + R) / 2.0) ? 0 : 1;
            notFinite += (std::isfinite (mid->channels[0][n]) && std::isfinite (side->channels[0][n])) ? 0 : 1;
        }
        CHECK (bad == 0);
        CHECK (notFinite == 0);
        std::printf ("channels (Cl): %zu frames of float32 denormals and tiny values: formulas differ at %zu, non-finite outputs %zu\n", p.channels[0].size(), bad, notFinite);
    }

    // (Cn) bounds: |M| and |S| never exceed max(|L|, |R|); full-scale corner cases exact
    {
        const auto p = pcmOf (44100, 8820, 2, noise);
        const auto mid = renderMode (p, rc::ChannelMode::mid), side = renderMode (p, rc::ChannelMode::side);
        REQUIRE ((mid.ok() && side.ok()));
        std::size_t over = 0;
        for (std::size_t n = 0; n < (std::size_t) p.frames(); ++n)
        {
            const double big = std::max (std::abs ((double) p.channels[0][n]), std::abs ((double) p.channels[1][n]));
            over += (std::abs (mid->channels[0][n]) <= big && std::abs (side->channels[0][n]) <= big) ? 0 : 1;
        }
        CHECK (over == 0);
        SourcePcm fs;
        fs.sampleRate = 44100;
        fs.channels = { { 1.0f, 1.0f, -1.0f, -1.0f }, { 1.0f, -1.0f, 1.0f, -1.0f } };
        const auto fm = renderMode (fs, rc::ChannelMode::mid), fsd = renderMode (fs, rc::ChannelMode::side);
        REQUIRE ((fm.ok() && fsd.ok()));
        const bool corners = fm->channels[0] == std::vector<double> { 1.0, 0.0, 0.0, -1.0 } && fsd->channels[0] == std::vector<double> { 0.0, 1.0, -1.0, 0.0 };
        CHECK (corners);
        std::printf ("channels (Cn): |M| or |S| above max(|L|,|R|) at %zu of %lld frames; full-scale corners exact: %s\n", over, (long long) p.frames(), corners ? "yes" : "NO");
    }
}

TEST_CASE ("channels tg.channels/1, recorded only (Cm): NaN and infinity in the source", "[editor][channels][channelsmore]")
{
    // What the render path does with a non-finite source sample is not defined in DSP-SPECIFICATIONS §2. This case
    // records the behaviour for the reviewer and asserts nothing about it.
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    struct Case { const char* name; float l, r; };
    for (const Case c : { Case { "NaN in L", nan, 0.25f }, Case { "+inf in L", inf, 0.25f }, Case { "+inf in L, -inf in R", inf, -inf }, Case { "+inf in both", inf, inf } })
    {
        SourcePcm p;
        p.sampleRate = 44100;
        p.channels = { { 0.1f, c.l, 0.1f, 0.1f }, { 0.2f, c.r, 0.2f, 0.2f } };
        for (auto mode : { rc::ChannelMode::mid, rc::ChannelMode::side, rc::ChannelMode::monoSum })
        {
            const auto out = renderMode (p, mode);
            if (! out.ok())
                std::printf ("channels (Cm): %s, %s: refused, %s: %s\n", c.name, std::string (rc::toString (mode)).c_str(), out.error().code.c_str(), out.error().message.c_str());
            else
                std::printf ("channels (Cm): %s, %s: rendered; the frame holds %g; the other frames are %s\n", c.name, std::string (rc::toString (mode)).c_str(), out->channels[0][1],
                             (std::isfinite (out->channels[0][0]) && std::isfinite (out->channels[0][2]) && std::isfinite (out->channels[0][3])) ? "finite" : "NOT finite");
        }
    }
    SUCCEED();
}
