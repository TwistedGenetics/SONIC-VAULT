// D-70 (Review 10, decision 5; SPEC-TRANSIENT-1 addendum 2): numbers under 2^-126 ("tiny", subnormal as a 32-bit float). Those a source has pass through; the
// filter and the transient shaper never make new ones. N1 (the separate sounds) is measured by tests/dsp/transient/measure.py; N2 to N5 are here.
#include "EffectTestSupport.h"
#include "sv/dsp/Transient.h"
#include "sv/render/Encode.h"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <string_view>
#include <thread>
#if defined(__x86_64__) || defined(_M_X64)
 #include <immintrin.h>
#endif

using namespace svtest::effects;

namespace {

constexpr double least = 0x1p-126;
bool tiny (double v) { return v != 0 && std::abs (v) < least; }

/** While it lives, this thread's processor treats tiny numbers as 0 (x86: FTZ and DAZ; ARM 64: FZ). */
struct TinyIsZero
{
#if defined(__x86_64__) || defined(_M_X64)
    unsigned before = _mm_getcsr();
    TinyIsZero() { _mm_setcsr (before | 0x8040u); }
    ~TinyIsZero() { _mm_setcsr (before); }
    static bool here() { return (_mm_getcsr() & 0x8040u) != 0; }
#elif defined(__aarch64__) && ! defined(_MSC_VER)
    static std::uint64_t get() { std::uint64_t v; __asm__ volatile ("mrs %0, fpcr" : "=r" (v)); return v; }
    static void set (std::uint64_t v) { __asm__ volatile ("msr fpcr, %0" : : "r" (v)); }
    std::uint64_t before = get();
    TinyIsZero() { set (before | (1ull << 24)); }
    ~TinyIsZero() { set (before); }
    static bool here() { return (get() & (1ull << 24)) != 0; }
#else
    static bool here() { return false; }
#endif
};

/** Loud hits of 5 ms every 100 ms in the first half second, then 1.5 s without one, in which the gain comes back to 0; between and after them values whose size goes from 2^-130 to 2^-100 and back, both signs, with -0 and 0 among them. */
std::vector<float> provoking (int seed)
{
    auto v = noise (88200, seed);
    for (std::size_t n = 0; n < v.size(); ++n)
    {
        const auto in = n % 4410;
        if (in < 220 && n < 22050) { v[n] = n % 2 ? 0.9f : -0.9f; continue; }
        const int power = 100 + (int) ((n * 7) % 31);
        v[n] = n % 97 == 0 ? -0.0f : n % 89 == 0 ? 0.0f : std::ldexp (v[n] < 0 ? -1.0f - std::abs (v[n]) / 2 : 1.0f + std::abs (v[n]) / 2, -power);
    }
    return v;
}

rc::Effect shaper (double a, double s, double p) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4b", false, "tg.transient/1", std::nullopt, rc::TransientParams { a, s, p } }; }
rc::Effect filter (rc::FilterShape s, double fc, double r, int slope) { return { "0c6270f9-3f9b-5ced-8d6d-18f970136a4a", false, "tg.svf/1", std::nullopt, rc::FilterParams { s, fc, r, slope } }; }
std::vector<rc::Effect> shapers()
{
    std::vector<rc::Effect> all;
    for (double a : { 12.0, -12.0 }) for (double s : { 12.0, -12.0 }) for (double p : { 0.0, 0.5, 1.0 }) all.push_back (shaper (a, s, p));
    return all;
}
std::vector<rc::Effect> filters()
{
    std::vector<rc::Effect> all;
    for (auto shape : { rc::FilterShape::lowpass, rc::FilterShape::highpass, rc::FilterShape::bandpass, rc::FilterShape::notch })
        for (int slope : { 12, 24 }) for (double fc : { 20.0, 1000.0, 19845.0 }) for (double r : { 0.0, 1.0 }) all.push_back (filter (shape, fc, r, slope));
    return all;
}

struct Count { long made = 0, passed = 0, changed = 0, notFinite = 0; };
Count count (const std::vector<std::vector<float>>& x, const Channels& y)
{
    Count c;
    for (std::size_t ch = 0; ch < x.size(); ++ch)
        for (std::size_t n = 0; n < x[ch].size(); ++n)
        {
            const double in = (double) x[ch][n], out = y[ch][n];
            c.notFinite += ! std::isfinite (out);
            if (! tiny (out)) continue;
            if (! tiny (in)) ++c.made; else if (in == out) ++c.passed; else ++c.changed;
        }
    return c;
}

} // namespace

