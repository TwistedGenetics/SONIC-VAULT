// ADR-0039 under ThreadSanitizer (run_tsan.sh): a device thread whose number of channels changes, now and then with prepare() as a device does it, while
// another thread plays, exchanges, plays notes, stops, changes the volume and collects. ThreadSanitizer reports; this program only drives it.
// prepare() is called on the device thread between two blocks: JUCE calls audioDeviceAboutToStart when no callback runs.
#include "sv/engine/Audition.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>
using namespace sv::engine;
static ClipPtr clip (std::int64_t id, int channels, int frames)
{
    auto c = std::make_shared<AudioClip>(); c->sampleId = id; c->sampleRate = 48000; c->channels = channels; c->samples.resize ((std::size_t) (frames * channels));
    for (std::size_t i = 0; i < c->samples.size(); ++i) c->samples[i] = (float) (0.3 * std::sin (0.05 * (double) i));
    return c;
}
int main()
{
    AuditionEngine e; e.prepare (48000, 256);
    std::atomic<bool> stop { false }; std::atomic<int> blocks { 0 }, bad { 0 };
    std::thread device ([&]
    {
        std::vector<float> l (6000), r (6000);
        for (int k = 0; ! stop; ++k)
        {
            const int n = k / 5 % 2 + 1, frames = k % 50 == 0 ? 6000 : 256; float* out[2] { l.data(), n > 1 ? r.data() : nullptr };
            if (k % 25 == 0) e.prepare (k % 50 ? 44100 : 48000, frames);
            e.process (out, n, frames);
            for (int i = 0; i < frames; ++i) if (! std::isfinite (l[(std::size_t) i]) || std::abs (l[(std::size_t) i]) > 20) ++bad;
            ++blocks; std::this_thread::sleep_for (std::chrono::microseconds (100));
        }
    });
    for (int k = 0; k < 4000; ++k)
    {
        const auto c = clip (k + 1, 1 + k % 2, 300 + k % 7 * 900);
        if (k % 3 == 0) e.play (c, k % 2 == 0); else if (k % 3 == 1) e.exchange (c, true, 10); else (void) e.noteOn (k % 20, c, 0.3f, k % 5 == 0);
        if (k % 13 == 0) e.stop();
        if (k % 7 == 0) e.noteOff (k % 20);
        if (k % 97 == 0) e.allNotesOff();
        e.setVolume ((float) (k % 10) / 10); (void) e.isPlaying(); (void) e.positionFrames(); (void) e.notesSounding(); e.collectGarbage();
        std::this_thread::sleep_for (std::chrono::microseconds (300));
    }
    stop = true; device.join(); e.collectGarbage();
    std::printf ("%d blocks on changing outputs, %d samples not as they may be\n", blocks.load(), bad.load());
    return bad == 0 && blocks > 100 ? 0 : 1;
}
