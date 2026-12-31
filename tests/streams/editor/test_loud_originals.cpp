// D-77 (Review 14, ruling 1): an original file played from a list is asked about before it is heard when it is very loud. The loader measures it first.
#include "EffectTestSupport.h"
#include "sv/editor/LoudGuard.h"
#include "sv/engine/Audition.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <limits>
#include <mutex>
#include <thread>

using namespace sv::editor;
namespace en = sv::engine;
namespace fs = std::filesystem;

namespace {

/** What a loader gave back, in order. Before the loader in every test: it outlives the loader's thread. */
struct Given
{
    std::mutex m;
    std::condition_variable cv;
    std::vector<en::ClipPtr> clips;
    std::vector<std::string> errors;
    std::vector<std::int64_t> ready;              // frames that could be played when each clip was handed over
    en::ClipLoader::Callback to()
    {
        return [this] (en::ClipPtr c, std::string e) { std::lock_guard g (m); ready.push_back (c ? c->available() : -1); clips.push_back (std::move (c)); errors.push_back (std::move (e)); cv.notify_all(); };
    }
    bool wait (std::size_t n = 1) { std::unique_lock l (m); return cv.wait_for (l, std::chrono::seconds (30), [&] { return clips.size() >= n; }); }
};

std::vector<float> tone (double seconds, float level, int channels = 1) { return svtest::sine (220, level, seconds, 44100, channels); }
void write (const fs::path& f, const std::vector<float>& x, bool isFloat = true, int channels = 1) { svtest::WavOptions o; o.isFloat = isFloat; o.bits = isFloat ? 32 : 16; svtest::writeWav (f, x, 44100, channels, o); }

} // namespace

TEST_CASE ("loud originals: a float file's peak is known before the first frame can be played, and more than 6 dB over is asked about", "[editor][loud][d77]")
{
    svtest::TempDir t;
    auto quietThenLoud = tone (20, 0.25f);
    quietThenLoud.back() = -4.0f;                                            // the very last frame
    write (t.path / "loud.wav", quietThenLoud);
    write (t.path / "fits.wav", tone (20, 0.9f));
    write (t.path / "six.wav", tone (0.1, 1.9f));
    Given g;
    en::ClipLoader loader;
    LoudGuard guard;
    int n = 0;
    for (const double rate : { 44100.0, 48000.0 })
        for (const auto& [name, id, verdict, peak] : { std::tuple { "loud.wav", 1, LoudGuard::Verdict::ask, 4.0 }, std::tuple { "fits.wav", 2, LoudGuard::Verdict::start, 0.9 }, std::tuple { "six.wav", 3, LoudGuard::Verdict::start, 1.9 } })
        {
            INFO (name << " at " << rate);
            loader.request (id, t.path / name, rate, g.to());
            REQUIRE (g.wait ((std::size_t) ++n));
            const auto c = g.clips.back();
            REQUIRE (c);
            REQUIRE (c->level);
            CHECK (std::abs (c->level->peak - peak) < 1e-3);
            CHECK (c->level->original);
            CHECK (guard.look (c) == verdict);
        }
}

TEST_CASE ("loud originals: what cannot exceed full scale is not measured and starts as before; a lossy file starts at once and is looked at while it loads", "[editor][loud][d77]")
{
    svtest::TempDir t;
    write (t.path / "plain.wav", tone (30, 1.0f), false);
    Given g;
    en::ClipLoader loader;
    LoudGuard guard;
    loader.request (1, t.path / "plain.wav", 48000, g.to());
    REQUIRE (g.wait());
    CHECK (g.clips[0]->timing.progressive);                                   // handed over after its first part
    CHECK (g.ready[0] < g.clips[0]->capacityFrames());
    CHECK_FALSE (g.clips[0]->canExceed);
    CHECK (guard.look (g.clips[0]) == LoudGuard::Verdict::start);
    std::size_t n = 1;
    for (const char* name : { "tone440.flac", "tone440.mp3", "tone440.ogg" })
    {
        INFO (name);
        loader.request ((std::int64_t) n + 1, svtest::sourceDir() / "tests" / "fixtures" / "encoded" / name, 48000, g.to());
        REQUIRE (g.wait (++n));
        REQUIRE (g.clips.back());
        CHECK (guard.look (g.clips.back()) == LoudGuard::Verdict::start);
        CHECK (g.clips.back()->canExceed == (std::string (name) == "tone440.ogg"));
        CHECK (g.clips.back()->level->bound);
    }
    CHECK (loader.measurements() == 0);
}