TEST_CASE ("tiny N2: at 0 dB and in bypass the shaper keeps tiny source values, and the filter in bypass too, bit for bit", "[editor][dsp][transient][filter][d70]")
{
    const std::vector<std::vector<float>> x { provoking (5), provoking (9) };
    std::vector<rc::Effect> all { shaper (0, 0, 0.5), shaper (-0.0, 0, 1), shaper (12, -12, 0.5), filter (rc::FilterShape::lowpass, 1000, 1, 24) };
    all[2].bypass = all[3].bypass = true;
    long there = 0;
    for (float v : x[0]) there += tiny ((double) v);
    CHECK (there > 8000);
    for (const auto& e : all)
    {
        const auto y = renderWith (toPcm (x), { e });
        REQUIRE (y.ok());
        for (std::size_t c = 0; c < 2; ++c) CHECK (sameBits (y->channels[c], std::vector<double> (x[c].begin(), x[c].end())));
    }
}

TEST_CASE ("tiny N3: the shaper makes no new tiny value, and leaves those of the source where its gain is 0", "[editor][dsp][transient][d70]")
{
    const std::vector<std::vector<float>> x { provoking (5), provoking (9) };
    Count all;
    for (const auto& e : shapers())
    {
        const auto y = renderWith (toPcm (x), { e });
        REQUIRE (y.ok());
        const auto c = count (x, y->channels);
        all.made += c.made; all.passed += c.passed; all.changed += c.changed; all.notFinite += c.notFinite;
        // where a loud frame beside it shows a gain of 0 the frame is the source's: read from the other channel being untouched too
        const auto& t = std::get<rc::TransientParams> (e.params);
        INFO ("attack " << t.attackDb << " sustain " << t.sustainDb << " speed " << *t.speed);
        CHECK (c.made == 0);
        for (std::size_t n = 0; n < x[0].size(); ++n)
            if (! tiny ((double) x[0][n]) && x[0][n] != 0 && y->channels[0][n] == (double) x[0][n] && tiny ((double) x[1][n])) REQUIRE (y->channels[1][n] == (double) x[1][n]);
    }
    std::printf ("tiny values after the shaper, 12 settings: %ld new, %ld passed through, %ld changed, %ld not finite\n", all.made, all.passed, all.changed, all.notFinite);
    CHECK (all.made == 0);
    CHECK (all.notFinite == 0);
    CHECK (all.passed > 0);
    // a sound that is quiet everywhere is not touched, tiny values included
    std::vector<float> quiet = provoking (7);
    for (auto& v : quiet) if (std::abs (v) > 0.1f) v = 0.0009f;
    for (const auto& e : shapers()) { const auto y = renderWith (toPcm ({ quiet }), { e }); REQUIRE (y.ok()); CHECK (sameBits (y->channels[0], std::vector<double> (quiet.begin(), quiet.end()))); }
}

TEST_CASE ("tiny N3: the filter gives no tiny value at all, whatever the source has", "[editor][dsp][filter][d70]")
{
    const std::vector<std::vector<float>> x { provoking (5) };
    std::vector<float> only = x[0];                       // nothing loud: only sizes from 2^-130 to 2^-100
    for (auto& v : only) if (std::abs (v) > 0.1f) v = 0;
    for (const auto& e : filters())
        for (const auto& s : { x[0], only })
        {
            const auto y = renderWith (toPcm ({ s }), { e });
            REQUIRE (y.ok());
            const auto c = count ({ s }, y->channels);
            CHECK (c.made + c.passed + c.changed + c.notFinite == 0);
        }
}

TEST_CASE ("tiny N4 N5: the same bytes twice and on four threads; with a processor that takes tiny numbers for 0, still finite and none made", "[editor][dsp][transient][filter][d70]")
{
    CHECK_FALSE (TinyIsZero::here());                     // a thread starts in the ordinary mode
    const std::vector<std::vector<float>> x { provoking (5), provoking (9) };
    auto normal = x;                                       // the same sound without tiny values
    for (auto& c : normal) for (auto& v : c) if (tiny ((double) v)) v = 0.0f;
    const auto pcm = toPcm (x), without = toPcm (normal);
    auto all = shapers();
    for (const auto& e : filters()) all.push_back (e);
    long tested = 0, elsewhere = 0, made = 0, broken = 0, differentWithout = 0;
    for (const auto& e : all)
    {
        const auto one = renderWith (pcm, { e }), plain = renderWith (without, { e });
        REQUIRE ((one.ok() && plain.ok()));
        std::vector<std::string> hashes (4);
        std::vector<std::thread> threads;
        for (auto& h : hashes) threads.emplace_back ([&] { const auto y = renderWith (pcm, { e }); h = y.ok() ? hashOf (y->channels) : "refused"; });
        for (auto& t : threads) t.join();
        for (const auto& h : hashes) CHECK (h == hashOf (one->channels));
#if defined(__x86_64__) || defined(_M_X64) || (defined(__aarch64__) && ! defined(_MSC_VER))
        Channels asZero, plainAsZero;
        {
            const TinyIsZero mode;
            REQUIRE (TinyIsZero::here());
            auto y = renderWith (pcm, { e }); auto p = renderWith (without, { e });
            if (y.ok() && p.ok()) { asZero = y->channels; plainAsZero = p->channels; }
        }
        REQUIRE (asZero.size() == 2);
        ++tested;
        differentWithout += hashOf (plainAsZero) != hashOf (plain->channels);
        const auto c = count (x, asZero);
        made += c.made; broken += c.notFinite;
        for (std::size_t ch = 0; ch < 2; ++ch)
            for (std::size_t n = 0; n < x[ch].size(); ++n)
                if (asZero[ch][n] != one->channels[ch][n] && ! tiny ((double) x[ch][n]) && std::holds_alternative<rc::TransientParams> (e.params)) ++elsewhere;
#endif
    }
    std::printf ("processor takes tiny for 0: %ld settings, %ld values made, %ld not finite, %ld sounds without tiny values come out differently, %ld normal frames of the shaper differ\n", tested, made, broken, differentWithout, elsewhere);
    CHECK (made == 0);
    CHECK (broken == 0);
    CHECK (differentWithout == 0);
    CHECK (elsewhere == 0);
}

