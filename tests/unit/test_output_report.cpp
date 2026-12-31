// D-73 (Review 12, section 4): what left the engine, counted on the finished output. The counts are made here again from the samples that process() gave.
#include <catch2/catch_test_macros.hpp>
#include "sv/core/Realtime.h"
#include "sv/engine/Audition.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <limits>
#include <thread>
#include <vector>

using sv::engine::AudioClip;
using sv::engine::AuditionEngine;
using sv::engine::ClipPtr;
using sv::engine::OutputReport;

namespace {

ClipPtr clipOf (std::vector<float> interleaved, int channels = 1)
{
    auto c = std::make_shared<AudioClip>();
    c->sampleId = 1; c->sampleRate = 48000; c->channels = channels; c->samples.assign (interleaved.begin(), interleaved.end());
    return c;
}
/** Counts from outside, on the very samples handed to the device. */
struct Outside
{
    OutputReport r;
    void add (const std::vector<float>& x)
    {
        for (float v : x)
        {
            if (! std::isfinite (v)) { ++r.notFinite; continue; }
            r.over += v > 1.0f || v < -1.0f;
            r.peak = std::max (r.peak, std::abs (v));
        }
    }
};
void block (AuditionEngine& e, int channels, int frames, Outside* o = nullptr)
{
    std::vector<float> l ((std::size_t) frames), r ((std::size_t) frames);
    float* ch[2] { l.data(), r.data() };
    e.process (ch, channels, frames);
    if (o != nullptr) { o->add (l); if (channels > 1) o->add (r); }
}
bool same (const OutputReport& a, const OutputReport& b) { return a.over == b.over && a.notFinite == b.notFinite && a.peak == b.peak; }

} // namespace

TEST_CASE ("output report: exactly 0 dBFS is not over, one step more is; signs, stereo, and values that are not numbers", "[engine][output][d73]")
{
    const float up = std::nextafter (1.0f, 2.0f), inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    struct Case { float l, r; std::uint64_t over, bad; float peak; };
    for (const auto& k : { Case { 1, -1, 0, 0, 1 }, Case { up, 0, 1, 0, up }, Case { 0, -up, 1, 0, up }, Case { up, -up, 2, 0, up }, Case { 0.5f, 0.25f, 0, 0, 0.5f },
                           Case { nan, 0.5f, 0, 1, 0.5f }, Case { inf, -inf, 0, 2, 0 }, Case { 0, 0, 0, 0, 0 }, Case { -0.0f, 0, 0, 0, 0 } })
    {
        AuditionEngine e;
        e.prepare (48000, 64);
        CHECK (same (e.outputReport(), {}));
        std::vector<float> x (32 * 2, 0.0f);
        x[20] = k.l; x[21] = k.r;                      // one frame, volume 1
        e.play (clipOf (x, 2), false);
        block (e, 2, 64);
        const auto r = e.outputReport();
        INFO (k.l << " " << k.r);
        CHECK (r.over == k.over);
        CHECK (r.notFinite == k.bad);
        CHECK (r.peak == k.peak);
    }
}

TEST_CASE ("output report: it is what the device gets, after the volume, the notes, an exchange and the fold to one channel", "[engine][output][d73]")
{
    const std::vector<float> loud (9600, 0.8f), opposite = [] { std::vector<float> v; for (int i = 0; i < 9600; ++i) { v.push_back (1.6f); v.push_back (-1.6f); } return v; }();
    AuditionEngine e;
    e.prepare (48000, 256);
    Outside o;
    REQUIRE (e.noteOn (60, clipOf (loud), 1.0f));
    block (e, 2, 256, &o);
    CHECK (e.outputReport().over == 0);                // one note fits
    REQUIRE (e.noteOn (64, clipOf (loud), 1.0f));
    block (e, 2, 256, &o);
    CHECK (e.outputReport().over == 512);              // two add up: both channels, every frame
    CHECK (same (e.outputReport(), o.r));
    // it stays when the sound is quiet again, until it is cleared
    e.allNotesOff();
    for (int i = 0; i < 20; ++i) block (e, 2, 256, &o);
    CHECK (same (e.outputReport(), o.r));
    CHECK (e.outputReport().over >= 512);
    e.clearOutputReport();
    CHECK (same (e.outputReport(), {}));               // at once, not at the next block
    block (e, 2, 256);
    CHECK (same (e.outputReport(), {}));
    // the volume comes before the measurement: turned down it fits, the ramp included
    o = {};
    e.setVolume (0.5f);
    block (e, 2, 256, &o);
    e.play (clipOf (opposite, 2), true);
    for (int i = 0; i < 8; ++i) block (e, 2, 256, &o);
    CHECK (e.outputReport().over == 0);
    CHECK (e.outputReport().peak == 0.8f);
    CHECK (same (e.outputReport(), o.r));
    // one channel: the two sides cancel, and the device gets silence. A block larger than the engine's own room
    e.setVolume (1.0f);
    block (e, 2, 256);
    e.clearOutputReport();
    block (e, 1, 9000);
    CHECK (same (e.outputReport(), {}));
    e.clearOutputReport();
    o = {};
    // exchanges of a loud sound: the equal-power curve goes over by itself
    e.play (clipOf (loud), true);
    for (int i = 0; i < 4; ++i) block (e, 2, 256);
    e.clearOutputReport();
    e.play (clipOf (loud), true, 100);
    for (int i = 0; i < 4; ++i) block (e, 2, 256, &o);
    CHECK (o.r.over > 0);
    CHECK (o.r.peak < 0.8f * 1.4143f);
    CHECK (same (e.outputReport(), o.r));
    block (e, 2, 0, &o);                               // an empty block is nothing
    CHECK (same (e.outputReport(), o.r));
}