TEST_CASE ("loud originals: a Vorbis file that is very loud ends before its loud part and comes again, measured", "[editor][loud][d77]")
{
    Given g;
    en::ClipLoader loader;
    LoudGuard guard;
    loader.request (1, svtest::sourceDir() / "tests" / "fixtures" / "loud" / "quiet_then_loud.ogg", 44100, g.to());
    REQUIRE (g.wait (2));
    const auto first = g.clips[0], second = g.clips[1];
    REQUIRE (first);
    REQUIRE (second);
    CHECK (guard.look (first) == LoudGuard::Verdict::start);
    float top = 0;
    for (std::int64_t i = 0; i < first->frames() * first->channels; ++i) top = std::max (top, std::abs (first->samples[(std::size_t) i]));
    CHECK (top <= 1.995f);                                                    // nothing louder can be reached
    CHECK (first->frames() > 0);
    CHECK (guard.look (second) == LoudGuard::Verdict::ask);
    CHECK (second->level->peak > 3);
    CHECK (loader.measurements() == 1);
}

TEST_CASE ("loud originals: a value that is not a number, anywhere, is refused before anything can be played", "[editor][loud][d77]")
{
    svtest::TempDir t;
    LoudGuard guard;
    int n = 0;
    Given g;
    en::ClipLoader loader;
    for (const float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() })
        for (const std::size_t place : { std::size_t (0), std::size_t (70000), std::size_t (88199) })
        {
            auto x = tone (1, 0.3f, 2);
            x[place] = bad;
            const auto f = t.path / (std::to_string (++n) + ".wav");
            write (f, x, true, 2);
            loader.request (n, f, 48000, g.to());
            REQUIRE (g.wait ((std::size_t) n));
            REQUIRE (g.clips.back());
            CHECK (guard.look (g.clips.back()) == LoudGuard::Verdict::refused);
            CHECK (LoudGuard::whyRefused (g.clips.back()).find ("not numbers") != std::string::npos);
            CHECK (g.clips.back()->frames() == 0);
        }
}

TEST_CASE ("loud originals: measured once for exactly this file; another size or time is measured again, also when its clip is in memory", "[editor][loud][d77]")
{
    svtest::TempDir t;
    const auto f = t.path / "a.wav";
    write (f, tone (0.5, 0.5f));
    Given g;
    en::ClipLoader loader;
    LoudGuard guard;
    const auto ask = [&] (std::size_t n, double rate = 44100) { loader.request (1, f, rate, g.to()); REQUIRE (g.wait (n)); REQUIRE (g.clips.back()); };
    ask (1);
    for (int i = 0; i < 2000 && ! loader.cached (1, 44100); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
    ask (2);
    CHECK (g.clips[1] == g.clips[0]);                                         // from memory
    ask (3, 48000);                                                           // another device rate: read again, not measured again
    CHECK (loader.measurements() == 1);
    // the same length, other sound, another time
    const auto was = fs::last_write_time (f);
    write (f, tone (0.5, 8.0f));
    fs::last_write_time (f, was + std::chrono::seconds (3));
    ask (4);
    CHECK (loader.measurements() == 2);
    CHECK (guard.look (g.clips.back()) == LoudGuard::Verdict::ask);
    guard.accept (g.clips.back());
    CHECK (guard.look (g.clips.back()) == LoudGuard::Verdict::start);
    // a yes was for that file as it was
    write (f, tone (0.5, 8.0f));
    fs::last_write_time (f, was + std::chrono::seconds (9));
    ask (5);
    CHECK (guard.look (g.clips.back()) == LoudGuard::Verdict::ask);
    // the same size and time, louder all the same: what the level does not say is never made playable
    auto x = tone (20, 0.2f);
    write (f, x);
    fs::last_write_time (f, was);
    loader.clear();
    ask (6);
    CHECK (guard.look (g.clips.back()) == LoudGuard::Verdict::start);
    for (int i = 0; i < 5000 && ! loader.cached (1, 44100); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));       // read to its end
    REQUIRE (loader.cached (1, 44100));
    x.back() = 16;
    write (f, x);
    fs::last_write_time (f, was);
    loader.clear();
    const auto before = g.clips.size();
    loader.request (1, f, 44100, g.to());
    REQUIRE (g.wait (before + 2));
    CHECK (g.clips.back()->level->peak == 16);
    CHECK (guard.look (g.clips.back()) == LoudGuard::Verdict::ask);
    const auto& cut = g.clips[before];
    CHECK (*std::max_element (cut->samples.begin(), cut->samples.begin() + cut->frames()) < 0.21f);
}

