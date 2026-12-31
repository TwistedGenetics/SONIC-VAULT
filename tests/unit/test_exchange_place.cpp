// SV-ENG-018 (package D, D3; ADR-0042): while a sound plays in the sample editor, another pitch, another crop or the other side of A/B takes over at
// the same place of the SOURCE. Every sample of these clips says which source frame it is, so what the device gets can be read back as a position and
// compared with where the sound must be, worked out here by its own arithmetic and not by the engine's.
#include <catch2/catch_test_macros.hpp>
#include "sv/engine/Audition.h"
#include "sv/core/Realtime.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

using sv::engine::AudioClip;
using sv::engine::AuditionEngine;
using sv::engine::ClipPtr;
using Place = AuditionEngine::Place;
using Curve = AuditionEngine::Curve;

namespace {

constexpr double rate = 48000, scale = 1 << 20;
constexpr int block = 128, fadeFrames = 240;
const int theSource = 0;                 // only its address counts

/** Source frames [start, end) at `step` source frames for each frame of the clip. */
struct Render
{
    double start = 0, end = 48000, step = 1;
    std::int64_t frames() const { return (std::int64_t) std::nearbyint ((end - start) / step); }
    double at (double pos) const { return start + pos * step; }
};

ClipPtr clipOf (const Render& r)
{
    auto c = std::make_shared<AudioClip>();
    c->sampleId = 1; c->sampleRate = rate; c->channels = 1;
    c->timeline = { &theSource, r.start, r.step };
    for (std::int64_t i = 0; i < r.frames(); ++i) c->samples.push_back ((float) ((r.at ((double) i) + 1) / scale));   // + 1: frame 0 is not silence
    return c;
}

/** Where the sound must be: the arithmetic of the owner's timeline. */
struct Ideal
{
    Render r;
    double pos = 0;
    bool loop = true;
    double seam() const { return (double) std::min<std::int64_t> (64, r.frames() / 4); }
    void advance (int n)
    {
        pos += n;
        while (loop && pos >= (double) r.frames()) pos += seam() - (double) r.frames();
    }
    void to (const Render& next)
    {
        const double p = (r.at (pos) - next.start) / next.step;
        r = next;
        pos = p < 0 || p >= (double) next.frames() ? 0 : p;
    }
    bool readable() const { return pos >= seam() && pos < (double) r.frames() - seam(); }   // not where the loop's seam mixes two places
};

/** What EditorHost::play did for pitch, crop and A/B: the position read on the message thread, then play(). */
struct OldWay
{
    std::int64_t seen = 0;
    void look (const AuditionEngine& e) { seen = e.positionFrames(); }
    void swap (AuditionEngine& e, const Render& r, bool loop) const { e.play (clipOf (r), loop, seen >= r.frames() ? 0 : seen); }
};

struct Count { int exchanges = 0, repeated = 0, wrong = 0, unread = 0; double worst = 0; };

/** `n` exchanges through `renders` in turn. Between the look at the position and the exchange, `late` blocks play. */
template <typename Way>
Count run (const std::vector<Render>& renders, int n, int late, bool loop = true)
{
    AuditionEngine e;
    e.prepare (rate, block);
    std::vector<float> l (block), r (block);
    float* out[2] { l.data(), r.data() };
    Ideal ideal { renders[0], 0, loop };
    Count c;
    e.play (clipOf (renders[0]), loop);
    const auto play = [&] { e.process (out, 2, block); ideal.advance (block); e.collectGarbage(); };
    for (int i = 0; i < 7; ++i) play();
    for (int k = 1; k <= n; ++k)
    {
        Way way;
        way.look (e);
        for (int i = 0; i < late; ++i) play();
        const auto& next = renders[(std::size_t) k % renders.size()];
        way.swap (e, next, loop);
        Ideal time = ideal;                                    // the same time from the start of the new clip: what the old way aimed at
        time.r = next;
        if (time.pos >= (double) next.frames()) time.pos = 0;
        ideal.to (next);
        ++c.exchanges;
        const auto step = [&] (int frames) { e.process (out, 2, frames); ideal.advance (frames); time.advance (frames); };
        for (int i = 0; i < 2 + k % 3; ++i) step (block);      // the fade of 240 frames is over
        e.collectGarbage();
        bool read = false;                                     // the first place after it that can be read
        for (int tries = 0; tries < 6 && ! read; ++tries)
        {
            read = ideal.readable();
            const Ideal now = ideal, then = time;
            step (read ? 1 : block);
            if (! read) continue;
            const double heard = ((double) l[0] * scale - 1 - next.start) / next.step;         // as a frame of the new clip
            const double error = heard - now.pos;
            c.worst = std::max (c.worst, std::abs (error) * next.step);
            const auto isOneBack = [&] (const Ideal& x) { Ideal y = x; y.pos -= late * block; return late > 0 && std::abs (heard - y.pos) <= 1.2; };
            if (std::abs (error) > 1.2)                        // more than a frame: it is counted, and the sound is followed from where it is
            {
                ++c.wrong;
                if (isOneBack (now) || isOneBack (then)) ++c.repeated;                         // what was played in between is played again
                ideal.pos = std::nearbyint (heard) + 1;
            }
        }
        if (! read) ++c.unread;
    }
    std::printf ("      %d exchanges, %d late blocks: %d repeated, %d at a wrong place (at most %.2f source frames), %d not readable\n", c.exchanges, late, c.repeated, c.wrong, c.worst, c.unread);
    return c;
}

/** ADR-0042: nothing is read on the message thread. */
struct TheWay
{
    void look (const AuditionEngine&) {}
    void swap (AuditionEngine& e, const Render& r, bool loop) const { e.exchangeAtPlace (clipOf (r), loop, Place::source, Curve::equalPower); }
};

const std::vector<Render> pitches { { 0, 48000, 1 }, { 0, 48000, std::exp2 (1 / 12.0) }, { 0, 48000, std::exp2 (-7 / 12.0) }, { 0, 48000, std::exp2 (0.05 / 12) }, { 0, 48000, 2 }, { 0, 48000, 0.5 } };
const std::vector<Render> crops { { 0, 48000, 1 }, { 1000, 48000, 1 }, { 1000, 40000, 1 }, { 300, 44000, 1 } };
const std::vector<Render> sides { { 0, 48000, 1 }, { 6000, 30000, std::exp2 (3 / 12.0) } };          // B, the original; A, cropped and repitched
const std::vector<Render> sidesAlike { { 0, 48000, 1 }, { 0, 48000, 1 } };                           // A with gain only: the same length

} // namespace