// ---- D-71 (Review 11, decision 6; SPEC-TRANSIENT-1 addendum 3): the rule at the precision of the output, a 32-bit float ------------------------------------
namespace {
/** The word a 32-bit float file gets for a value: rounded to nearest, ties to even, without the processor's float unit (whose mode is what is tested). */
std::uint32_t floatWord (double v)
{
    std::uint64_t u; std::memcpy (&u, &v, 8);
    const std::uint32_t sign = (std::uint32_t) (u >> 63) << 31;
    const double a = std::abs (v);
    if (a >= 0x1p-126) { const float f = (float) v; std::uint32_t w; std::memcpy (&w, &f, 4); return w; }
    return sign | (std::uint32_t) std::nearbyint (a * 0x1p149);                  // steps of 2^-149; 2^23 steps are the smallest normal float
}
bool tinyWord (std::uint32_t w) { return (w & 0x7f800000u) == 0 && (w & 0x007fffffu) != 0; }
bool same (double a, double b) { return std::memcmp (&a, &b, 8) == 0; }
/** The words of a 32-bit float file of a render. */
std::vector<std::uint32_t> wordsOf (const rd::RenderedAudio& a)
{
    const auto wav = rd::encodeWav (a, { a.sampleRate, 32, true, (int) a.channels.size(), "none", "wav", {} });
    const auto count = (std::size_t) a.frames() * a.channels.size();
    std::vector<std::uint32_t> w (count);
    const std::string_view all ((const char*) wav.data(), wav.size());
    const auto at = all.find ("data");
    if (at == std::string_view::npos || wav.size() < at + 8 + count * 4) return {};
    std::memcpy (w.data(), wav.data() + at + 8, count * 4);                        // both little-endian here
    return w;
}
std::vector<std::vector<rc::Effect>> chains()
{
    auto second = [] (rc::Effect e) { e.id = "0c6270f9-3f9b-5ced-8d6d-18f970136a4c"; return e; };
    std::vector<std::vector<rc::Effect>> all;
    for (const auto& s : { shaper (12, -12, 0.5), shaper (-12, 12, 1), shaper (-12, -12, 0) })
    {
        for (const auto& f : { filter (rc::FilterShape::lowpass, 1000, 1, 24), filter (rc::FilterShape::highpass, 20, 0, 12), filter (rc::FilterShape::notch, 19845, 0.5, 24), filter (rc::FilterShape::bandpass, 200, 1, 12) })
        { all.push_back ({ f, s }); all.push_back ({ s, f }); }
        all.push_back ({ s, second (shaper (-12, -12, 0.5)) });
    }
    return all;
}
} // namespace