TEST_CASE ("output report: read and cleared from another thread while a device thread runs; no allocation, lock or wait on the audio thread (rule 3)", "[engine][output][rt][d73]")
{
    AuditionEngine e;
    e.prepare (48000, 128);
    e.play (clipOf (std::vector<float> (48000, 1.5f)), true);
    std::atomic<bool> done { false };
    std::atomic<std::uint64_t> blocks { 0 }, broken { 0 };
    std::thread device ([&]
    {
        std::vector<float> l (128), r (128);
        float* ch[2] { l.data(), r.data() };
        sv::rt::resetViolations();
        while (! done) { e.process (ch, 2, 128); blocks.fetch_add (1); }
        const auto& v = sv::rt::violations();
        broken = v.allocations.load() + v.frees.load() + v.locks.load() + v.blocking.load() + v.io.load();
    });
    bool sane = true;
    for (int k = 0; k < 400; ++k)
    {
        const auto from = blocks.load();
        e.clearOutputReport();
        const auto r = e.outputReport();
        const auto to = blocks.load();
        // nothing older than the clear: at most the blocks that ended since, and the one before the counter was raised
        sane = sane && r.over <= (to - from + 2) * 256 && r.notFinite == 0 && (r.peak == 0 || r.peak <= 1.5f);
        for (std::uint64_t before = 0, i = 0; i < 20; ++i) { const auto now = e.outputReport().over; sane = sane && now >= before && now % 256 == 0; before = now; }
        std::this_thread::sleep_for (std::chrono::microseconds (100));
    }
    done = true;
    device.join();
    CHECK (sane);
    CHECK (broken == 0);
    CHECK (blocks > 0);
}

TEST_CASE ("output report: what it costs, on this machine (reported, not judged)", "[engine][output][print-on-pass][d73]")
{
    // the same block, processed with a sound and 8 notes; and the reading alone, as the loop of measureOutput() written again here
    AuditionEngine e;
    e.prepare (48000, 512);
    e.play (clipOf (std::vector<float> (96000, 0.4f), 2), true);
    for (int k = 0; k < 8; ++k) REQUIRE (e.noteOn (60 + k, clipOf (std::vector<float> (96000, 0.1f), 2), 1.0f, true));
    for (const int frames : { 64, 512 })
    {
        std::vector<float> l ((std::size_t) frames), r ((std::size_t) frames);
        float* ch[2] { l.data(), r.data() };
        std::vector<double> all, silent;
        AuditionEngine idle;                               // nothing plays: the fill with silence and the measurement
        idle.prepare (48000, 512);
        for (int k = 0; k < 4000; ++k)
        {
            const auto a = std::chrono::steady_clock::now();
            e.process (ch, 2, frames);
            const auto b = std::chrono::steady_clock::now();
            idle.process (ch, 2, frames);
            const auto c = std::chrono::steady_clock::now();
            all.push_back (std::chrono::duration<double, std::micro> (b - a).count());
            silent.push_back (std::chrono::duration<double, std::micro> (c - b).count());
        }
        for (auto* v : { &all, &silent }) std::sort (v->begin(), v->end());
        std::printf ("output report: %d frames, 2 channels: a sound and 8 notes, all of process() %.2f us (median; 99 %% %.2f), idle engine with the measurement %.2f us (99 %% %.2f); the block lasts %.0f us\n",
                     frames, all[2000], all[3960], silent[2000], silent[3960], frames / 0.048);
    }
    SUCCEED();
}