TEST_CASE ("SV-ENG-018: 1000 exchanges each of pitch, crop and A/B, with blocks played on the way: none repeated, the place in the source kept", "[engine][d3]")
{
    for (const auto& [name, renders] : { std::pair { "pitch", pitches }, { "crop", crops }, { "A/B, different lengths", sides }, { "A/B, the same length", sidesAlike } })
    {
        for (const int late : { 0, 1, 3 })
        {
            INFO (name << ", " << late << " blocks late");
            std::printf ("%s:\n", name);
            const auto c = run<TheWay> (renders, 1000, late);
            CHECK (c.repeated == 0);
            CHECK (c.wrong == 0);
            CHECK (c.unread == 0);
        }
        std::printf ("%s, the way before the correction:\n", name);
        CHECK (run<OldWay> (renders, 1000, 1).repeated > 900);         // the measurement can see it
    }
}

namespace {

ClipPtr sound (const Render& r, const std::function<float (double)>& at, int id = 1, const void* source = &theSource)
{
    auto c = std::make_shared<AudioClip>();
    c->sampleId = id; c->sampleRate = rate; c->channels = 1; c->timeline = { source, r.start, r.step };
    for (std::int64_t i = 0; i < r.frames(); ++i) c->samples.push_back (at (r.at ((double) i)));
    return c;
}
std::vector<float> take (AuditionEngine& e, int frames, int size = block)
{
    std::vector<float> l ((std::size_t) size), r ((std::size_t) size), all;
    float* out[2] { l.data(), r.data() };
    for (int done = 0; done < frames; done += size)
    {
        const int n = std::min (size, frames - done);
        e.process (out, 2, n);
        all.insert (all.end(), l.begin(), l.begin() + n);
    }
    return all;
}
float place (double source) { return (float) ((source + 1) / scale); }
double heard (float v) { return (double) v * scale - 1; }
float tone (double source) { return (float) (0.3 * std::sin (2 * 3.14159265358979323846 * 441 * source / rate)); }
double maxStep (const std::vector<float>& v) { double m = 0; for (std::size_t i = 1; i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i] - v[i - 1])); return m; }

} // namespace