TEST_CASE ("tiny rule: only a new nonzero subnormal float becomes 0, at the float's own border; signs of zero, tiny sources and everything else stay", "[editor][dsp][transient][d71]")
{
    using sv::dsp::withoutNewTiny;
    const double least = 0x1p-126, border = 0x1.fffffep-127;                       // from the border up a double becomes the smallest normal float
    CHECK_FALSE (tinyWord (floatWord (border)));
    CHECK (tinyWord (floatWord (std::nextafter (border, 0))));
    CHECK (floatWord (0x1p-150) == 0u);
    CHECK (tinyWord (floatWord (std::nextafter (0x1p-150, 1))));
    auto run = [&]
    {
        for (double sign : { 1.0, -1.0 })
        {
            // new: 0, without a sign
            for (double result : { std::nextafter (border, 0), 0x1p-127, 0x1p-149, std::nextafter (0x1p-150, 1) })
                for (double source : { 1.0, least, border }) CHECK (same (withoutNewTiny (sign * source, sign * result), 0.0));
            // not a subnormal float: stays, to the last bit
            for (double result : { border, std::nextafter (least, 0), least, 0x1p-125, 1.0, 4.0, 0x1p-150, 0x1p-200 }) CHECK (same (withoutNewTiny (sign, sign * result), sign * result));
            CHECK (same (withoutNewTiny (sign * 0.0, sign * 0.0), sign * 0.0));     // -0 stays -0
            // the source is a subnormal float: whatever the gain made of it stays
            for (double source : { 0x1p-149, 0x1p-127, 0x1p-126 - 0x1p-149 })
                for (double by : { 0.25118864315095801, 0.5, 1.0, 2.0, 3.9810717055349722 }) CHECK (same (withoutNewTiny (sign * source, sign * source * by), sign * source * by));
            // a value of an earlier stage that would be written as 0 is a zero source
            CHECK (same (withoutNewTiny (sign * 0x1p-151, sign * 0x1.8p-150), 0.0));
        }
    };
    run();
#if defined(__x86_64__) || defined(_M_X64) || (defined(__aarch64__) && ! defined(_MSC_VER))
    const TinyIsZero mode;
    run();                                                                          // the rule compares doubles that are normal there too
#endif
}

TEST_CASE ("tiny rule: the filter and the shaper in one chain, in the edit's own order, with crop, reverse and a second shaper: nothing new, also in the file", "[editor][dsp][transient][filter][d71]")
{
    const std::vector<std::vector<float>> x { provoking (5), provoking (9) };
    const auto pcm = toPcm (x);
    long made = 0, kept = 0, inFile = 0, broken = 0, settings = 0;
    for (const auto& chain : chains())
        for (bool turned : { false, true })
        {
            auto r = recipeFor (pcm);
            r.effects = chain;
            if (turned) { r.region.startFrame = 1000; r.region.endFrame = 80001; r.region.reverse = true; }
            const auto y = rd::renderAudio (pcm, r);
            REQUIRE (y.ok());
            const auto words = wordsOf (*y);
            REQUIRE (words.size() == (std::size_t) y->frames() * 2);
            ++settings;
            for (std::size_t c = 0; c < 2; ++c)
                for (std::int64_t n = 0; n < y->frames(); ++n)
                {
                    const double in = (double) x[c][(std::size_t) (turned ? 80000 - n : n)], out = y->channels[c][(std::size_t) n];
                    broken += ! std::isfinite (out);
                    if (tinyWord (floatWord (out))) ++(tiny (in) ? kept : made);
                    inFile += words[(std::size_t) n * 2 + c] != floatWord (out);
                }
        }
    std::printf ("chains, %ld renders: %ld new tiny floats, %ld kept from the source, %ld words of the files not as computed, %ld not finite\n", settings, made, kept, inFile, broken);
    CHECK (made == 0);
    CHECK (kept > 0);
    CHECK (inFile == 0);
    CHECK (broken == 0);
}

TEST_CASE ("tiny rule: chains on eight threads at once, half of them with a processor that takes tiny numbers for 0: each the same as alone", "[editor][dsp][transient][filter][d71]")
{
    const std::vector<std::vector<float>> x { provoking (5), provoking (9) };
    auto normal = x;
    for (auto& c : normal) for (auto& v : c) if (tiny ((double) v)) v = std::signbit (v) ? -0.0f : 0.0f;
    const auto pcm = toPcm (x), without = toPcm (normal);
    long different = 0, lost = 0;
    for (const auto& chain : chains())
    {
        const auto one = renderWith (pcm, chain), plain = renderWith (without, chain);
        REQUIRE ((one.ok() && plain.ok()));
        const auto a = hashOf (one->channels), b = hashOf (plain->channels);
        std::vector<std::string> own (8), clean (8);
        std::vector<std::thread> threads;
        for (std::size_t i = 0; i < 8; ++i) threads.emplace_back ([&, i]
        {
#if defined(__x86_64__) || defined(_M_X64) || (defined(__aarch64__) && ! defined(_MSC_VER))
            std::unique_ptr<TinyIsZero> mode;
            if (i % 2) mode = std::make_unique<TinyIsZero>();
#endif
            const auto y = renderWith (pcm, chain), z = renderWith (without, chain);
            own[i] = y.ok() ? hashOf (y->channels) : "refused";
            clean[i] = z.ok() ? hashOf (z->channels) : "refused";
        });
        for (auto& t : threads) t.join();
        for (std::size_t i = 0; i < 8; ++i) { different += clean[i] != b; if (i % 2 == 0) different += own[i] != a; else lost += own[i] != a; }
    }
    std::printf ("chains on 8 threads: %ld different; with tiny numbers taken for 0, %ld of the %zu renders of a source that has them differ (allowed: the processor drops the source's)\n", different, lost, chains().size() * 4);
    CHECK (different == 0);
}