namespace {
/** Slow storage for one test, and normal again however it ends. */
struct Slow { explicit Slow (int us) { en::ClipLoader::readDelayMicrosForTests = us; } ~Slow() { en::ClipLoader::readDelayMicrosForTests = 0; } };
}

TEST_CASE ("loud originals: a long measurement is said once, ends when it is cancelled or something newer is chosen, and then never calls back", "[editor][loud][d77]")
{
    svtest::TempDir t;
    write (t.path / "long.wav", tone (120, 4.0f));
    write (t.path / "next.wav", tone (0.2, 0.5f), false);
    write (t.path / "short.wav", tone (0.2, 0.5f));
    const Slow slow (20000);                                                  // 323 blocks: 6.5 s
    std::atomic<int> said { 0 }, shortSaid { 0 };
    Given old, next;
    en::ClipLoader loader;
    const auto waitFor = [] (const std::function<bool()>& f) { for (int i = 0; i < 3000 && ! f(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (5)); return f(); };
    const auto from = std::chrono::steady_clock::now();
    loader.request (1, t.path / "long.wav", 44100, old.to(), [&] { ++said; });
    REQUIRE (waitFor ([&] { return said == 1; }));
    loader.request (2, t.path / "next.wav", 44100, next.to());                 // newer
    REQUIRE (next.wait());
    loader.request (1, t.path / "long.wav", 44100, old.to(), [&] { ++said; });
    REQUIRE (waitFor ([&] { return said == 2; }));
    loader.cancel();
    loader.request (3, t.path / "short.wav", 44100, next.to(), [&] { ++shortSaid; });
    REQUIRE (next.wait (2));
    CHECK (std::chrono::steady_clock::now() - from < std::chrono::seconds (6));       // neither was read to its end
    CHECK (old.clips.empty());
    CHECK (said == 2);
    CHECK (shortSaid == 0);                                                   // over before a word is worth it
}

TEST_CASE ("loud originals: a file that is not there gives its reason, and one that is away plays from memory with its own level", "[editor][loud][d77]")
{
    svtest::TempDir t;
    const auto f = t.path / "a.wav", away = t.path / "away.wav";
    write (f, tone (0.5, 5.0f));
    Given g;
    en::ClipLoader loader;
    LoudGuard guard;
    loader.request (1, t.path / "none.wav", 44100, g.to());
    REQUIRE (g.wait());
    CHECK (g.clips[0] == nullptr);
    CHECK_FALSE (g.errors[0].empty());
    loader.request (1, f, 44100, g.to());
    REQUIRE (g.wait (2));
    for (int i = 0; i < 2000 && ! loader.cached (1, 44100); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (2));
    fs::rename (f, away);
    loader.request (1, f, 44100, g.to());
    REQUIRE (g.wait (3));
    CHECK (g.clips[2] == g.clips[1]);
    CHECK (guard.look (g.clips[2]) == LoudGuard::Verdict::ask);
}

TEST_CASE ("loud originals: how long a float file waits for its peak", "[editor][loud][d77][print-on-pass]")
{
    svtest::TempDir t;
    for (const double seconds : { 0.5, 5.0, 60.0, 600.0 })
    {
        const auto x = tone (seconds, 0.5f, 2);
        double ms[2] {};
        for (const bool isFloat : { false, true })
        {
            const auto f = t.path / (isFloat ? "f.wav" : "i.wav");
            write (f, x, isFloat, 2);
            Given g;
            en::ClipLoader loader;
            const auto from = std::chrono::steady_clock::now();
            loader.request (1, f, 48000, g.to());
            REQUIRE (g.wait());
            ms[isFloat ? 1 : 0] = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count();
            CHECK (loader.measurements() == (isFloat ? 1 : 0));
        }
        std::printf ("%.1f s stereo, 44.1 to 48 kHz: 16-bit playable after %.1f ms, float after %.1f ms\n", seconds, ms[0], ms[1]);
    }
}
