// Audition engine: real-time safety (no allocation, free or lock inside process()), click-free
// switching, stop fades, loop seams, volume ramps; and the resampler's accuracy against an analytic
// sine (independent reference). The keyboard's note voices (P-11, K-1/K-2): chords as the analytic sum
// of their clips, the velocity curve, release and steal fades, and the real-time hooks.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestSupport.h"
#include "sv/engine/Audition.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/core/Realtime.h"
#include "sv/core/Hash.h"
#include <sstream>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <map>
#include <cmath>
#include <fstream>
#include <functional>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace svtest;
using sv::engine::AudioClip;
using sv::engine::ClipPtr;

static ClipPtr makeClip (std::int64_t id, const std::vector<float>& mono, double rate)
{
    auto c = std::make_shared<AudioClip>();
    c->sampleId = id; c->sampleRate = rate; c->channels = 1; c->samples.assign (mono.begin(), mono.end());
    return c;
}

struct Rendered { std::vector<float> l, r; };
static Rendered render (sv::engine::AuditionEngine& e, int frames, int block = 256)
{
    Rendered out;
    std::vector<float> l ((std::size_t) block), r ((std::size_t) block);
    float* ch[2] = { l.data(), r.data() };
    for (int done = 0; done < frames; done += block)
    {
        const int n = std::min (block, frames - done);
        e.process (ch, 2, n);
        out.l.insert (out.l.end(), l.begin(), l.begin() + n);
        out.r.insert (out.r.end(), r.begin(), r.begin() + n);
    }
    return out;
}

static double maxStep (const std::vector<float>& v)
{
    double m = 0;
    for (std::size_t i = 1; i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i] - v[i - 1]));
    return m;
}

TEST_CASE ("Audition plays a clip sample-exactly from the start", "[engine]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    const auto tone = sine (1000, 0.5, 0.1, 48000);
    e.play (makeClip (1, tone, 48000), false);
    const auto out = render (e, 6000);
    for (std::size_t i = 0; i < tone.size(); ++i) { REQUIRE (out.l[i] == tone[i]); REQUIRE (out.r[i] == tone[i]); }
    CHECK (out.l[4900] == 0.0f);                // ended; one-shot
    CHECK_FALSE (e.isPlaying());
    e.collectGarbage();
}

TEST_CASE ("The audio thread records when each clip starts sounding (selection-to-sound measurement)", "[engine]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    CHECK (e.clipsStarted() == 0);
    const auto before = std::chrono::steady_clock::now().time_since_epoch();
    e.play (makeClip (1, sine (440, 0.5, 0.05, 48000), 48000), false);
    CHECK (e.clipsStarted() == 0);              // queued, not yet rendered
    render (e, 256);
    CHECK (e.clipsStarted() == 1);
    CHECK (e.lastStartNanos() >= std::chrono::duration_cast<std::chrono::nanoseconds> (before).count());
    e.play (makeClip (2, sine (220, 0.5, 0.05, 48000), 48000), false);
    render (e, 256);
    CHECK (e.clipsStarted() == 2);
    e.collectGarbage();
}

TEST_CASE ("Switching samples mid-waveform is click-free (equal-power 5 ms fade-out)", "[engine]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    // Switch 1000 frames in, mid-waveform (the 0.8 sine is at -0.69), to a new sound that starts at
    // zero: a hard cut would step by 0.69.
    e.play (makeClip (1, sine (1000, 0.8, 1.0, 48000), 48000), false);
    auto a = render (e, 1000);
    std::vector<float> b (48000);
    for (std::size_t i = 0; i < b.size(); ++i) b[i] = (float) (-0.8 * std::sin (2 * pi * 1000 * (double) i / 48000));
    e.play (makeClip (2, b, 48000), false);
    auto x = render (e, 2000);
    a.l.insert (a.l.end(), x.l.begin(), x.l.end());
    // The largest natural step of a 0.8-amplitude 1 kHz sine at 48 kHz is 2*pi*1000/48000*0.8 = 0.105;
    // the fade-out adds at most the sum of two such slopes.
    CHECK (maxStep (a.l) < 0.25);
    // After the fade (240 frames) only the new sample remains.
    CHECK (std::abs (x.l[600] - b[600]) < 1e-6);
    CHECK (e.playingSampleId() == 2);
    e.collectGarbage();
}

// ADR-0038. The same sound rendered again takes over in place: what both share must not swell.
TEST_CASE ("exchange(): the same sound taken over in place keeps its level; play() swells it by 3 dB; from frame 0 too", "[engine][adr38]")
{
    const auto tone = sine (441, 0.3, 1.0, 48000);
    const auto clip = [&] { return makeClip (1, tone, 48000); };
    auto worst = [&] (bool same, std::int64_t at)
    {
        sv::engine::AuditionEngine e;
        e.prepare (48000, 256);
        e.play (clip(), false);
        if (at > 0) render (e, (int) at);
        if (same) e.exchange (clip(), false, at); else e.play (clip(), false, at);
        const auto out = render (e, 2048);
        double d = 0;
        for (std::size_t i = 0; i < out.l.size(); ++i) d = std::max (d, (double) std::abs (out.l[i] - tone[(std::size_t) at + i]));
        e.collectGarbage();
        return d;
    };
    CHECK (worst (true, 5120) < 2e-6);
    CHECK (worst (false, 5120) > 0.1);       // the 41 % that made the exchange audible: the measurement can see it
    // in one block with the play it follows, and from the first frame
    CHECK (worst (true, 0) < 2e-6);
    // blocks played between the caller's look at the position and the exchange (seen once in about 100 exchanges in the app): nothing is repeated,
    // on the way, at a loop's seam, and at the very end of the loop
    const auto small = sine (441, 0.3, 0.1, 48000);           // 4,800 frames
    for (const int late : { 256, 512, 2048 })
        for (const int at : { 1024, 4608, 4800, 9728 })
        {
            INFO ("late by " << late << ", at " << at);
            sv::engine::AuditionEngine x, plain;
            for (auto* e : { &x, &plain }) { e->prepare (48000, 256); e->play (makeClip (1, small, 48000), true); }
            render (plain, at + late, 64); render (x, at, 64);
            const auto seen = x.positionFrames();
            render (x, late, 64);
            x.exchange (makeClip (1, small, 48000), true, seen);
            const auto p = render (x, 6000, 64), q = render (plain, 6000, 64);
            double d = 0;
            for (std::size_t i = 0; i < p.l.size(); ++i) d = std::max (d, (double) std::abs (p.l[i] - q.l[i]));
            CHECK (d < 2e-6);
        }
    // nothing plays: it is play()
    sv::engine::AuditionEngine a, b;
    for (auto* e : { &a, &b }) e->prepare (48000, 256);
    a.exchange (clip(), false, 1000); b.play (clip(), false, 1000);
    CHECK (render (a, 1024).l == render (b, 1024).l);
}

TEST_CASE ("exchange(): a tone exchanged every 100 ms, every block, and in the middle of play()'s fade never exceeds its own peak or jumps", "[engine][adr38]")
{
    const auto tone = sine (441, 0.3, 3.0, 48000);
    const double own = maxStep (tone);
    for (const int every : { 4800, 256, 128 })
    {
        INFO ("every " << every << " frames");
        sv::engine::AuditionEngine e;
        e.prepare (48000, 128);
        e.play (makeClip (1, tone, 48000), false);
        std::vector<float> out;
        for (int at = 0; at + every < 96000; at += every)
        {
            if (at > 0) e.exchange (makeClip (1, tone, 48000), false, at);
            const auto x = render (e, every, 128);
            out.insert (out.end(), x.l.begin(), x.l.end());
            e.collectGarbage();
        }
        double peak = 0;
        for (const float v : out) peak = std::max (peak, (double) std::abs (v));
        CHECK (peak <= 0.3 + 2e-6);
        if (every >= 256) CHECK (maxStep (out) < own * 1.35);   // 256 > the fade of 240 frames: never more than one pair
    }
    // play() is still fading in from a cursor when the exchange comes: no curve changes on the way
    sv::engine::AuditionEngine e;
    e.prepare (48000, 128);
    e.play (makeClip (1, tone, 48000), false, 1000);
    auto a = render (e, 128, 128).l;
    e.exchange (makeClip (1, tone, 48000), false, 1128);
    const auto b = render (e, 1024, 128).l;
    a.insert (a.end(), b.begin(), b.end());
    CHECK (maxStep (a) < own * 1.5);
    CHECK (b[900] == tone[1128 + 900]);
}

