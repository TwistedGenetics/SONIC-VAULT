// SV-ENG-018 (package D, D3; ADR-0042): while a sound plays in the sample editor, another pitch, another crop or the other side of A/B takes over at
// the same place of the SOURCE. Every sample of these clips says which source frame it is, so what the device gets can be read back as a position and
// compared with where the sound must be, worked out here by its own arithmetic and not by the engine's.
#include <catch2/catch_test_macros.hpp>
#include "sv/engine/Audition.h"
#include "sv/core/Realtime.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

using sv::engine::AudioClip;
using sv::engine::AuditionEngine;
using sv::engine::ClipPtr;

namespace {

constexpr double rate = 48000, scale = 1 << 20;
constexpr int block = 128, fadeFrames = 240;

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

using TheWay = OldWay;

const std::vector<Render> pitches { { 0, 48000, 1 }, { 0, 48000, std::exp2 (1 / 12.0) }, { 0, 48000, std::exp2 (-7 / 12.0) }, { 0, 48000, std::exp2 (0.05 / 12) }, { 0, 48000, 2 }, { 0, 48000, 0.5 } };
const std::vector<Render> crops { { 0, 48000, 1 }, { 1000, 48000, 1 }, { 1000, 40000, 1 }, { 300, 44000, 1 } };
const std::vector<Render> sides { { 0, 48000, 1 }, { 6000, 30000, std::exp2 (3 / 12.0) } };          // B, the original; A, cropped and repitched
const std::vector<Render> sidesAlike { { 0, 48000, 1 }, { 0, 48000, 1 } };                           // A with gain only: the same length

} // namespace

TEST_CASE ("SV-ENG-018: 1000 exchanges each of pitch, crop and A/B, with blocks played on the way: none repeated, the place in the source kept", "[engine][d3]")
{
    for (const auto& [name, renders] : { std::pair { "pitch", pitches }, { "crop", crops }, { "A/B, different lengths", sides }, { "A/B, the same length", sidesAlike } })
        for (const int late : { 0, 1, 3 })
        {
            INFO (name << ", " << late << " blocks late");
            std::printf ("%s:\n", name);
            const auto c = run<TheWay> (renders, 1000, late);
            CHECK (c.repeated == 0);
            CHECK (c.wrong == 0);
            CHECK (c.unread == 0);
        }
}
