// D-77 (Review 14, ruling 1): an original file played from a list is asked about before it is heard when it is very loud. The loader measures it first.
#include "EffectTestSupport.h"
#include "sv/editor/LoudGuard.h"
#include "sv/engine/Audition.h"
#include <condition_variable>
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