TEST_CASE ("exchangeAtPlace(): several exchanges in one block, one in every block, and 1000 without rounding adding up", "[engine][d3]")
{
    AuditionEngine e;
    e.prepare (rate, block);
    e.play (sound (pitches[0], place), true);
    take (e, 10 * block);
    for (int k = 1; k <= 5; ++k) e.exchangeAtPlace (sound (pitches[(std::size_t) k], place), true, Place::source, Curve::equalPower);   // the audio thread has seen none of them
    e.exchangeAtPlace (sound (pitches[0], place), true, Place::source, Curve::equalPower);
    CHECK (std::abs (heard (take (e, 4 * block).back()) - (14 * block - 1)) < 1.1);

    // one in every block: the fades overlap; the place still moves by its own step for each frame, over 1000 of them (and no loop on the way)
    const Render a { 0, 900000, 1 }, b { 200, 800000, 1.25 };
    const auto ca = sound (a, place), cb = sound (b, place);
    AuditionEngine f;
    f.prepare (rate, block);
    f.play (ca, true, 1000);
    double at = 1000;
    take (f, 4 * block); at += 4 * block;
    for (int k = 0; k < 1000; ++k)
    {
        const bool toB = k % 2 == 0;
        f.exchangeAtPlace (toB ? cb : ca, true, Place::source, Curve::equalPower);
        take (f, block);
        at += block * (toB ? b.step : a.step);
        f.collectGarbage();
    }
    const auto last = take (f, 3 * block);          // the last one was to a
    const double error = heard (last.back()) - (at + 3 * block - 1);
    std::printf ("exchange in every block, 1000 times: %.2f source frames from where it must be\n", error);
    CHECK (std::abs (error) < 0.75);                // half a frame, and the word length of this ramp near its end
}

TEST_CASE ("exchangeAtPlace(): round a loop's end, at every distance from it, for equal and for other lengths", "[engine][d3]")
{
    const Render r { 0, 4800, 1 };
    for (const int before : { 700, 300, 129, 128, 127, 64, 63, 1, 0 })          // frames before the end when the exchange comes
    {
        INFO (before << " frames before the end");
        AuditionEngine x, plain;
        for (auto* e : { &x, &plain }) { e->prepare (rate, block); e->play (sound (r, tone), true); take (*e, 4800 - before, 1); }
        CHECK (x.positionFrames() == 4800 - before);
        x.exchangeAtPlace (sound (r, tone), true, Place::source, Curve::equalGain);
        const auto p = take (x, 6000), q = take (plain, 6000);
        double d = 0;
        for (std::size_t i = 0; i < p.size(); ++i) d = std::max (d, (double) std::abs (p[i] - q[i]));
        CHECK (d < 2e-6);

        // the end moved outwards: it goes on past the old one (at the very end it had gone round already); moved inwards: cropped away, it begins again
        AuditionEngine y;
        y.prepare (rate, block);
        y.play (sound (r, place), true);
        take (y, 4800 - before, 1);
        y.exchangeAtPlace (sound ({ 0, 9600, 1 }, place), true, Place::source, Curve::equalPower);
        CHECK (std::abs (heard (take (y, 512).back()) - (before == 0 ? 64 + 511 : 4800 - before + 511)) < 1.1);
        AuditionEngine z;
        z.prepare (rate, block);
        z.play (sound (r, place), true);
        take (z, 4800 - before, 1);
        z.exchangeAtPlace (sound ({ 0, 3000, 1 }, place), true, Place::source, Curve::equalPower);
        CHECK (std::abs (heard (take (z, 512).back()) - (before == 0 ? 64 + 511 : 511)) < 1.1);
    }
}