TEST_CASE ("exchange() from another thread: nothing is allocated, freed, locked or waited for on the audio thread (rule 3)", "[engine][rt][adr38]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 128);
    std::vector<ClipPtr> clips;
    for (int i = 0; i < 8; ++i) clips.push_back (makeClip (1, sine (441, 0.05 * (i + 1), 0.5, 48000), 48000));
    std::atomic<bool> done { false };
    std::thread control ([&]
    {
        e.play (clips[0], true);
        for (int k = 0; k < 400; ++k)
        {
            e.exchange (makeClip (1, std::vector<float> (clips[(std::size_t) k % clips.size()]->samples.begin(), clips[(std::size_t) k % clips.size()]->samples.end()), 48000), true, e.positionFrames());
            if (k % 50 == 49) e.play (clips[1], true);
            e.collectGarbage();
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
        done = true;
    });
    std::vector<float> l (128), r (128);
    float* ch[2] = { l.data(), r.data() };
    sv::rt::resetViolations();
    while (! done) e.process (ch, 2, 128);
    for (int i = 0; i < 200; ++i) e.process (ch, 2, 128);
    const auto allocations = sv::rt::violations().allocations.load(), frees = sv::rt::violations().frees.load(), locks = sv::rt::violations().locks.load(),
               blocking = sv::rt::violations().blocking.load(), io = sv::rt::violations().io.load();
    control.join();
    e.collectGarbage();
    CHECK (allocations == 0);
    CHECK (frees == 0);
    if (sv::rt::blockingInstrumented()) { CHECK (locks == 0); CHECK (blocking == 0); CHECK (io == 0); }
}

TEST_CASE ("Stop fades out over 5 ms and then outputs exact silence", "[engine]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    e.play (makeClip (1, std::vector<float> (48000, 0.5f), 48000), false);
    render (e, 512);
    e.stop();
    const auto out = render (e, 1024);
    CHECK (maxStep (out.l) <= 0.5 * (1.5707963 / 240) + 1e-4);   // smooth ramp, no step
    for (std::size_t i = 241; i < out.l.size(); ++i) REQUIRE (out.l[i] == 0.0f);
    CHECK_FALSE (e.isPlaying());
}

TEST_CASE ("Loop playback wraps with a cross-faded seam", "[engine]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    std::vector<float> ramp (4800);
    for (std::size_t i = 0; i < ramp.size(); ++i) ramp[i] = (float) i / 4800.0f - 0.5f;   // sawtooth: jumps 1.0 at the seam
    e.play (makeClip (1, ramp, 48000), true);
    const auto out = render (e, 4800 * 3);
    CHECK (e.isPlaying());
    CHECK (maxStep (out.l) < 0.05);               // the 1.0 jump is spread over 64 frames
}

TEST_CASE ("Volume changes ramp across a block instead of stepping", "[engine]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    e.play (makeClip (1, std::vector<float> (48000, 1.0f), 48000), false);
    render (e, 256);
    e.setVolume (0.5f);
    const auto out = render (e, 512);
    CHECK_THAT (out.l[0], Catch::Matchers::WithinAbs (1.0, 0.01));
    CHECK_THAT (out.l[300], Catch::Matchers::WithinAbs (0.5, 1e-6));
    CHECK (maxStep (out.l) < 0.01);
}

TEST_CASE ("process() never allocates, frees or locks, even while commands arrive (rule 3)", "[engine][rt]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    std::vector<ClipPtr> clips;
    for (int i = 0; i < 8; ++i) clips.push_back (makeClip (i + 1, sine (200 + 50 * i, 0.5, 0.05, 48000), 48000));
    std::atomic<bool> done { false };
    std::thread control ([&]
    {
        for (int k = 0; k < 400; ++k)
        {
            e.play (clips[(std::size_t) k % clips.size()], k % 3 == 0);
            if (k % 7 == 0) e.stop();
            e.setVolume (k % 2 ? 0.5f : 1.0f);
            e.collectGarbage();
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
        done = true;
    });
    std::vector<float> l (128), r (128);
    float* ch[2] = { l.data(), r.data() };
    sv::rt::resetViolations();
    while (! done) e.process (ch, 2, 128);
    for (int i = 0; i < 200; ++i) e.process (ch, 2, 128);
    const auto allocations = sv::rt::violations().allocations.load();
    const auto frees = sv::rt::violations().frees.load();
    const auto locks = sv::rt::violations().locks.load();
    const auto blocking = sv::rt::violations().blocking.load();
    const auto io = sv::rt::violations().io.load();
    control.join();
    e.collectGarbage();
    CHECK (allocations == 0);
    CHECK (frees == 0);
    if (sv::rt::blockingInstrumented())
    {
        CHECK (locks == 0);
        CHECK (blocking == 0);
        CHECK (io == 0);
    }
    else WARN ("Locks, waits and file I/O are intercepted on Linux only; this platform checks allocations and frees.");
}

TEST_CASE ("Rapid switching without the UI collecting never frees on the audio thread (SV-R06)", "[engine][rt]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 64);
    std::vector<ClipPtr> clips;
    for (int i = 0; i < 1200; ++i) clips.push_back (makeClip (i + 1, sine (300, 0.3, 0.02, 48000), 48000));
    std::vector<float> l (64), r (64);
    float* ch[2] = { l.data(), r.data() };
    sv::rt::resetViolations();
    for (int i = 0; i < 1200; ++i)
    {
        e.play (clips[(size_t) i], false);      // the UI keeps its own reference, as AppModel's cache does
        clips[(size_t) i].reset();               // ...then drops it, so the engine's is the last one
        e.process (ch, 2, 64);
    }
    CHECK (sv::rt::violations().frees == 0);
    CHECK (sv::rt::violations().allocations == 0);
    if (sv::rt::blockingInstrumented()) CHECK (sv::rt::violations().locks == 0);
    e.collectGarbage();
    for (int i = 0; i < 20; ++i) { e.process (ch, 2, 64); e.collectGarbage(); }   // overflow handed back
    CHECK_FALSE (e.isPlaying());
}

TEST_CASE ("Device restart, stop-then-play in one block, and loading during playback (SV-R06)", "[engine][rt]")
{
    TempDir t;
    writeWav (t.path / "a.wav", sine (220, 0.5, 0.3, 44100), 44100, 1);
    sv::engine::AuditionEngine e;
    e.prepare (48000, 128);
    std::atomic<bool> loaded { false };   // before the loader: it outlives the loader's callback
    sv::engine::ClipLoader loader;
    std::vector<float> l (128), r (128);
    float* ch[2] = { l.data(), r.data() };
    auto clip = makeClip (1, sine (440, 0.5, 0.5, 48000), 48000);
    e.play (clip, true);
    e.process (ch, 2, 128);
    // The device restarts at another rate (JUCE calls audioDeviceAboutToStart again).
    e.prepare (96000, 256);
    e.process (ch, 2, 128);
    // Stop and immediately start again: both commands arrive in one block.
    e.stop();
    e.play (clip, false);
    sv::rt::resetViolations();
    loader.request (2, t.path / "a.wav", 96000, [&] (ClipPtr c, std::string) { loaded = c != nullptr; });
    for (int i = 0; i < 400 && ! loaded; ++i) { e.process (ch, 2, 128); std::this_thread::sleep_for (std::chrono::milliseconds (1)); }
    CHECK (loaded);
    CHECK (sv::rt::violations().allocations == 0);
    CHECK (sv::rt::violations().frees == 0);
    if (sv::rt::blockingInstrumented()) { CHECK (sv::rt::violations().locks == 0); CHECK (sv::rt::violations().io == 0); }
    e.stop();
    for (int i = 0; i < 10; ++i) e.process (ch, 2, 128);
    CHECK_FALSE (e.isPlaying());
    e.collectGarbage();
}

TEST_CASE ("Resampling 44.1 -> 48 kHz keeps a 1 kHz sine within -100 dB of the analytic signal", "[engine][dsp]")
{
    const auto in = sine (1000, 0.5, 1.0, 44100);
    const auto out = sv::engine::resampleInterleaved (in, 1, 44100, 48000);
    REQUIRE (out.size() >= 47990);
    // Least-squares fit of a 1 kHz sine at 48 kHz over the middle (away from edge transients);
    // the residual is everything the resampler added.
    double ss = 0, cc = 0, sc = 0, ys = 0, yc = 0;
    const std::size_t a = 4800, b = 43200;
    for (std::size_t n = a; n < b; ++n)
    {
        const double s = std::sin (2 * pi * 1000 * (double) n / 48000), c = std::cos (2 * pi * 1000 * (double) n / 48000);
        ss += s * s; cc += c * c; sc += s * c; ys += out[n] * s; yc += out[n] * c;
    }
    const double det = ss * cc - sc * sc;
    const double A = (ys * cc - yc * sc) / det, B = (yc * ss - ys * sc) / det;
    double err = 0, sig = 0;
    for (std::size_t n = a; n < b; ++n)
    {
        const double fit = A * std::sin (2 * pi * 1000 * (double) n / 48000) + B * std::cos (2 * pi * 1000 * (double) n / 48000);
        err += (out[n] - fit) * (out[n] - fit); sig += fit * fit;
    }
    const double snrDb = 10 * std::log10 (sig / err);
    INFO ("residual " << -snrDb << " dB re signal");
    CHECK (snrDb > 100.0);
    CHECK_THAT (std::sqrt (A * A + B * B), Catch::Matchers::WithinAbs (0.5, 1e-4));
}

TEST_CASE ("Clip loader decodes, converts and caches", "[engine]")
{
    TempDir t;
    writeWav (t.path / "a.wav", sine (440, 0.5, 0.5, 44100), 44100, 1);
    std::mutex m; std::condition_variable cv; ClipPtr got; bool ready = false;   // before the loader: it outlives its callbacks
    sv::engine::ClipLoader loader;
    loader.request (7, t.path / "a.wav", 48000, [&] (ClipPtr c, std::string) { std::lock_guard<std::mutex> l (m); got = c; ready = true; cv.notify_one(); });
    std::unique_lock<std::mutex> l (m);
    cv.wait_for (l, std::chrono::seconds (10), [&] { return ready; });
    REQUIRE (got);
    CHECK (got->sampleRate == 48000);
    CHECK (std::abs (got->frames() - 24000) <= 1);
    // The callback means "playable"; the clip is cached once it has loaded completely (SV-R18).
    for (int i = 0; i < 1000 && loader.cached (7, 48000) != got; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
    CHECK (loader.cached (7, 48000) == got);
    CHECK (got->available() == got->frames());
}

TEST_CASE ("Long clips start playing before they finish loading, and match a whole-file conversion (SV-R18)", "[engine]")
{
    TempDir t;
    const auto x = sine (220, 0.5, 30.0, 44100);
    writeWav (t.path / "long.wav", x, 44100, 1);
    std::mutex m; std::condition_variable cv; ClipPtr got; std::int64_t availableAtCallback = -1; bool ready = false;   // before the loader
    sv::engine::ClipLoader loader;
    loader.request (9, t.path / "long.wav", 48000, [&] (ClipPtr c, std::string)
    {
        std::lock_guard<std::mutex> l (m);
        got = c; availableAtCallback = c ? c->available() : -1; ready = true; cv.notify_one();
    });
    { std::unique_lock<std::mutex> l (m); cv.wait_for (l, std::chrono::seconds (20), [&] { return ready; }); }
    REQUIRE (got);
    CHECK (got->timing.progressive);
    CHECK (availableAtCallback < got->frames());                 // handed over while still loading
    for (int i = 0; i < 5000 && got->available() < got->frames(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
    REQUIRE (got->available() == got->frames());
    // Converting block by block while playing gives exactly what converting the whole decoded file
    // at once gives (the test file is 16-bit, so both are compared with the decoded file).
    std::string err;
    const auto decoded = sv::audio::decodeFile (t.path / "long.wav", &err);
    REQUIRE (decoded);
    const auto whole = sv::engine::resampleInterleaved (decoded->samples, 1, 44100, 48000);
    REQUIRE (std::abs ((std::int64_t) whole.size() - got->frames()) <= 1);
    double worst = 0;
    for (std::size_t i = 0; i < std::min (whole.size(), (std::size_t) got->frames()); ++i)
        worst = std::max (worst, (double) std::abs (whole[i] - got->samples[i]));
    INFO ("largest difference " << worst);
    CHECK (worst < 1e-6);
}

TEST_CASE ("A newer request abandons the current load (SV-R18)", "[engine]")
{
    TempDir t;
    writeWav (t.path / "long.wav", sine (110, 0.5, 120.0, 44100), 44100, 2);
    writeWav (t.path / "short.wav", sine (440, 0.5, 0.2, 44100), 44100, 1);
    std::mutex m; std::condition_variable cv; ClipPtr longClip, shortClip;   // before the loader: it outlives its callbacks
    const auto t0 = std::chrono::steady_clock::now();
    double shortMs = -1;
    sv::engine::ClipLoader loader;
    loader.request (1, t.path / "long.wav", 48000, [&] (ClipPtr c, std::string) { std::lock_guard<std::mutex> l (m); longClip = c; cv.notify_all(); });
    { std::unique_lock<std::mutex> l (m); cv.wait_for (l, std::chrono::seconds (20), [&] { return longClip != nullptr; }); }
    REQUIRE (longClip);                                            // the long file started playing ...
    loader.request (2, t.path / "short.wav", 48000, [&] (ClipPtr c, std::string)
    {
        std::lock_guard<std::mutex> l (m); shortClip = c;
        shortMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count(); cv.notify_all();
    });
    { std::unique_lock<std::mutex> l (m); cv.wait_for (l, std::chrono::seconds (20), [&] { return shortClip != nullptr; }); }
    REQUIRE (shortClip);
    // ... and was cut off at what had loaded, instead of decoding all 120 s first.
    for (int i = 0; i < 500 && longClip->readyFrames.load() >= 0; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
    CHECK (longClip->frames() < 120 * 48000);
    CHECK (longClip->available() == longClip->frames());
    INFO ("short clip ready " << shortMs << " ms after the first request");
    CHECK (loader.cached (1, 48000) == nullptr);                  // an abandoned load is never cached
}

TEST_CASE ("The engine holds a clip that is still loading, then continues without allocating (SV-R18)", "[engine][rt]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 64);
    auto c = std::make_shared<sv::engine::AudioClip>();
    c->sampleId = 5; c->sampleRate = 48000; c->channels = 1;
    c->samples.assign (4096, 0.5f);
    c->readyFrames.store (100);
    e.play (c, false);
    std::vector<float> l (64), r (64);
    float* ch[2] = { l.data(), r.data() };
    sv::rt::resetViolations();
    e.process (ch, 2, 64);
    e.process (ch, 2, 64);                     // reaches frame 100 and waits there
    std::fill (l.begin(), l.end(), 0.0f);
    e.process (ch, 2, 64);
    CHECK (l[10] == 0.0f);                    // silence while waiting
    CHECK (e.isPlaying());
    c->readyFrames.store (-1);                 // the rest has loaded
    e.process (ch, 2, 64);
    CHECK (l[10] != 0.0f);
    CHECK (sv::rt::violations().allocations == 0);
    CHECK (sv::rt::violations().frees == 0);
    e.stop();
    for (int i = 0; i < 4; ++i) e.process (ch, 2, 64);
    e.collectGarbage();
}

TEST_CASE ("Progressive-playback underruns fade down, hold, and fade up without a click (round 4, Q4)", "[engine][rt]")
{
    const double rate = 48000;
    sv::engine::AuditionEngine e;
    e.prepare (rate, 64);
    auto c = std::make_shared<sv::engine::AudioClip>();
    c->sampleId = 9; c->sampleRate = (int) rate; c->channels = 1;
    c->samples.resize (48000);
    for (std::size_t i = 0; i < c->samples.size(); ++i) c->samples[i] = (float) (0.5 * std::sin (2 * svtest::pi * 1000 * (double) i / rate));
    const float maxStep = (float) (0.5 * 2 * svtest::pi * 1000 / rate) * 1.05f;     // the sine's own steepest step
    c->readyFrames.store (2000);
    e.play (c, false);
    std::vector<float> l (64), r (64), all;
    float* ch[2] = { l.data(), r.data() };
    auto run = [&] (int blocks) { for (int b = 0; b < blocks; ++b) { e.process (ch, 2, 64); all.insert (all.end(), l.begin(), l.end()); } };
    sv::rt::resetViolations();

    run (40);                                        // 2,560 frames requested, 2,000 ready: fades down, then holds
    CHECK (e.underruns() == 1);
    CHECK (e.lowWatermarkEvents() == 1);
    for (std::size_t i = 1; i < all.size(); ++i) { INFO ("frame " << i); REQUIRE (std::abs (all[i] - all[i - 1]) <= maxStep); }
    const auto held = all.size();
    CHECK (std::abs (all[1998]) < 0.01f);            // the fade reached zero where the ready audio ends
    CHECK (all[2100] == 0.0f);                       // silence while held
    CHECK (e.isPlaying());

    c->readyFrames.store (2000 + 500);               // some audio arrives, but less than 20 ms ahead: still held
    run (4);
    for (std::size_t i = held; i < all.size(); ++i) CHECK (all[i] == 0.0f);
    CHECK (e.underruns() == 1);

    c->readyFrames.store (2000 + 4000);              // enough buffered: fades up from the held position
    const auto resume = all.size();
    run (10);
    for (std::size_t i = resume + 1; i < all.size(); ++i) { INFO ("frame " << i); REQUIRE (std::abs (all[i] - all[i - 1]) <= maxStep); }
    // Continuity: once fully up, the output is the source continuing from frame 2000.
    const std::size_t steady = resume + 3 * 64;
    CHECK (std::abs (all[steady] - c->samples[2000 + (steady - resume)]) < 1e-4f);

    // Audio arriving during a fade-down: it fades back up without going silent.
    auto d = std::make_shared<sv::engine::AudioClip>();
    d->sampleId = 10; d->sampleRate = (int) rate; d->channels = 1;
    d->samples = c->samples;
    d->readyFrames.store (200);
    e.play (d, false);
    const auto under0 = e.underruns(), low0 = e.lowWatermarkEvents();
    e.process (ch, 2, 64);                           // into the fade-down (144-frame ramp, 200 ready)
    d->readyFrames.store (-1);                       // the whole clip is now loaded
    e.process (ch, 2, 64);
    e.process (ch, 2, 64);
    CHECK (e.lowWatermarkEvents() == low0 + 1);
    CHECK (e.underruns() == under0);                 // never went silent

    CHECK (sv::rt::violations().allocations == 0);
    CHECK (sv::rt::violations().frees == 0);
    CHECK (sv::rt::violations().locks == 0);
    CHECK (sv::rt::violations().blocking == 0);
    CHECK (sv::rt::violations().io == 0);
    e.stop();
    for (int i = 0; i < 4; ++i) e.process (ch, 2, 64);
    e.collectGarbage();
}

TEST_CASE ("Audition loading across formats, rapid navigation, cold and warm cache (SV-R18, round 4)", "[engine][formats]")
{
    TempDir t;
    const auto enc = sourceDir() / "tests" / "fixtures" / "encoded";
    std::vector<fs::path> files { enc / "tone440.aiff", enc / "tone440.flac", enc / "tone440.mp3", enc / "tone440.ogg" };
    writeWav (t.path / "tone.wav", sine (440, 0.5, 0.5, 44100), 44100, 1);
    writeWav (t.path / "track.wav", sine (110, 0.4, 240.0, 22050), 22050, 2);           // a 4-minute track
    files.push_back (t.path / "tone.wav");
    std::mutex m; std::condition_variable cv;   // before the loader: they outlive its callbacks
    std::map<std::int64_t, ClipPtr> got;
    sv::engine::ClipLoader loader;
    auto request = [&] (std::int64_t id, const fs::path& f)
    {
        loader.request (id, f, 48000, [&, id] (ClipPtr c, std::string) { std::lock_guard<std::mutex> l (m); got[id] = c; cv.notify_all(); });
    };
    auto wait = [&] (std::int64_t id)
    {
        std::unique_lock<std::mutex> l (m);
        cv.wait_for (l, std::chrono::seconds (30), [&] { return got.count (id) > 0; });
        return got.count (id) ? got[id] : nullptr;
    };
    // Cold: every format becomes playable, at the device rate, with a non-trivial signal.
    std::int64_t id = 100;
    for (const auto& f : files)
    {
        INFO (f.filename().string());
        request (++id, f);
        const auto c = wait (id);
        REQUIRE (c);
        CHECK (c->sampleRate == 48000);
        CHECK (c->available() > 0);
        for (int i = 0; i < 2000 && loader.cached (id, 48000) != c; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
        float peak = 0; for (std::int64_t i = 0; i < c->available() * c->channels; ++i) peak = std::max (peak, std::abs (c->samples[(std::size_t) i]));
        CHECK (peak > 0.1f);
    }
    // Warm: the same files come from the cache.
    for (std::int64_t k = 101; k <= id; ++k) CHECK (loader.cached (k, 48000) != nullptr);
    // A long track: playable before it is fully loaded, and not cached while loading.
    request (500, t.path / "track.wav");
    const auto track = wait (500);
    REQUIRE (track);
    CHECK (track->timing.progressive);
    // Rapid keyboard navigation: twenty requests in quick succession; the last one wins and arrives.
    for (int k = 0; k < 20; ++k) request (600 + k, files[(std::size_t) k % files.size()]);
    const auto last = wait (619);
    CHECK (last != nullptr);
}

// ---- SV-R18 round 5: long MP3s load progressively -------------------------------------------------
namespace {
/** The fixture's frames after its ID3 tag and LAME "Info" frame, so a long stream can be built by
    repeating them (constant 128 kbit/s, MPEG-1 layer III, 44.1 kHz). */
struct Mp3Parts { std::string head, body; };
Mp3Parts mp3Parts()
{
    std::ifstream in (sourceDir() / "tests" / "fixtures" / "encoded" / "tone440.mp3", std::ios::binary);
    std::string b ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    const std::size_t id3 = 20;
    auto frameLen = [&] (std::size_t at) { const int pad = ((unsigned char) b[at + 2] >> 1) & 1; return (std::size_t) (144 * 128000 / 44100 + pad); };
    const std::size_t afterInfo = id3 + frameLen (id3);
    return { b.substr (0, afterInfo), b.substr (afterInfo) };
}
std::int64_t decodedFrames (const fs::path& p)
{
    std::string err;
    auto d = sv::audio::decodeFile (p, &err);
    REQUIRE (d);
    return (std::int64_t) d->samples.size() / std::max (1, d->info.channels);
}
std::int64_t boundOf (const std::string& bytes)
{
    return sv::audio::mpegFramesUpperBound ((const std::uint8_t*) bytes.data(), std::min<std::size_t> (bytes.size(), 256 * 1024), bytes.size());
}
} // namespace

TEST_CASE ("MP3 length bounds never fall short of the decoded audio (SV-R18)", "[engine][mp3]")
{
    TempDir t;
    const auto parts = mp3Parts();
    // As the encoder wrote it: the Info frame's count.
    {
        const auto file = sourceDir() / "tests" / "fixtures" / "encoded" / "tone440.mp3";
        std::ifstream in (file, std::ios::binary);
        std::string b ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
        const auto actual = decodedFrames (file);
        const auto bound = boundOf (b);
        INFO ("decoded " << actual << ", bound " << bound);
        CHECK (bound >= actual);
        CHECK (bound <= actual + 3 * 1152);
    }
    // Joined streams (the Info frame describes only the first part): scaled by the data size.
    {
        std::string joined = parts.head;
        for (int i = 0; i < 300; ++i) joined += parts.body;
        std::ofstream (t.path / "joined.mp3", std::ios::binary) << joined;
        const auto actual = decodedFrames (t.path / "joined.mp3");
        const auto bound = boundOf (joined);
        INFO ("decoded " << actual << ", bound " << bound);
        CHECK (bound >= actual);           // dr_mp3 itself stops at the Info frame's count; the bound stays above it
    }
    // Constant bit rate without any tag: from the first frame's size.
    {
        std::string plain;
        for (int i = 0; i < 300; ++i) plain += parts.body;
        std::ofstream (t.path / "plain.mp3", std::ios::binary) << plain;
        const auto actual = decodedFrames (t.path / "plain.mp3");
        const auto bound = boundOf (plain);
        INFO ("decoded " << actual << ", bound " << bound);
        CHECK (bound >= actual);
        CHECK (bound <= actual + actual / 100 + 4 * 1152);   // frames counted at their unpadded size: slightly over
    }
    // Variable bit rate without a tag (frame headers only): the lowest bit rate gives a safe bound.
    {
        std::string vbr;
        const unsigned char rates[] = { 0x90, 0xB0, 0x50, 0xE0 };       // 128, 192, 64, 320 kbit/s
        const int kbps[] = { 128, 192, 64, 320 };
        std::int64_t frames = 0;
        for (int i = 0; i < 400; ++i, ++frames)
        {
            const int k = i % 4;
            std::string f (144 * kbps[k] * 1000 / 44100, '\0');
            f[0] = (char) 0xFF; f[1] = (char) 0xFB; f[2] = (char) rates[k]; f[3] = (char) 0x44;
            vbr += f;
        }
        const auto bound = boundOf (vbr);
        CHECK (bound >= frames * 1152);
    }
    // Not MPEG audio at all.
    const std::string junk (4096, 'x');
    CHECK (boundOf (junk) == -1);
}

TEST_CASE ("A long MP3 starts playing before it finishes decoding, and ends where its audio ends (SV-R18)", "[engine][mp3]")
{
    TempDir t;
    const auto parts = mp3Parts();
    std::string stream;
    for (int i = 0; i < 1200; ++i) stream += parts.body;               // about 13 minutes, no tag: the length is unknown until decoded
    std::ofstream (t.path / "track.mp3", std::ios::binary) << stream;
    std::mutex m; std::condition_variable cv; ClipPtr got; std::int64_t availableAtCallback = -1; bool ready = false;   // before the loader
    sv::engine::ClipLoader loader;
    loader.request (11, t.path / "track.mp3", 48000, [&] (ClipPtr c, std::string)
    {
        std::lock_guard<std::mutex> l (m);
        got = c; availableAtCallback = c ? c->available() : -1; ready = true; cv.notify_one();
    });
    { std::unique_lock<std::mutex> l (m); cv.wait_for (l, std::chrono::seconds (30), [&] { return ready; }); }
    REQUIRE (got);
    CHECK (got->timing.progressive);                                     // it used to decode everything first
    CHECK (got->timing.lengthFromBound);
    CHECK (availableAtCallback < got->capacityFrames());
    for (int i = 0; i < 15000 && got->readyFrames.load() >= 0; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
    REQUIRE (got->readyFrames.load() < 0);
    const double firstMs = (double) (got->timing.firstReadyNs - got->timing.startedNs) / 1e6;
    const double allMs = (double) (got->timing.completedNs.load() - got->timing.startedNs) / 1e6;
    INFO ("playable after " << firstMs << " ms, fully loaded after " << allMs << " ms");
    // Round 5: zero-filling the whole buffer before the first block took 5 to 11 % of the full load
    // (104-126 ms in the sandbox, 214 ms on a hosted Mac); without it, about 0.1 %.
    CHECK (firstMs < allMs / 25);
    // Audition plays the first 10 minutes; with the 1.088 ratio that is 10 minutes at 48 kHz.
    const auto decoded = std::min<std::int64_t> (decodedFrames (t.path / "track.mp3"), (std::int64_t) (sv::engine::ClipLoader::maxAuditionSeconds * 44100));
    const auto expected = (std::int64_t) std::ceil ((double) decoded * 48000.0 / 44100.0);
    INFO ("clip " << got->frames() << " frames, expected " << expected << ", capacity " << got->capacityFrames());
    CHECK (std::abs (got->frames() - expected) <= 2);
    CHECK (got->available() == got->frames());
}

// ---- Round 6: audition loading under stress (SV-R18) ------------------------------------------------
namespace {
struct LoaderHooks
{
    LoaderHooks (bool poison, int delayMicros)
    {
        sv::engine::ClipLoader::poisonUnwrittenForTests = poison;
        sv::engine::ClipLoader::readDelayMicrosForTests = delayMicros;
    }
    ~LoaderHooks()
    {
        sv::engine::ClipLoader::poisonUnwrittenForTests = false;
        sv::engine::ClipLoader::readDelayMicrosForTests = 0;
    }
};

ClipPtr requestAndWait (sv::engine::ClipLoader& loader, std::int64_t id, const fs::path& file, double rate)
{
    std::mutex m; std::condition_variable cv; ClipPtr got; bool ready = false;
    loader.request (id, file, rate, [&] (ClipPtr c, std::string)
    { std::lock_guard<std::mutex> l (m); got = c; ready = true; cv.notify_one(); });
    std::unique_lock<std::mutex> l (m);
    cv.wait_for (l, std::chrono::seconds (30), [&] { return ready; });
    return got;
}
} // namespace

TEST_CASE ("Unwritten frames never reach the output, on slow storage with underruns and recovery (SV-R18, round 6)", "[engine][rt][stress]")
{
    // Every new buffer is filled with NaN before loading (test hook), so a frame read beyond what
    // the loader has published would show as NaN in the output. Storage is slowed so that loading is
    // slower than real time: playback catches up, fades down, holds and resumes.
    LoaderHooks hooks (true, 0);         // the delay per block is set per device rate below
    TempDir t;
    const double sourceRate = 44100;
    writeWav (t.path / "long.wav", sine (440, 0.5, 20.0, (int) sourceRate), (int) sourceRate, 1);
    for (const double deviceRate : { 44100.0, 48000.0 })
    {
        DYNAMIC_SECTION ("device at " << deviceRate << " Hz")
        {
            sv::engine::ClipLoader::readDelayMicrosForTests = deviceRate == 44100.0 ? 600'000 : 150'000;   // slower than real time at 44.1 kHz
            sv::engine::ClipLoader loader;
            sv::engine::AuditionEngine e;
            e.prepare (deviceRate, 512);
            const auto clip = requestAndWait (loader, 1, t.path / "long.wav", deviceRate);
            REQUIRE (clip);
            REQUIRE (clip->available() < clip->frames());                         // still loading
            e.play (clip, false);
            std::vector<float> l (512), r (512);
            float* ch[2] = { l.data(), r.data() };
            std::int64_t nanFrames = 0, blocks = 0;
            float peak = 0;
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds (3);
            auto next = std::chrono::steady_clock::now();
            while (std::chrono::steady_clock::now() < until)
            {
                e.process (ch, 2, 512);
                ++blocks;
                for (int i = 0; i < 512; ++i)
                {
                    if (! std::isfinite (l[(std::size_t) i]) || ! std::isfinite (r[(std::size_t) i])) ++nanFrames;
                    peak = std::max (peak, std::abs (l[(std::size_t) i]));
                }
                next += std::chrono::microseconds ((int) (512.0 / deviceRate * 1e6));
                std::this_thread::sleep_until (next);
                e.collectGarbage();
            }
            INFO ("blocks " << blocks << ", underruns " << e.underruns() << ", ready " << clip->available() << " of " << clip->frames());
            CHECK (nanFrames == 0);
            CHECK (peak > 0.4f);                                                  // it played
            CHECK (peak <= 0.51f);
            if (deviceRate == 44100.0) CHECK (e.underruns() >= 1);               // caught up with the loader at least once
            e.stop();
        }
    }
}

TEST_CASE ("Repeated cancellation and loading, every source rate, and shutdown during a load (SV-R18, round 6)", "[engine][stress]")
{
    TempDir t;
    writeWav (t.path / "a.wav", sine (220, 0.5, 40.0, 44100), 44100, 1);
    writeWav (t.path / "b.wav", sine (330, 0.5, 40.0, 48000), 48000, 2);   // interleaved: 20 s of stereo

    SECTION ("rapid alternation: 60 requests, each abandoning the last")
    {
        std::atomic<int> callbacks { 0 };   // before the loader: it outlives its callbacks
        sv::engine::ClipLoader loader;
        for (int i = 0; i < 60; ++i)
        {
            loader.request (i % 2 ? 2 : 1, t.path / (i % 2 ? "b.wav" : "a.wav"), 48000, [&] (ClipPtr, std::string) { ++callbacks; });
            std::this_thread::sleep_for (std::chrono::microseconds (500 * (i % 5)));
        }
        const auto last = requestAndWait (loader, 2, t.path / "b.wav", 48000);
        REQUIRE (last);
        CHECK (last->sampleId == 2);
        CHECK (last->channels == 2);
        for (int i = 0; i < 5000 && last->available() < last->frames(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
        CHECK (last->available() == last->frames());
        CHECK (std::abs (last->frames() - 20 * 48000) <= 2);
    }

    SECTION ("every common source rate converts to the device rate with the right length and pitch")
    {
        sv::engine::ClipLoader loader;
        for (const int rate : { 8000, 11025, 22050, 32000, 44100, 48000, 88200, 96000, 192000 })
        {
            writeWav (t.path / ("r" + std::to_string (rate) + ".wav"), sine (1000, 0.5, 1.0, rate), rate, 1);
            const auto c = requestAndWait (loader, rate, t.path / ("r" + std::to_string (rate) + ".wav"), 44100);
            REQUIRE (c);
            for (int i = 0; i < 2000 && c->available() < c->frames(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (1));
            INFO ("source rate " << rate);
            CHECK (std::abs (c->frames() - 44100) <= 2);
            int crossings = 0;
            for (std::int64_t i = 2000; i < c->frames() - 2000; ++i)
                if ((c->samples[(std::size_t) i - 1] < 0) != (c->samples[(std::size_t) i] < 0)) ++crossings;
            const double hz = crossings / 2.0 / ((double) (c->frames() - 4000) / 44100.0);
            CHECK (std::abs (hz - 1000.0) < 10.0);
        }
    }

    SECTION ("destroying the loader while it decodes a long file returns promptly")
    {
        LoaderHooks slow (false, 20'000);
        const auto t0 = std::chrono::steady_clock::now();
        {
            sv::engine::ClipLoader loader;
            loader.request (1, t.path / "a.wav", 48000, [] (ClipPtr, std::string) {});
            std::this_thread::sleep_for (std::chrono::milliseconds (60));
        }
        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        INFO ("loader destroyed after " << ms << " ms");
        CHECK (ms < 2000.0);
    }
}

// ---------------------------------------------------------------------------------------------------
// Note voices: the sample editor's keyboard (P-11; GUI-DEVIATIONS K-1 polyphony, K-2 velocity). The
// expected output is computed here from the clips' own samples and the stated curve, independently of
// the engine's mixing code.

static ClipPtr makeStereoClip (std::int64_t id, const std::vector<float>& l, const std::vector<float>& r, double rate)
{
    auto c = std::make_shared<AudioClip>();
    c->sampleId = id; c->sampleRate = rate; c->channels = 2;
    c->samples.resize (l.size() * 2);
    for (std::size_t i = 0; i < l.size(); ++i) { c->samples[2 * i] = l[i]; c->samples[2 * i + 1] = r[i]; }
    return c;
}

/** Frame i of channel ch of a clip (a mono clip feeds both outputs), 0 past its end. */
static double clipAt (const AudioClip& c, std::int64_t i, int ch)
{
    if (i < 0 || i >= c.frames()) return 0;
    return c.samples[(std::size_t) (i * c.channels + (c.channels > 1 ? ch : 0))];
}

TEST_CASE ("Note velocity curve: square law, gain = (v / 127)^2 (K-2, provisional)", "[engine][notes]")
{
    using E = sv::engine::AuditionEngine;
    CHECK (E::velocityGain (127) == 1.0f);
    CHECK (E::velocityGain (0) == 0.0f);
    CHECK (E::velocityGain (-3) == 0.0f);
    CHECK (E::velocityGain (200) == 1.0f);
    float previous = 0;
    for (int v = 1; v <= 127; ++v)
    {
        const double expected = ((double) v / 127.0) * ((double) v / 127.0);
        INFO ("velocity " << v);
        CHECK (std::abs ((double) E::velocityGain (v) - expected) <= 1e-7);
        CHECK (E::velocityGain (v) > previous);   // strictly increasing
        previous = E::velocityGain (v);
    }
    // the levels the header states, in dB
    CHECK_THAT (20 * std::log10 ((double) E::velocityGain (100)), Catch::Matchers::WithinAbs (-4.15, 0.01));
    CHECK_THAT (20 * std::log10 ((double) E::velocityGain (64)), Catch::Matchers::WithinAbs (-11.91, 0.01));
    CHECK_THAT (20 * std::log10 ((double) E::velocityGain (1)), Catch::Matchers::WithinAbs (-84.15, 0.01));
}

TEST_CASE ("Note voices: a chord sounds as the sum of its clips, each at its velocity's gain (K-1, K-2)", "[engine][notes]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    using E = sv::engine::AuditionEngine;
    // three notes as the keyboard makes them: a stereo clip whose channels differ, two mono clips; lengths differ
    const auto a = makeStereoClip (1, sine (220, 0.5, 0.25, 48000), sine (330, 0.25, 0.25, 48000), 48000);
    const auto b = makeClip (2, sine (277.18, 0.6, 0.2, 48000), 48000);
    const auto c = makeClip (3, sine (329.63, 0.7, 0.1, 48000), 48000);
    const int va = 127, vb = 100, vc = 50;
    REQUIRE (e.noteOn (60, a, E::velocityGain (va)));
    REQUIRE (e.noteOn (64, b, E::velocityGain (vb)));
    REQUIRE (e.noteOn (67, c, E::velocityGain (vc)));
    const auto first = render (e, 256);
    CHECK (e.notesSounding() == 3);
    CHECK (e.noteSounding (60));
    CHECK (e.noteSounding (64));
    CHECK (e.noteSounding (67));
    CHECK_FALSE (e.noteSounding (62));
    CHECK (e.noteGain (64) == E::velocityGain (vb));
    CHECK (e.noteGain (67) == E::velocityGain (vc));
    CHECK_FALSE (e.isPlaying());                 // the single sound's state is not the keyboard's
    auto out = first;
    const auto rest = render (e, 14000 - 256);
    out.l.insert (out.l.end(), rest.l.begin(), rest.l.end());
    out.r.insert (out.r.end(), rest.r.begin(), rest.r.end());
    double worst = 0;
    for (std::int64_t i = 0; i < 14000; ++i)
        for (int ch = 0; ch < 2; ++ch)
        {
            const double expected = clipAt (*a, i, ch) * E::velocityGain (va) + clipAt (*b, i, ch) * E::velocityGain (vb)
                                    + clipAt (*c, i, ch) * E::velocityGain (vc);
            const double got = ch == 0 ? out.l[(std::size_t) i] : out.r[(std::size_t) i];
            worst = std::max (worst, std::abs (got - expected));
        }
    INFO ("largest difference from the analytic sum over 14,000 frames, both channels: " << worst);
    CHECK (worst <= 1e-6);
    // one-shot clips end on their own: c after 4,800 frames, b after 9,600, a after 12,000
    CHECK (e.notesSounding() == 0);
    CHECK (e.notesStarted() == 3);
    CHECK (e.notesStolen() == 0);
    CHECK (e.notesCut() == 0);
    e.collectGarbage();
    CHECK (a.use_count() == 1);                  // the engine's references came back and were dropped off the audio thread
    CHECK (b.use_count() == 1);
    CHECK (c.use_count() == 1);
}

TEST_CASE ("Note voices: each velocity scales its note by the curve, sample for sample", "[engine][notes]")
{
    using E = sv::engine::AuditionEngine;
    const auto tone = sine (440, 0.9, 0.05, 48000);
    for (int v : { 1, 32, 64, 96, 100, 127 })
    {
        sv::engine::AuditionEngine e;
        e.prepare (48000, 256);
        REQUIRE (e.noteOn (60, makeClip (1, tone, 48000), E::velocityGain (v)));
        const auto out = render (e, 2400);
        double worst = 0;
        for (std::size_t i = 0; i < tone.size(); ++i)
            worst = std::max (worst, std::abs ((double) out.l[i] - (double) tone[i] * (double) E::velocityGain (v)));
        INFO ("velocity " << v << ": largest difference " << worst);
        CHECK (worst <= 1e-7);
        e.collectGarbage();
    }
}

TEST_CASE ("Note voices: a released note fades over 5 ms to exact silence while the others play on", "[engine][notes]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    using E = sv::engine::AuditionEngine;
    CHECK (E::noteFadeMs == 5.0);
    const auto held = makeClip (1, std::vector<float> (48000, 0.5f), 48000);       // constant: a step would show at once
    const auto other = makeClip (2, sine (200, 0.25, 1.0, 48000), 48000);
    REQUIRE (e.noteOn (60, held, 1.0f));
    REQUIRE (e.noteOn (64, other, 1.0f));
    render (e, 512);
    e.noteOff (60);
    const auto out = render (e, 1024);
    // the released note's part: the output less the other note, which plays on untouched
    std::vector<float> part (out.l.size());
    for (std::size_t i = 0; i < part.size(); ++i) part[i] = (float) (out.l[i] - clipAt (*other, (std::int64_t) i + 512, 0));
    CHECK_THAT (part[0], Catch::Matchers::WithinAbs (0.5, 1e-3));      // the fade starts from the note's level
    CHECK (maxStep (part) <= 0.5 * (1.5707963 / 240) + 1e-5);           // a smooth ramp, no step (240 frames = 5 ms)
    for (std::size_t i = 241; i < part.size(); ++i) REQUIRE (std::abs (part[i]) <= 1e-7);
    for (std::size_t i = 241; i < out.l.size(); ++i) REQUIRE (out.l[i] == (float) clipAt (*other, (std::int64_t) i + 512, 0));
    CHECK_FALSE (e.noteSounding (60));
    CHECK (e.noteSounding (64));
    CHECK (e.notesSounding() == 1);
    e.noteOff (64);
    const auto end = render (e, 512);
    for (std::size_t i = 241; i < end.l.size(); ++i) { REQUIRE (end.l[i] == 0.0f); REQUIRE (end.r[i] == 0.0f); }
    CHECK (e.notesSounding() == 0);
    e.collectGarbage();
    CHECK (held.use_count() == 1);
    CHECK (other.use_count() == 1);
}

TEST_CASE ("Note voices: a retriggered key and a stolen voice fade out without a click; the oldest is stolen", "[engine][notes]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 128);
    using E = sv::engine::AuditionEngine;
    REQUIRE (E::maxNotes == 16);
    REQUIRE (E::noteSlots == 32);
    // the oldest note is a constant 0.5 (cutting it would step by 0.5); the others are sines from zero
    const auto oldest = makeClip (100, std::vector<float> (48000, 0.5f), 48000);
    std::vector<ClipPtr> sines;
    for (int k = 0; k < E::maxNotes; ++k) sines.push_back (makeClip (k + 1, sine (150 + 10 * k, 0.02, 1.0, 48000), 48000));
    REQUIRE (e.noteOn (0, oldest, 1.0f));
    render (e, 128);
    for (int k = 1; k < E::maxNotes; ++k) REQUIRE (e.noteOn (k, sines[(std::size_t) k - 1], 1.0f));   // 16 held
    render (e, 256);
    CHECK (e.notesSounding() == 16);
    const auto before = render (e, 128);
    REQUIRE (e.noteOn (16, sines[15], 1.0f));                  // the 17th: steals note 0, the oldest
    auto out = render (e, 128);
    CHECK (e.notesStolen() == 1);
    CHECK (e.notesCut() == 0);
    CHECK (e.notesSounding() == 17);                           // the stolen voice still fading in its own slot
    CHECK_FALSE (e.noteSounding (0));
    CHECK (e.noteSounding (16));
    const auto more = render (e, 512);
    CHECK (e.notesSounding() == 16);
    std::vector<float> all (before.l);
    all.insert (all.end(), out.l.begin(), out.l.end());
    all.insert (all.end(), more.l.begin(), more.l.end());
    // the largest natural step of the 16 sines plus the fade's: a hard cut would step by 0.5
    double bound = 0.5 * (1.5707963 / 240);
    for (int k = 0; k < E::maxNotes; ++k) bound += 0.02 * 2 * pi * (150 + 10 * k) / 48000;
    INFO ("largest step " << maxStep (all) << ", bound " << bound);
    CHECK (maxStep (all) <= bound + 1e-6);
    // after the fade only the 16 sines remain: notes 1..15 started at frame 128, note 16 at frame 512
    double worst = 0;
    for (std::size_t i = 241; i < out.l.size() + more.l.size(); ++i)
    {
        const std::int64_t t = 512 + (std::int64_t) i;         // engine frame
        double expected = clipAt (*sines[15], t - 512, 0);
        for (int k = 1; k < E::maxNotes; ++k) expected += clipAt (*sines[(std::size_t) k - 1], t - 128, 0);
        const double got = i < out.l.size() ? out.l[i] : more.l[i - out.l.size()];
        worst = std::max (worst, std::abs (got - expected));
    }
    INFO ("after the steal: largest difference from the 16 sines " << worst);
    CHECK (worst <= 1e-6);

    // retriggering a held key: its voice fades out and the new one starts; nothing is stolen
    const auto retrigger = makeClip (200, std::vector<float> (48000, 0.25f), 48000);
    REQUIRE (e.noteOn (5, retrigger, 1.0f));
    render (e, 128);
    CHECK (e.notesStolen() == 1);
    CHECK (e.notesSounding() == 17);                           // key 5's old voice fading, its new one held
    CHECK (e.noteSounding (5));
    render (e, 256);
    CHECK (e.notesSounding() == 16);
    e.allNotesOff();
    render (e, 512);
    CHECK (e.notesSounding() == 0);
    CHECK (e.notesCut() == 0);
    e.collectGarbage();
    CHECK (oldest.use_count() == 1);
    CHECK (retrigger.use_count() == 1);
    for (const auto& s : sines) CHECK (s.use_count() == 1);
}

TEST_CASE ("Note voices: when every slot is fading, the quietest fading voice is cut and counted", "[engine][notes]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 128);
    using E = sv::engine::AuditionEngine;
    const auto clip = makeClip (1, sine (100, 0.1, 0.5, 48000), 48000);
    for (int k = 0; k < E::maxNotes; ++k) REQUIRE (e.noteOn (k, clip, 1.0f));
    render (e, 128);
    for (int k = 0; k < E::maxNotes; ++k) e.noteOff (k);          // 16 fading
    for (int k = 0; k < E::maxNotes; ++k) REQUIRE (e.noteOn (100 + k, clip, 1.0f));   // 16 held: all 32 slots busy
    REQUIRE (e.noteOn (200, clip, 1.0f));                         // steals the oldest held; no slot left: one cut
    render (e, 128);
    CHECK (e.notesStolen() == 1);
    CHECK (e.notesCut() == 1);
    CHECK (e.notesSounding() == E::noteSlots);
    CHECK (e.noteSounding (200));
    render (e, 512);
    CHECK (e.notesSounding() == E::maxNotes);
    e.allNotesOff();
    render (e, 512);
    e.collectGarbage();
    CHECK (clip.use_count() == 1);
}

TEST_CASE ("Note voices and the single sound are independent; incomplete clips are refused", "[engine][notes]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    const auto note = makeClip (1, std::vector<float> (48000, 0.25f), 48000);
    const auto single = makeClip (2, std::vector<float> (48000, 0.125f), 48000);
    REQUIRE (e.noteOn (60, note, 1.0f));
    e.play (single, false);
    auto out = render (e, 256);
    CHECK (out.l[100] == 0.375f);                          // both sound: their sum
    CHECK (e.isPlaying());
    CHECK (e.playingSampleId() == 2);
    e.stop();                                              // stops the single sound only
    out = render (e, 512);
    CHECK (out.l[400] == 0.25f);
    CHECK_FALSE (e.isPlaying());
    CHECK (e.noteSounding (60));
    e.play (single, false);                                // play() does not fade the notes
    out = render (e, 512);
    CHECK (out.l[400] == 0.375f);
    e.allNotesOff();                                       // releases the notes only
    out = render (e, 512);
    CHECK (out.l[400] == 0.125f);
    CHECK (e.isPlaying());
    CHECK (e.notesSounding() == 0);
    // the master volume applies to the notes too
    REQUIRE (e.noteOn (61, note, 1.0f));
    e.setVolume (0.5f);
    render (e, 256);
    out = render (e, 256);
    CHECK (out.l[100] == 0.1875f);
    e.allNotesOff();
    e.stop();
    render (e, 512);
    // refused: no clip, an empty clip, a clip still loading
    CHECK_FALSE (e.noteOn (62, nullptr, 1.0f));
    CHECK_FALSE (e.noteOn (62, makeClip (3, {}, 48000), 1.0f));
    auto loading = makeClip (4, std::vector<float> (4800, 0.1f), 48000);
    std::const_pointer_cast<AudioClip> (loading)->readyFrames.store (100);
    CHECK_FALSE (e.noteOn (62, loading, 1.0f));
    render (e, 256);
    CHECK (e.notesSounding() == 0);
    CHECK (e.notesStarted() == 2);
    // a note-off for a key that is not sounding does nothing
    e.noteOff (99);
    render (e, 256);
    e.collectGarbage();
    CHECK (note.use_count() == 1);
    CHECK (single.use_count() == 1);
    CHECK (loading.use_count() == 1);
}

TEST_CASE ("Note voices start, play, are stolen and are released with no allocation, free, lock or I/O on the audio thread (rule 3)", "[engine][rt][notes]")
{
    // First: the hooks are live in this binary (each kind is counted inside a real-time scope).
    sv::rt::resetViolations();
    {
        sv::rt::RealtimeScope rt;
        void* p = ::operator new (64);
        static void* volatile sink;
        sink = p;
        (void) sink;
        ::operator delete (p);
    }
    REQUIRE (sv::rt::violations().allocations.load() >= 1);
    REQUIRE (sv::rt::violations().frees.load() >= 1);
    if (sv::rt::blockingInstrumented())
    {
        std::mutex m;
        std::FILE* f = nullptr;
        {
            sv::rt::RealtimeScope rt;
            m.lock();
            m.unlock();
            f = std::fopen ("/dev/null", "rb");
        }
        if (f != nullptr) std::fclose (f);
        REQUIRE (sv::rt::violations().locks.load() >= 1);
        REQUIRE (sv::rt::violations().io.load() >= 1);
    }
    sv::rt::resetViolations();

    using E = sv::engine::AuditionEngine;
    E e;
    e.prepare (48000, 256);
    std::atomic<bool> stopAudio { false };
    std::atomic<int> blocks { 0 }, mostSounding { 0 };
    std::atomic<std::uint64_t> allocations { 0 }, frees { 0 }, locks { 0 }, blocking { 0 }, io { 0 };
    std::thread audio ([&]
    {
        std::vector<float> l (256), r (256);
        float* out[] = { l.data(), r.data() };
        sv::rt::resetViolations();
        while (! stopAudio.load())
        {
            {
                sv::rt::RealtimeScope scope;
                e.process (out, 2, 256);
            }
            mostSounding.store (std::max (mostSounding.load(), e.notesSounding()));
            blocks.fetch_add (1);
            std::this_thread::sleep_for (std::chrono::microseconds (500));
        }
        allocations = sv::rt::violations().allocations.load();
        frees = sv::rt::violations().frees.load();
        locks = sv::rt::violations().locks.load();
        blocking = sv::rt::violations().blocking.load();
        io = sv::rt::violations().io.load();
    });
    auto waitBlocks = [&] (int n)
    {
        const int until = blocks.load() + n;
        for (int i = 0; i < 20000 && blocks.load() < until; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (1));
    };
    // The message thread (this one) makes each note's clip and drops its own reference after noteOn, so the
    // engine holds the last one: if the audio thread ever released a voice's clip itself, that free would count.
    int accepted = 0, offered = 0;
    auto note = [&] (int key, double hz, int velocity)
    {
        ++offered;
        auto clip = makeClip (1000 + key, sine (hz, 0.2, 0.15, 48000), 48000);
        if (e.noteOn (key, std::move (clip), E::velocityGain (velocity), key % 3 == 0)) ++accepted;
    };
    waitBlocks (2);
    for (int round = 0; round < 6; ++round)
    {
        for (int k = 0; k < 4; ++k) note (60 + 4 * k, 220.0 * std::pow (2.0, k / 3.0), 40 + 20 * k);   // a four-note chord
        waitBlocks (3);
        note (64, 300, 90);                                           // a retriggered key
        for (int k = 0; k < 14; ++k) note (30 + k, 100.0 + 20 * k, 100);   // more than maxNotes: steals
        e.play (makeClip (5000 + round, sine (500, 0.1, 0.05, 48000), 48000), round % 2 == 0);   // the single sound alongside
        waitBlocks (3);
        e.collectGarbage();
        for (int k = 0; k < 4; ++k) e.noteOff (60 + 4 * k);           // released
        waitBlocks (2);
        e.stop();
        e.allNotesOff();
        waitBlocks (4);
        e.collectGarbage();
    }
    waitBlocks (4);
    stopAudio = true;
    audio.join();
    e.collectGarbage();
    INFO ("blocks " << blocks.load() << ", notes offered " << offered << ", started " << e.notesStarted() << ", stolen " << e.notesStolen()
          << ", cut " << e.notesCut() << ", most sounding at once " << mostSounding.load());
    std::printf ("note voices under the real-time hooks: %d audio blocks, %d notes offered, %llu started, %llu stolen, %llu cut, "
                 "at most %d sounding at once; on the audio thread: %llu allocations, %llu frees, %llu locks, %llu waits, %llu file I/O "
                 "(locks, waits and I/O intercepted: %s)\n",
                 blocks.load(), offered, (unsigned long long) e.notesStarted(), (unsigned long long) e.notesStolen(),
                 (unsigned long long) e.notesCut(), mostSounding.load(), (unsigned long long) allocations.load(),
                 (unsigned long long) frees.load(), (unsigned long long) locks.load(), (unsigned long long) blocking.load(),
                 (unsigned long long) io.load(), sv::rt::blockingInstrumented() ? "yes" : "no");
    CHECK (accepted == offered);
    CHECK (e.notesStarted() == (std::uint64_t) accepted);
    CHECK (e.notesStolen() >= 1);
    CHECK (mostSounding.load() >= 3);
    CHECK (e.notesSounding() == 0);
    CHECK (allocations.load() == 0);
    CHECK (frees.load() == 0);
    if (sv::rt::blockingInstrumented())
    {
        CHECK (locks.load() == 0);
        CHECK (blocking.load() == 0);
        CHECK (io.load() == 0);
    }
    else WARN ("Locks, waits and file I/O are intercepted on Linux only; this platform checks allocations and frees.");
}

// ---- ClipLoader: lifetime and cancellation, deterministically (D-52, KI-74; docs/parallel/review-04/stream-A.md) --------
//
// The contract these tests pin (Audition.h, ClipLoader.cpp):
//   1. A request calls back at most once, on the loader's thread: at the early hand-over (enough is loaded to start
//      playing, the rest loads on), or else when its load ends, or with an error when its file cannot be opened.
//   2. A newer request makes the one before it obsolete: one still queued is dropped without a callback; one being
//      loaded is stopped after the block it is reading. If that block brings its early hand-over, the obsolete request
//      still calls back, once (the loader looks for a newer request after feeding a block, not before the hand-over);
//      otherwise it never calls back. The receiver must therefore expect an answer to a request it has replaced
//      (AppModel compares the clip's sample with the selection). A request served from the cache calls back with the
//      cached clip and reads no file.
//   3. Destroying the loader stops a load in flight; that load still calls back, inside the destructor, if it has not
//      yet. A request not begun is dropped. No callback can come after the destructor returns (its thread is joined).
// So what a callback uses must outlive the loader. (INV-01's abort on macOS, run 20, was a test whose callback state was
// destroyed before its loader; test 78's failure in run 50962910116 was a test that slept 60 ms and assumed a request
// in flight had not handed over yet.)
//
// No test here sleeps or depends on how long anything takes. The loader is held at ClipLoader::TestSeams' points by
// gates the test opens; every wait is for an event, with a 60 s bound that only a hang can reach.
namespace {
using sv::engine::ClipLoader;

/** Holds a thread at a point until the test opens it; the test can wait until a thread has arrived. */
class Gate
{
public:
    void arrive()                           // on the held thread
    {
        std::unique_lock<std::mutex> l (m);
        ++arrivals;
        cv.notify_all();
        cv.wait (l, [this] { return opened; });
    }
    bool waitForArrival (int n = 1)         // on the test's thread
    {
        std::unique_lock<std::mutex> l (m);
        return cv.wait_for (l, std::chrono::seconds (60), [&] { return arrivals >= n; });
    }
    void open() { { std::lock_guard<std::mutex> l (m); opened = true; } cv.notify_all(); }
private:
    std::mutex m; std::condition_variable cv; int arrivals = 0; bool opened = false;
};

/** One callback as it happened. */
struct Called { int request = 0; ClipPtr clip; std::string error; bool duringDestruction = false; };

/** Everything a loader test shares with its callbacks and seams, declared before the loader in every test (it outlives it). */
struct LoaderWorld
{
    std::mutex m; std::condition_variable cv;
    std::vector<Called> calls;
    std::vector<std::int64_t> begun;        // sample ids whose load began, in order
    std::vector<std::int64_t> ended;        // sample ids whose request was finished with, in order
    std::atomic<bool> destroying { false };
    std::shared_ptr<ClipLoader::TestSeams> seams = std::make_shared<ClipLoader::TestSeams>();
    LoaderWorld()
    {
        seams->loadBegun = [this] (std::int64_t id) { { std::lock_guard<std::mutex> l (m); begun.push_back (id); } cv.notify_all(); if (onBegun) onBegun (id); };
        seams->blockRead = [this] (std::int64_t id, int n) { if (onBlock) onBlock (id, n); };
        seams->loadEnded = [this] (std::int64_t id) { { std::lock_guard<std::mutex> l (m); ended.push_back (id); } cv.notify_all(); };
        seams->destructionBegun = [this] { destroying = true; if (onDestruction) onDestruction(); };
        ClipLoader::seamsForTests = seams;
    }
    ~LoaderWorld() { ClipLoader::seamsForTests.reset(); }
    std::function<void (std::int64_t)> onBegun;
    std::function<void (std::int64_t, int)> onBlock;
    std::function<void()> onDestruction;

    ClipLoader::Callback callback (int request)
    {
        return [this, request] (ClipPtr c, std::string e)
        {
            { std::lock_guard<std::mutex> l (m); calls.push_back ({ request, std::move (c), std::move (e), destroying.load() }); }
            cv.notify_all();
        };
    }
    bool waitForCalls (std::size_t n)
    {
        std::unique_lock<std::mutex> l (m);
        return cv.wait_for (l, std::chrono::seconds (60), [&] { return calls.size() >= n; });
    }
    bool waitForEnded (std::size_t n)
    {
        std::unique_lock<std::mutex> l (m);
        return cv.wait_for (l, std::chrono::seconds (60), [&] { return ended.size() >= n; });
    }
    std::vector<Called> called() { std::lock_guard<std::mutex> l (m); return calls; }
    std::vector<std::int64_t> loadsBegun() { std::lock_guard<std::mutex> l (m); return begun; }
    int callsOf (int request) { int n = 0; for (auto& c : called()) if (c.request == request) ++n; return n; }
};

/** The generated files: `slow` is 20 s at 44.1 kHz (its first 16,384-frame block is 0.37 s: the early hand-over comes with
    block 1); `fine` is 20 s at 96 kHz (a block is 0.17 s, less than the 0.25 s the hand-over needs: it comes with block 2);
    `shortOne` is 0.1 s (loaded whole in one block: no early hand-over, cached). */
struct LoaderFiles
{
    TempDir t;
    fs::path slow, fine, shortOne, other, missing, corrupt;
    LoaderFiles()
    {
        slow = t.path / "slow.wav"; fine = t.path / "fine.wav"; shortOne = t.path / "short.wav"; other = t.path / "other.wav";
        missing = t.path / "missing.wav"; corrupt = t.path / "corrupt.wav";
        writeWav (slow, sine (110, 0.5, 20.0, 44100), 44100, 1);
        writeWav (fine, sine (110, 0.5, 20.0, 96000), 96000, 1);
        writeWav (shortOne, sine (440, 0.5, 0.1, 44100), 44100, 1);
        writeWav (other, sine (330, 0.5, 0.1, 44100), 44100, 1);
        std::ofstream (corrupt, std::ios::binary) << "RIFF\x24\0\0\0WAVEfmt nonsense";
    }
};
} // namespace

TEST_CASE ("ClipLoader: a request still loading when the loader is destroyed calls back inside the destructor, never after it", "[engine][lifetime]")
{
    LoaderFiles f;
    SECTION ("stopped before the early hand-over was due: the load's end calls back, inside the destructor")
    {
        LoaderWorld w;                                    // before the loader
        Gate firstBlock;
        w.onBlock = [&] (std::int64_t, int n) { if (n == 1) firstBlock.arrive(); };
        w.onDestruction = [&] { firstBlock.open(); };     // the destructor has told the loader to stop: now let the block through
        {
            ClipLoader loader;
            loader.request (1, f.fine, 96000, w.callback (1));
            REQUIRE (firstBlock.waitForArrival());        // in flight: block 1 read, nothing fed, nothing handed over
            REQUIRE (w.called().empty());
        }
        const auto calls = w.called();
        REQUIRE (calls.size() == 1);
        CHECK (calls[0].request == 1);
        CHECK (calls[0].duringDestruction);
        REQUIRE (calls[0].clip != nullptr);               // what was loaded is handed over: it plays, and ends there
        CHECK (calls[0].clip->frames() == 16384);
        CHECK (calls[0].clip->available() == 16384);
        CHECK_FALSE (calls[0].clip->fullyLoaded);
    }
    SECTION ("stopped as the early hand-over became due: the hand-over calls back, inside the destructor, and the load's end does not call again")
    {
        LoaderWorld w;
        Gate firstBlock;
        w.onBlock = [&] (std::int64_t, int n) { if (n == 1) firstBlock.arrive(); };
        w.onDestruction = [&] { firstBlock.open(); };
        {
            ClipLoader loader;
            loader.request (1, f.slow, 44100, w.callback (1));
            REQUIRE (firstBlock.waitForArrival());
            REQUIRE (w.called().empty());
        }
        const auto calls = w.called();
        REQUIRE (calls.size() == 1);                      // exactly once: this is the count that was "2 == 1" with a second request's
        CHECK (calls[0].duringDestruction);
        REQUIRE (calls[0].clip != nullptr);
        CHECK (calls[0].clip->frames() == 16384);
    }
    SECTION ("stopped after the early hand-over: nothing more is called")
    {
        LoaderWorld w;
        Gate secondBlock;
        w.onBlock = [&] (std::int64_t, int n) { if (n == 2) secondBlock.arrive(); };
        w.onDestruction = [&] { secondBlock.open(); };
        {
            ClipLoader loader;
            loader.request (1, f.slow, 44100, w.callback (1));
            REQUIRE (secondBlock.waitForArrival());       // block 1 was fed: the hand-over has happened
            const auto before = w.called();
            REQUIRE (before.size() == 1);
            CHECK_FALSE (before[0].duringDestruction);
            REQUIRE (before[0].clip != nullptr);
            CHECK (before[0].clip->available() == 16384); // playing may start; the rest is still loading
        }
        const auto calls = w.called();
        REQUIRE (calls.size() == 1);
        CHECK (calls[0].clip->frames() == 2 * 16384);     // the load stopped after block 2: the clip ends there
    }
    SECTION ("the INV-01 pattern, as it must be written: three requests, one answer awaited, then the loader goes")
    {
        LoaderWorld w;
        {
            ClipLoader loader;
            loader.request (1, f.slow, 48000, w.callback (1));
            loader.request (2, f.fine, 48000, w.callback (2));
            loader.request (3, f.shortOne, 48000, w.callback (3));
            REQUIRE (w.waitForCalls (1));
        }
        for (int r = 1; r <= 3; ++r) CHECK (w.callsOf (r) <= 1);   // whichever were served, none twice
        CHECK (w.called().size() >= 1);                            // which of them answered depends on the scheduling, legitimately:
    }                                                              // that is why a test must not count on it
}

TEST_CASE ("ClipLoader: a request not begun when the loader is destroyed is dropped: no callback, its file never opened", "[engine][lifetime]")
{
    LoaderFiles f;
    LoaderWorld w;
    Gate prefetchBegun;
    w.onBegun = [&] (std::int64_t id) { if (id == 7) prefetchBegun.arrive(); };
    w.onDestruction = [&] { prefetchBegun.open(); };
    {
        ClipLoader loader;
        loader.prefetch (7, f.other, 48000);              // a background load (no callback) keeps the loader's thread busy
        REQUIRE (prefetchBegun.waitForArrival());
        loader.request (1, f.shortOne, 48000, w.callback (1));   // queued behind it; the loader is destroyed before it is taken
    }
    CHECK (w.called().empty());
    CHECK (w.loadsBegun() == std::vector<std::int64_t> { 7 });   // request 1 was never begun
}

TEST_CASE ("ClipLoader: a newer request makes the older ones obsolete: one still queued never calls back, one stopped at most once; the newest calls back once", "[engine][lifetime]")
{
    LoaderFiles f;
    SECTION ("cancel, then ask again: A in flight, B asked, A asked again")
    {
        LoaderWorld w;
        Gate firstA;
        int begunA = 0;
        w.onBegun = [&] (std::int64_t id) { if (id == 1 && ++begunA == 1) firstA.arrive(); };   // loader thread only
        ClipLoader loader;
        loader.request (1, f.fine, 96000, w.callback (11));    // A, held as its load begins
        REQUIRE (firstA.waitForArrival());
        loader.request (2, f.other, 96000, w.callback (20));   // B: makes A obsolete
        loader.request (1, f.fine, 96000, w.callback (12));    // A again: makes B obsolete before it was begun
        firstA.open();
        REQUIRE (w.waitForCalls (1));
        loader.request (3, f.shortOne, 96000, w.callback (30));   // a marker: when it answers, everything before it is settled
        REQUIRE (w.waitForCalls (2));
        const auto calls = w.called();
        REQUIRE (calls.size() == 2);
        CHECK (calls[0].request == 12);                    // the second A, once
        REQUIRE (calls[0].clip != nullptr);
        CHECK (calls[0].clip->sampleId == 1);
        CHECK (calls[1].request == 30);
        CHECK (w.callsOf (11) == 0);                       // the first A was stopped and never answered
        CHECK (w.callsOf (20) == 0);                       // B was never begun
        const auto begun = w.loadsBegun();
        CHECK (std::count (begun.begin(), begun.end(), 2) == 0);
        CHECK (std::count (begun.begin(), begun.end(), 1) == 2);
    }
    SECTION ("an obsolete request whose hand-over comes with the block it was reading still calls back, once")
    {
        LoaderWorld w;
        Gate firstBlock;
        bool first = true;
        w.onBlock = [&] (std::int64_t id, int n) { if (id == 1 && n == 1 && first) { first = false; firstBlock.arrive(); } };
        ClipLoader loader;
        loader.request (1, f.slow, 44100, w.callback (1));     // held with block 1 read (its hand-over comes when it is fed)
        REQUIRE (firstBlock.waitForArrival());
        loader.request (2, f.shortOne, 44100, w.callback (2)); // request 1 is obsolete from here
        firstBlock.open();
        REQUIRE (w.waitForCalls (2));
        loader.request (3, f.other, 44100, w.callback (3));
        REQUIRE (w.waitForCalls (3));
        const auto calls = w.called();
        REQUIRE (calls.size() == 3);
        CHECK (calls[0].request == 1);                     // the obsolete request's one answer
        REQUIRE (calls[0].clip != nullptr);
        CHECK (calls[0].clip->sampleId == 1);              // the receiver can tell: it is not the clip it asked for last
        CHECK (calls[0].clip->frames() == 16384);          // and it ends where its load was stopped
        CHECK (calls[1].request == 2);
        CHECK (calls[2].request == 3);
    }
    SECTION ("two requests for one clip, the first already handed over: each calls back once, with its own clip")
    {
        LoaderWorld w;
        Gate secondBlock;
        int blocksOfFirst = 0;
        bool firstLoad = true;
        w.onBegun = [&] (std::int64_t) { if (blocksOfFirst > 0) firstLoad = false; };
        w.onBlock = [&] (std::int64_t, int n) { if (firstLoad) { ++blocksOfFirst; if (n == 2) secondBlock.arrive(); } };
        ClipLoader loader;
        loader.request (1, f.slow, 44100, w.callback (1));
        REQUIRE (secondBlock.waitForArrival());            // handed over (block 1), held before block 2 is fed
        REQUIRE (w.called().size() == 1);
        loader.request (1, f.slow, 44100, w.callback (2)); // the same clip asked for again
        secondBlock.open();
        REQUIRE (w.waitForCalls (2));
        loader.request (3, f.shortOne, 44100, w.callback (3));
        REQUIRE (w.waitForCalls (3));
        const auto calls = w.called();
        REQUIRE (calls.size() == 3);
        CHECK (calls[0].request == 1);
        CHECK (calls[1].request == 2);
        CHECK (calls[2].request == 3);
        REQUIRE (calls[0].clip != nullptr);
        REQUIRE (calls[1].clip != nullptr);
        CHECK (calls[0].clip != calls[1].clip);            // the stopped load's clip is not reused
        CHECK (calls[0].clip->frames() == 2 * 16384);      // the first plays what it had loaded, and ends there
        CHECK_FALSE (calls[0].clip->fullyLoaded);
    }
}

TEST_CASE ("ClipLoader: a cached clip, a missing file and a damaged file each call back exactly once", "[engine][lifetime]")
{
    LoaderFiles f;
    LoaderWorld w;
    ClipLoader loader;
    loader.request (1, f.shortOne, 48000, w.callback (1));
    REQUIRE (w.waitForCalls (1));
    loader.request (1, f.shortOne, 48000, w.callback (2));     // served from the cache
    REQUIRE (w.waitForCalls (2));
    loader.request (5, f.missing, 48000, w.callback (3));
    REQUIRE (w.waitForCalls (3));
    loader.request (6, f.corrupt, 48000, w.callback (4));
    REQUIRE (w.waitForCalls (4));
    loader.request (9, f.other, 48000, w.callback (5));        // a marker after them
    REQUIRE (w.waitForCalls (5));
    const auto calls = w.called();
    REQUIRE (calls.size() == 5);
    for (int i = 0; i < 5; ++i) CHECK (calls[(std::size_t) i].request == i + 1);
    REQUIRE (calls[0].clip != nullptr);
    CHECK (calls[0].clip->fullyLoaded);
    CHECK (calls[1].clip == calls[0].clip);                    // the cached clip itself
    CHECK (calls[2].clip == nullptr);
    CHECK_FALSE (calls[2].error.empty());
    CHECK (calls[3].clip == nullptr);
    CHECK_FALSE (calls[3].error.empty());
    CHECK (w.loadsBegun() == std::vector<std::int64_t> { 1, 5, 6, 9 });   // the cached request read no file
}

TEST_CASE ("ClipLoader: a callback may ask for the next clip (it runs on the loader's thread, outside the loader's lock)", "[engine][lifetime]")
{
    LoaderFiles f;
    LoaderWorld w;
    ClipLoader* target = nullptr;
    std::atomic<int> chained { 0 };
    {
        ClipLoader loader;
        target = &loader;
        loader.request (1, f.shortOne, 48000, [&] (ClipPtr c, std::string e)
        {
            ++chained;
            target->request (2, f.other, 48000, w.callback (2));
            w.callback (1) (std::move (c), std::move (e));
        });
        REQUIRE (w.waitForCalls (2));
    }
    const auto calls = w.called();
    REQUIRE (calls.size() == 2);
    CHECK (chained.load() == 1);
    CHECK (w.callsOf (1) == 1);
    CHECK (w.callsOf (2) == 1);
}

// Stream F's hook (D-51): play() takes a start frame (the export previews' A/B switch). It is clamped on the audio thread:
// a start before the clip or past its end never reads outside the clip.
TEST_CASE ("AuditionEngine: a start frame is clamped to the clip, and playback starts there", "[engine][rt]")
{
    sv::engine::AuditionEngine e;
    e.prepare (48000, 128);
    std::vector<float> ramp (4800);
    for (std::size_t i = 0; i < ramp.size(); ++i) ramp[i] = 0.25f + 0.5f * (float) i / (float) ramp.size();   // 0.25 rising to 0.75: where playback is can be read off
    const auto clip = makeClip (1, ramp, 48000);
    std::vector<float> l (128), r (128);
    float* ch[2] = { l.data(), r.data() };
    auto settle = [&] (std::int64_t start)
    {
        e.stop();
        for (int i = 0; i < 20; ++i) e.process (ch, 2, 128);      // the previous sound has faded out
        e.play (clip, false, start);
        float peak = 0;
        for (int i = 0; i < 6; ++i) { e.process (ch, 2, 128); for (float v : l) { REQUIRE (std::isfinite (v)); peak = std::max (peak, std::abs (v)); } }
        return peak;
    };
    const float fromStart = settle (0), fromMiddle = settle (2400), beforeStart = settle (-500), pastEnd = settle (1'000'000);
    CHECK (fromStart > 0.2f);
    CHECK (fromMiddle > fromStart);          // the ramp is louder further in: playback started further in
    CHECK (beforeStart > 0.2f);              // a negative start plays from the first frame
    CHECK (beforeStart <= fromMiddle);
    CHECK (pastEnd <= 0.76f);                // past the end: at most the last frame, never beyond the clip
    e.stop();
    for (int i = 0; i < 20; ++i) e.process (ch, 2, 128);
    e.collectGarbage();
}

// D-63 (Review 06, finding 2; ADR-0039): an output with one channel gets both sides of the sound, added at half level.
static ClipPtr stereoClip (std::int64_t id, int frames, const std::function<float (int)>& left, const std::function<float (int)>& right)
{
    auto c = std::make_shared<AudioClip>();
    c->sampleId = id; c->sampleRate = 48000; c->channels = 2; c->samples.resize ((std::size_t) frames * 2);
    for (int i = 0; i < frames; ++i) { c->samples[(std::size_t) i * 2] = left (i); c->samples[(std::size_t) i * 2 + 1] = right (i); }
    return c;
}
/** `channels` per block: the device may change while the sound goes on. The second pointer is not given to a device of one channel. */
static std::vector<std::vector<float>> onDevice (sv::engine::AuditionEngine& e, const std::vector<int>& channels, int block = 256)
{
    std::vector<std::vector<float>> out;
    std::vector<float> l ((std::size_t) block, 9.0f), r ((std::size_t) block, 9.0f);
    for (const int n : channels)
    {
        float* ch[2] = { l.data(), n > 1 ? r.data() : nullptr };
        e.process (ch, n, block);
        out.push_back (l);
        out.push_back (n > 1 ? r : std::vector<float>());
    }
    return out;
}

TEST_CASE ("An output with one channel gets (L + R) / 2: left only, right only, equal, opposite, independent, and a sound of one channel (D-63)", "[engine][mono]")
{
    const auto a = [] (int i) { return (float) (0.5 * std::sin (2 * pi * 440 * i / 48000.0)); };
    const auto b = [] (int i) { return (float) (0.4 * std::sin (2 * pi * 997 * i / 48000.0 + 1)); };
    const auto none = [] (int) { return 0.0f; };
    const auto minus = [&] (int i) { return -a (i); };
    struct Case { const char* name; std::function<float (int)> l, r; };
    for (const Case& c : { Case { "left only", a, none }, Case { "right only", none, a }, Case { "equal", a, a }, Case { "opposite", a, minus }, Case { "independent", a, b } })
    {
        INFO (c.name);
        sv::engine::AuditionEngine one, two;
        one.prepare (48000, 256); two.prepare (48000, 256);
        one.play (stereoClip (1, 4096, c.l, c.r), false); two.play (stereoClip (1, 4096, c.l, c.r), false);
        const auto m = onDevice (one, std::vector<int> (16, 1)), s = onDevice (two, std::vector<int> (16, 2));
        double worst = 0, stereo = 0;
        for (int k = 0; k < 4096; ++k)
        {
            const auto blk = (std::size_t) (k / 256) * 2, at = (std::size_t) (k % 256);
            worst = std::max (worst, std::abs ((double) m[blk][at] - ((double) c.l (k) + c.r (k)) / 2));
            stereo = std::max ({ stereo, (double) std::abs (s[blk][at] - c.l (k)), (double) std::abs (s[blk + 1][at] - c.r (k)) });
        }
        CHECK (worst < 1e-7);
        CHECK (stereo == 0.0);               // two channels: the sound itself, bit for bit
    }
    // a sound of one channel is what it was: not a bit changed, on either device
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    const auto tone = sine (440, 0.5, 0.1, 48000);
    e.play (makeClip (1, tone, 48000), false);
    const auto m = onDevice (e, std::vector<int> (18, 1));
    bool same = true;
    for (std::size_t k = 0; k < 18 * 256; ++k) same = same && m[k / 256 * 2][k % 256] == tone[k];
    CHECK (same);
    // the keyboard's notes too, and more frames than any block the engine keeps room for
    sv::engine::AuditionEngine n;
    n.prepare (48000, 256);
    REQUIRE (n.noteOn (60, stereoClip (2, 20000, none, a), 1.0f));
    const auto big = onDevice (n, { 1 }, 20000);
    double worst = 0;
    for (int k = 0; k < 20000; ++k) worst = std::max (worst, std::abs ((double) big[0][(std::size_t) k] - a (k) / 2.0));
    CHECK (worst < 1e-7);
}

TEST_CASE ("The output changes from two channels to one and back while a sound plays: the same place, no step of its own, no allocation, lock or I/O (D-63)", "[engine][mono][rt]")
{
    const auto a = [] (int i) { return (float) (0.5 * std::sin (2 * pi * 440 * i / 48000.0)); };
    const auto b = [] (int i) { return (float) (0.4 * std::sin (2 * pi * 330 * i / 48000.0)); };
    for (const bool prepared : { false, true })          // a real device change also calls prepare()
    {
        sv::engine::AuditionEngine e;
        e.prepare (48000, 256);
        e.play (stereoClip (1, 48000, a, b), false);
        sv::rt::resetViolations();
        std::vector<int> channels;
        for (int k = 0; k < 120; ++k) channels.push_back (k / 20 % 2 == 0 ? 2 : 1);
        std::vector<std::vector<float>> got;
        for (std::size_t k = 0; k < channels.size(); ++k)
        {
            if (prepared && k > 0 && channels[k] != channels[k - 1]) e.prepare (48000, 256);
            auto x = onDevice (e, { channels[k] });
            got.push_back (std::move (x[0])); got.push_back (std::move (x[1]));
        }
        double worst = 0;
        for (int k = 0; k < 120 * 256; ++k)
        {
            const auto blk = (std::size_t) (k / 256), at = (std::size_t) (k % 256);
            const double want = channels[blk] == 1 ? ((double) a (k) + b (k)) / 2 : a (k);
            worst = std::max (worst, std::abs (got[blk * 2][at] - want));
            if (channels[blk] == 2) worst = std::max (worst, (double) std::abs (got[blk * 2 + 1][at] - b (k)));
        }
        CHECK (worst < 1e-7);
        CHECK (e.isPlaying());
        CHECK (e.positionFrames() == 120 * 256);
        CHECK (sv::rt::violations().allocations.load() == 0);
        CHECK (sv::rt::violations().frees.load() == 0);
        CHECK (sv::rt::violations().locks.load() == 0);
        CHECK (sv::rt::violations().io.load() == 0);
    }
    // a device thread that changes its channels while the message thread plays, exchanges, plays notes and stops (ThreadSanitizer's case)
    sv::engine::AuditionEngine e;
    e.prepare (48000, 256);
    std::atomic<bool> finished { false }, finite { true };
    std::atomic<std::uint64_t> broken { 0 };
    std::thread device ([&]
    {
        std::vector<float> l (256), r (256);
        sv::rt::resetViolations();
        for (int k = 0; ! finished; ++k)
        {
            const int n = k / 7 % 2 + 1;
            float* ch[2] = { l.data(), n > 1 ? r.data() : nullptr };
            e.process (ch, n, 256);
            for (const float v : l) if (! std::isfinite (v)) finite = false;
            std::this_thread::sleep_for (std::chrono::microseconds (200));
        }
        const auto& v = sv::rt::violations();
        broken = v.allocations.load() + v.frees.load() + v.locks.load() + v.io.load();
    });
    for (int k = 0; k < 60; ++k)
    {
        if (k % 5 == 0) e.play (stereoClip (k, 4000, a, b), k % 2 == 0); else e.exchange (stereoClip (k, 4000, a, b), true, 100);
        if (k % 4 == 0) (void) e.noteOn (k % 9, stereoClip (100 + k, 3000, b, a), 0.5f);
        if (k % 11 == 0) e.stop();
        if (k % 3 == 0) e.collectGarbage();
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
    finished = true;
    device.join();
    e.collectGarbage();
    CHECK (finite);
    CHECK (broken == 0);
}

// Stream 1, D-53 (P1-5): the drive holding a file goes away while the file is auditioned. Simulated as far as a test
// can without a drive: the file is cut short while the loader holds one block of it (a read from a drive that went
// away returns less than the header promised in the same way; the reader does not tell an error from the end), and its
// folder is moved away. What was read plays; the short clip is not kept as the file's audio; a request while the
// folder is away is answered once, with an error; when the folder and the file are back the whole file loads.
// Not simulated: a read that blocks or fails with a device error inside the decoder (that needs a real drive).
TEST_CASE ("A drive that goes away during an audition: what was read plays, a request meanwhile fails once with a reason, and the whole file loads when it is back (D-53)", "[engine][lifetime][volume]")
{
#if defined(_WIN32)
    SKIP ("Windows does not let a file that is open be cut short or its folder moved; this simulation needs both");
#endif
    TempDir t;
    const auto volume = t.path / "Volume", away = t.path / "Unplugged", file = volume / "Breaks" / "half_second.wav";
    writeWav (file, sine (220, 0.5, 0.5, 44100), 44100, 1);                // 22,050 frames: two blocks
    std::string whole;
    { std::ifstream in (file, std::ios::binary); std::ostringstream o; o << in.rdbuf(); whole = o.str(); }
    const auto wholeHash = sv::sha256Hex (whole);

    LoaderWorld w;
    Gate firstBlock;
    w.onBlock = [&] (std::int64_t id, int n) { if (id == 1 && n == 1 && w.loadsBegun().size() == 1) firstBlock.arrive(); };
    ClipLoader loader;
    loader.request (1, file, 44100, w.callback (1));
    REQUIRE (firstBlock.waitForArrival());                                 // block 1 read, not fed yet
    fs::resize_file (file, 1024);                                          // nothing more can be read
    fs::rename (volume, away);
    firstBlock.open();
    REQUIRE (w.waitForEnded (1));
    {
        const auto calls = w.called();
        REQUIRE (calls.size() == 1);                                       // once: the hand-over, with what was read
        REQUIRE (calls[0].clip != nullptr);
        CHECK (calls[0].clip->frames() >= 16384);
        CHECK (calls[0].clip->frames() < 22050);
        CHECK (calls[0].clip->shorterThanHeader);
        CHECK (loader.cached (1, 44100) == nullptr);                       // not kept as the file's audio
    }
    loader.request (1, file, 44100, w.callback (2));                       // asked for again while the drive is away
    REQUIRE (w.waitForEnded (2));
    {
        const auto calls = w.called();
        REQUIRE (calls.size() == 2);
        CHECK (calls[1].request == 2);
        CHECK (calls[1].clip == nullptr);
        CHECK_FALSE (calls[1].error.empty());
    }
    fs::rename (away, volume);                                             // the drive is back, the file whole again
    { std::ofstream out (file, std::ios::binary | std::ios::trunc); out << whole; }
    loader.request (1, file, 44100, w.callback (3));
    REQUIRE (w.waitForEnded (3));
    {
        const auto calls = w.called();
        REQUIRE (calls.size() == 3);
        REQUIRE (calls[2].clip != nullptr);
        CHECK (calls[2].clip->frames() == 22050);
        CHECK (calls[2].clip->fullyLoaded);
        CHECK_FALSE (calls[2].clip->shorterThanHeader);
        CHECK (loader.cached (1, 44100) == calls[2].clip);
    }
    CHECK (w.loadsBegun() == std::vector<std::int64_t> { 1, 1, 1 });       // three reads of the file: nothing came from a cache
    std::string now;
    { std::ifstream in (file, std::ios::binary); std::ostringstream o; o << in.rdbuf(); now = o.str(); }
    CHECK (sv::sha256Hex (now) == wholeHash);
}
