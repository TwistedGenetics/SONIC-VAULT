// P-11: keyboard playback in the editor (the on-screen keys, the computer keyboard, MIDI). Which sound a key
// plays, the note clip's pitch and length against analytic expectations (the IEEE 1057 four-parameter fit of
// SineFit.h), the computer keyboard's layout, and the clips played by the real-time engine on its own audio
// thread while the message thread changes notes, with the real-time hooks (rule 3; ThreadSanitizer runs this
// test in the tsan configuration).
#include "SineFit.h"
#include "sv/core/Realtime.h"
#include "sv/editor/KeyboardAudition.h"
#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

using namespace sv::editor;

namespace {

sv::render::RenderedAudio sine (double hz, int rate, std::int64_t frames, int channels = 2)
{
    sv::render::RenderedAudio a;
    a.sampleRate = rate;
    a.channels.assign ((std::size_t) channels, std::vector<double> ((std::size_t) frames));
    for (int c = 0; c < channels; ++c)
        for (std::int64_t i = 0; i < frames; ++i)
            a.channels[(std::size_t) c][(std::size_t) i] = 0.5 * std::sin (2 * svtest::sinefit::pi * hz * (double) i / rate);
    return a;
}

std::vector<double> channel (const sv::engine::AudioClip& clip, int c)
{
    std::vector<double> x ((std::size_t) clip.frames());
    for (std::int64_t i = 0; i < clip.frames(); ++i) x[(std::size_t) i] = clip.samples[(std::size_t) (i * clip.channels + c)];
    return x;
}

} // namespace

TEST_CASE ("editor keyboard: which sound a key plays (Sample in the zone, Slices from the root)", "[editor][keyboard]")
{
    const auto zone = defaultZone (60);
    CHECK (zone == std::make_pair (48, 72));   // C2-C4 for root C3, as the approved design draws
    CHECK (defaultZone (5) == std::make_pair (0, 17));
    CHECK (defaultZone (120) == std::make_pair (108, 127));

    auto root = planKey (60, 60, zone, false, 0);
    CHECK (root.kind == KeyPlan::Kind::sample);
    CHECK (root.ratio == 1.0);
    auto up = planKey (64, 60, zone, false, 0);
    CHECK (up.kind == KeyPlan::Kind::sample);
    CHECK (up.semitones == 4);
    CHECK (std::abs (up.ratio - std::pow (2.0, 4.0 / 12)) < 1e-15);
    auto down = planKey (48, 60, zone, false, 0);
    CHECK (down.semitones == -12);
    CHECK (std::abs (down.ratio - 0.5) < 1e-15);
    CHECK (planKey (47, 60, zone, false, 0).kind == KeyPlan::Kind::none);   // outside the zone: nothing
    CHECK (planKey (73, 60, zone, false, 0).kind == KeyPlan::Kind::none);

    auto first = planKey (60, 60, zone, true, 16);
    CHECK (first.kind == KeyPlan::Kind::slice);
    CHECK (first.slice == 0);
    CHECK (planKey (75, 60, zone, true, 16).slice == 15);
    CHECK (planKey (76, 60, zone, true, 16).kind == KeyPlan::Kind::none);   // past the last slice
    CHECK (planKey (59, 60, zone, true, 16).kind == KeyPlan::Kind::none);   // below the root
    CHECK (planKey (128, 60, zone, false, 0).kind == KeyPlan::Kind::none);
}

TEST_CASE ("editor keyboard: the computer keyboard's notes and octave keys", "[editor][keyboard]")
{
    const char* row = "AWSEDFTGYHUJKOLP;";
    for (int i = 0; row[i] != 0; ++i)
    {
        CHECK (qwertyNote (row[i], 60) == 60 + i);
        if (row[i] >= 'A' && row[i] <= 'Z') CHECK (qwertyNote (row[i] - 'A' + 'a', 60) == 60 + i);
    }
    CHECK (qwertyNote ('Q', 60) == -1);
    CHECK (qwertyNote ('1', 60) == -1);
    CHECK (qwertyNote (0, 60) == -1);
    CHECK (qwertyNote ('A', 120) == 120);
    CHECK (qwertyNote ('P', 120) == -1);      // above MIDI 127
    CHECK (qwertyOctaveStep ('z') == -1);
    CHECK (qwertyOctaveStep ('X') == 1);
    CHECK (qwertyOctaveStep ('C') == 0);
}