TEST_CASE ("exchangeAtPlace(): a crop that takes the place away gives the new beginning, with the sample's own attack", "[engine][d3]")
{
    for (const auto& next : { Render { 20000, 48000, 1 }, Render { 0, 5000, 1 } })     // now before the start, now after the end
    {
        AuditionEngine e;
        e.prepare (rate, block);
        e.play (sound ({ 0, 48000, 1 }, [] (double) { return 0.0f; }), true);          // silent, so that only the new one is heard
        take (e, 80 * block);
        e.exchangeAtPlace (sound (next, place), true, Place::source, Curve::equalGain);
        const auto got = take (e, 1000);
        for (std::size_t i = 0; i < got.size(); ++i) REQUIRE (got[i] == place (next.start + (double) i));
    }
}

TEST_CASE ("exchangeAtPlace(): backwards, both ways; Place::time keeps the time since the clip's start", "[engine][d3]")
{
    const Render forwards { 1000, 41000, 1 }, back { 40999, 999, -1 };     // the same crop, reversed: its first frame is the last of the region
    REQUIRE (back.frames() == 40000);
    AuditionEngine e;
    e.prepare (rate, block);
    e.play (sound (forwards, place), false);
    take (e, 10 * block);                                                  // the next frame is 1000 + 1280
    e.exchangeAtPlace (sound (back, place), false, Place::source, Curve::equalPower);
    CHECK (heard (take (e, 512).back()) == 2280 - 511);
    e.exchangeAtPlace (sound (forwards, place), false, Place::source, Curve::equalPower);
    CHECK (heard (take (e, 512).back()) == 2280 - 512 + 511);
    e.exchangeAtPlace (sound (back, place), false, Place::time, Curve::equalPower);
    CHECK (heard (take (e, 512).back()) == 40999 - (2280 - 1000) - 511);
}

TEST_CASE ("exchangeAtPlace(): at the end of a sound that plays once nothing starts again, whatever the caller saw", "[engine][d3]")
{
    const Render r { 0, 4800, 1 };
    for (const int late : { 0, 1, 2, 500 })                              // frames played after the last one
    {
        INFO (late);
        AuditionEngine e;
        e.prepare (rate, block);
        e.play (sound (r, place), false);
        take (e, 4800 + late, 1);
        e.exchangeAtPlace (sound ({ 0, 4800, 0.5 }, place, 2), false, Place::source, Curve::equalPower);
        for (const float v : take (e, 2000)) REQUIRE (v == 0.0f);
        CHECK_FALSE (e.isPlaying());
    }
    // an exchange near the end: the new one ends where the old one would, at its own speed
    AuditionEngine e;
    e.prepare (rate, block);
    e.play (sound (r, place), false);
    take (e, 4700, 1);
    e.exchangeAtPlace (sound ({ 0, 4800, 0.5 }, place), false, Place::source, Curve::equalPower);
    const auto got = take (e, 1000, 1);
    CHECK (got[199] != 0.0f); CHECK (got[200] == 0.0f);

    // stopped; another sound; a clip that does not say what it is; an empty one
    AuditionEngine s;
    s.prepare (rate, block);
    s.play (sound (r, place), true);
    take (s, 1280);
    s.stop();
    s.exchangeAtPlace (sound (r, place), true, Place::source, Curve::equalPower);
    take (s, 512);
    for (const float v : take (s, 512)) REQUIRE (v == 0.0f);
    const int another = 0;
    const auto browser = sound (r, tone, 7, &another);
    for (const ClipPtr& mine : { sound (r, place, 1), sound (r, place, 1, nullptr), sound ({ 0, 0, 1 }, place, 1, &another) })
    {
        AuditionEngine b, plain;
        for (auto* x : { &b, &plain }) { x->prepare (rate, block); x->play (browser, true); take (*x, 1280); }
        b.exchangeAtPlace (mine, true, Place::source, Curve::equalPower);
        CHECK (take (b, 3000) == take (plain, 3000));
        CHECK (b.playingSampleId() == 7);
    }
}

