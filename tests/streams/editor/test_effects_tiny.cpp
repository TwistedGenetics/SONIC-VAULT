// D-70 (Review 10, decision 5; SPEC-TRANSIENT-1 addendum 2): numbers under 2^-126 ("tiny", subnormal as a 32-bit float). Those a source has pass through; the
// filter and the transient shaper never make new ones. N1 (the separate sounds) is measured by tests/dsp/transient/measure.py; N2 to N5 are here.
#include "EffectTestSupport.h"
#include <algorithm>
#include <cstdio>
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