TEST_CASE ("editor keyboard: a note's clip is the render at 2^(n/12), measured with the four-parameter fit", "[editor][keyboard]")
{
    // a 440 Hz render at 44.1 kHz, played 4 semitones up and 12 down at a 48 kHz device
    const auto audio = sine (440.0, 44100, 44100);
    for (int st : { 4, -12, 7, 0 })
    {
        const double ratio = std::pow (2.0, st / 12.0);
        const auto clip = noteClip (audio, ratio, 48000, -9);
        REQUIRE (clip);
        CHECK (clip->sampleRate == 48000);
        CHECK (clip->channels == 2);
        const double expectedFrames = 44100.0 * 48000 / (44100 * ratio);
        INFO ("semitones " << st << ": " << clip->frames() << " frames, expected " << expectedFrames);
        CHECK (std::abs ((double) clip->frames() - expectedFrames) <= 1.0);
        const auto x = channel (*clip, 0);
        const auto f = svtest::sinefit::fitMiddle (x, 440.0 * ratio, 48000);
        const double cents = 1200 * std::log2 (f.frequency / (440.0 * ratio));
        INFO ("frequency " << f.frequency << " Hz, " << cents << " cents from 440 x 2^(" << st << "/12); amplitude " << f.amplitude);
        CHECK (std::abs (cents) < 0.01);
        CHECK (std::abs (f.amplitude - 0.5) < 1e-3);
        CHECK (channel (*clip, 1) == x);
    }
}

TEST_CASE ("editor keyboard: note clips played on the engine's audio thread without real-time violations", "[editor][keyboard][audition]")
{
    // as in the app: notes made on a worker, handed to the engine by the message thread (this thread) while
    // the audio thread runs block after block and only reads them (rule 3)
    // the hooks are live in this binary: an allocation inside a scope is counted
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
    sv::rt::resetViolations();

    const auto audio = sine (220.0, 44100, 22050);
    std::vector<sv::engine::ClipPtr> clips;
    std::thread worker ([&]
    {
        for (int st : { 0, 2, 4, 5, 7, 12, -12 }) clips.push_back (noteClip (audio, std::pow (2.0, st / 12.0), 48000, -100 - st));
    });
    worker.join();
    REQUIRE (clips.size() == 7);
    sv::engine::AuditionEngine engine;
    engine.prepare (48000, 512);
    std::atomic<bool> stopAudio { false };
    std::atomic<int> blocks { 0 };
    std::atomic<std::int64_t> allocations { 0 }, frees { 0 }, locks { 0 }, io { 0 };
    std::thread audioThread ([&]
    {
        std::vector<float> l (512), r (512);
        float* out[] = { l.data(), r.data() };
        sv::rt::resetViolations();
        while (! stopAudio.load())
        {
            {
                sv::rt::RealtimeScope scope;
                engine.process (out, 2, 512);
            }
            blocks.fetch_add (1);
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        allocations = sv::rt::violations().allocations;
        frees = sv::rt::violations().frees;
        locks = sv::rt::violations().locks;
        io = sv::rt::violations().io;
    });
    auto waitBlocks = [&] (int n)
    {
        const int until = blocks.load() + n;
        for (int i = 0; i < 20000 && blocks.load() < until; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (1));
    };
    waitBlocks (3);
    for (int round = 0; round < 3; ++round)
        for (const auto& c : clips)
        {
            engine.play (c, false);   // a key: the new note replaces the sounding one (cross-faded)
            waitBlocks (4);
            CHECK (engine.playingSampleId() == c->sampleId);
            engine.stop();            // its release
            waitBlocks (2);
            engine.collectGarbage();
        }
    stopAudio = true;
    audioThread.join();
    CHECK (allocations.load() == 0);
    CHECK (frees.load() == 0);
    if (sv::rt::blockingInstrumented()) { CHECK (locks.load() == 0); CHECK (io.load() == 0); }
    engine.stop();
    engine.collectGarbage();
}