TEST_CASE ("exchangeAtPlace(): with nothing changed but the sound, it is exchange() bit for bit, also in the middle of fades", "[engine][d3][adr38]")
{
    const Render r { 0, 4800, 1 };
    const auto quieter = [] (double s) { return 0.5f * tone (s); };
    for (const int every : { 64, 100, 128, 256, 1000 })
        for (const int start : { 0, 1000 })
        {
            INFO ("every " << every << " frames, from " << start);
            AuditionEngine a, b;
            for (auto* e : { &a, &b }) { e->prepare (rate, block); e->play (sound (r, tone), true, start); }
            for (int k = 0; k < 60; ++k)
            {
                REQUIRE (take (a, every) == take (b, every));
                const auto clip = k % 2 == 0 ? sound (r, quieter) : sound (r, tone);
                a.exchange (clip, true, a.positionFrames());
                b.exchangeAtPlace (clip, true, Place::source, Curve::equalGain);
            }
            CHECK (take (a, 3000) == take (b, 3000));
        }
}

TEST_CASE ("exchangeAtPlace(): no jump greater than play() gives at the right place; a crop does not swell", "[engine][d3]")
{
    // the best that the way before could do: no block on the way, and the caller told the right place
    struct Case { const char* name; Render a, b; Curve curve; };
    for (const auto& c : { Case { "pitch +1 semitone", pitches[0], pitches[1], Curve::equalPower }, Case { "pitch -7 semitones", pitches[0], pitches[2], Curve::equalPower },
                           Case { "pitch +5 cents", pitches[0], pitches[3], Curve::equalPower }, Case { "crop", crops[0], crops[2], Curve::equalGain }, Case { "A/B", sides[0], sides[1], Curve::equalPower } })
    {
        double worst[2] { 0, 0 }, peak[2] { 0, 0 };
        for (int at = 7000; at < 7400; at += 7)
            for (const int way : { 0, 1 })
            {
                AuditionEngine e;
                e.prepare (rate, block);
                e.play (sound (c.a, tone), false);
                take (e, at, 1);
                if (way == 0) e.play (sound (c.b, tone), false, std::llround ((c.a.at (at) - c.b.start) / c.b.step));
                else e.exchangeAtPlace (sound (c.b, tone), false, Place::source, c.curve);
                const auto got = take (e, 600);
                worst[way] = std::max (worst[way], maxStep (got));
                for (const float v : got) peak[way] = std::max (peak[way], (double) std::abs (v));
            }
        std::printf ("%-20s largest step %.5f with play(), %.5f at its place; highest value %.4f and %.4f (the tone: 0.3)\n", c.name, worst[0], worst[1], peak[0], peak[1]);
        CHECK (worst[1] <= worst[0] * 1.001);
        CHECK (peak[1] <= peak[0] * 1.001);
        if (c.curve == Curve::equalGain) CHECK (peak[1] < 0.3 + 2e-6);
    }
}

TEST_CASE ("exchangeAtPlace() from another thread: nothing is allocated, freed, locked or waited for on the audio thread (rule 3)", "[engine][rt][d3]")
{
    AuditionEngine e;
    e.prepare (rate, block);
    std::atomic<bool> done { false };
    std::thread control ([&]
    {
        e.play (sound (pitches[0], tone), true);
        for (int k = 0; k < 1000; ++k)
        {
            const auto& all = k % 3 == 0 ? pitches : k % 3 == 1 ? crops : sides;
            auto r = all[(std::size_t) k % all.size()];
            r.end = std::min (r.end, r.start + 6000);                    // short, so that places fall outside and loops go round
            e.exchangeAtPlace (sound (r, tone), true, k % 7 == 0 ? Place::time : Place::source, k % 2 == 0 ? Curve::equalGain : Curve::equalPower);
            if (k % 100 == 99) e.stop();
            if (k % 100 == 0) e.play (sound (pitches[0], tone), true);
            e.collectGarbage();
            std::this_thread::sleep_for (std::chrono::microseconds (100));
        }
        done = true;
    });
    std::vector<float> l (block), r (block);
    float* out[2] { l.data(), r.data() };
    sv::rt::resetViolations();
    while (! done) e.process (out, 2, block);
    for (int i = 0; i < 200; ++i) e.process (out, 2, block);
    const auto& v = sv::rt::violations();
    const auto allocations = v.allocations.load(), frees = v.frees.load(), locks = v.locks.load(), blocking = v.blocking.load(), io = v.io.load();
    control.join();
    e.collectGarbage();
    CHECK (e.clipsStarted() > 500);
    CHECK (allocations == 0);
    CHECK (frees == 0);
    if (sv::rt::blockingInstrumented()) { CHECK (locks == 0); CHECK (blocking == 0); CHECK (io == 0); }
}

TEST_CASE ("exchangeAtPlace(): the same full-scale sound on both sides swells by at most 3.01 dB, for the 5 ms of the switch only; a crop not at all (Review 09, D3)", "[engine][d3]")
{
    const auto full = [] (double) { return 1.0f; };                          // the most alike two sounds can be
    for (const auto curve : { Curve::equalPower, Curve::equalGain })
    {
        AuditionEngine e;
        e.prepare (rate, block);
        e.play (sound (sidesAlike[0], full), false);
        for (const float v : take (e, 1280)) (void) v;
        e.exchangeAtPlace (sound (sidesAlike[1], full, 2), false, Place::source, curve);
        const auto got = take (e, 1280);
        double peak = 0; std::size_t last = 0;
        for (std::size_t i = 0; i < got.size(); ++i)
        {
            REQUIRE (std::isfinite (got[i]));
            peak = std::max (peak, (double) got[i]);
            if (std::abs (got[i] - 1.0f) > 1e-6f) last = i;
        }
        std::printf ("full scale, %s: highest value %.5f (%.3f dB), back at the level after %d frames\n", curve == Curve::equalPower ? "equal power" : "equal gain", peak, 20 * std::log10 (peak), (int) last + 1);
        CHECK (peak <= (curve == Curve::equalPower ? std::sqrt (2.0) + 1e-6 : 1 + 1e-6));
        if (curve == Curve::equalPower) CHECK (peak > 1.41);               // it is there, and is said in the known limitations
        CHECK (last < (std::size_t) fadeFrames + 1);
    }
}

TEST_CASE ("exchangeAtPlace(): a clip in pieces (a break fitted by slices): every place by its own slice, with no memory and no lock on the audio thread", "[engine][d3][slices]")
{
    using Piece = sv::engine::Timeline::Piece;
    const auto pieces = [] (std::vector<Piece> p) { return std::make_shared<const std::vector<Piece>> (std::move (p)); };
    // source slices [100, 1100), [1100, 1600), [1600, 3600); slower with gaps, and faster with their ends cut away
    const sv::engine::Timeline slow { &theSource, 0, 1, pieces ({ { 0, 1500, 100, 1000 }, { 1500, 750, 1100, 500 }, { 2250, 3000, 1600, 2000 } }) };
    const sv::engine::Timeline fast { &theSource, 0, 1, pieces ({ { 0, 500, 100, 1000 }, { 500, 250, 1100, 500 }, { 750, 1000, 1600, 2000 } }) };
    const sv::engine::Timeline line { &theSource, 0, 1 };
    CHECK (slow.at (0) == 100); CHECK (slow.at (999) == 1099); CHECK (slow.at (1000) == 1100); CHECK (slow.at (1499.5) == 1100); CHECK (slow.at (1500) == 1100); CHECK (slow.at (2000.5) == 1600);
    CHECK (slow.at (2250.25) == 1600.25); CHECK (slow.at (5249) == 3600); CHECK (slow.at (5250) == 3600); CHECK (slow.at (5260) == 3610); CHECK (slow.at (-5) == 95);
    CHECK (fast.at (499) == 599); CHECK (fast.at (500) == 1100); CHECK (fast.at (749) == 1349); CHECK (fast.at (1749) == 2599); CHECK (fast.at (1751) == 3601);
    CHECK (slow.placeOf (100) == 0); CHECK (slow.placeOf (1099) == 999); CHECK (slow.placeOf (1100) == 1500); CHECK (slow.placeOf (3599) == 4249); CHECK (slow.placeOf (3600) == 5250); CHECK (slow.placeOf (3601) == 5251); CHECK (slow.placeOf (90) == -10);
    CHECK (fast.placeOf (599) == 499); CHECK (fast.placeOf (600) == 500); CHECK (fast.placeOf (1099) == 500); CHECK (fast.placeOf (1100) == 500); CHECK (fast.placeOf (3000) == 1750);
    CHECK (line.at (7) == 7); CHECK (line.placeOf (7) == 7);
    CHECK (slow == sv::engine::Timeline { &theSource, 0, 1, pieces (*slow.pieces) }); CHECK_FALSE (slow == fast); CHECK_FALSE (slow == line);

    // the most pieces there can be, exchanged in every block
    std::vector<Piece> many;
    for (int i = 0; i < 4096; ++i) many.push_back ({ i * 12.0, 12, i * 10.0, 10 });
    const auto clip = [&] (sv::engine::Timeline t) { auto c = std::make_shared<AudioClip>(); c->sampleId = 1; c->sampleRate = rate; c->channels = 1; c->timeline = std::move (t); c->samples.assign (50000, 0.25f); return ClipPtr (c); };
    const auto a = clip ({ &theSource, 0, 1, pieces (many) }), b = clip ({ &theSource, 0, 1, pieces (many) }), whole = clip (line);
    many[4095].slot = 13;
    const auto other = clip ({ &theSource, 0, 1, pieces (many) });
    AuditionEngine e;
    e.prepare (rate, block);
    e.play (a, true, 5005);                                                     // 1 frame into slot 417: a place, not a gap
    std::vector<float> l (block), r (block);
    float* out[2] { l.data(), r.data() };
    e.process (out, 2, block);
    sv::rt::resetViolations();
    std::int64_t at = 5005 + block;
    for (int k = 0; k < 200; ++k)
    {
        e.exchangeAtPlace (k % 3 == 0 ? b : k % 3 == 1 ? other : a, true, Place::source, Curve::equalPower);
        if (k % 3 != 0)                                                          // another map: from a gap to the next slice
            if (const auto in = at % 12; in > 10) at += 12 - in; else if (in == 10) at += 2;
        e.process (out, 2, block);
        at += block;
        CHECK (e.positionFrames() == at);
    }
    const auto& v = sv::rt::violations();
    CHECK (v.allocations == 0); CHECK (v.frees == 0); CHECK (v.locks == 0); CHECK (v.blocking == 0); CHECK (v.io == 0);
}
