#include "sv/engine/Audition.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/core/Log.h"
#include <CDSPResampler.h>
#include <cmath>

namespace sv::engine {

std::vector<float> resampleInterleaved (const std::vector<float>& in, int channels, double from, double to)
{
    if (channels <= 0 || in.empty() || std::abs (from - to) < 1e-9) return in;
    const int frames = (int) (in.size() / (std::size_t) channels);
    const int outFrames = (int) std::ceil ((double) frames * to / from);
    std::vector<float> out ((std::size_t) outFrames * (std::size_t) channels);
    std::vector<double> src ((std::size_t) frames), dst ((std::size_t) outFrames);
    for (int c = 0; c < channels; ++c)
    {
        for (int i = 0; i < frames; ++i) src[(std::size_t) i] = in[(std::size_t) i * (std::size_t) channels + (std::size_t) c];
        r8b::CDSPResampler24 rs (from, to, frames);     // 24-bit quality profile; oneshot() removes the latency
        rs.oneshot (src.data(), frames, dst.data(), outFrames);
        for (int i = 0; i < outFrames; ++i) out[(std::size_t) i * (std::size_t) channels + (std::size_t) c] = (float) dst[(std::size_t) i];
    }
    return out;
}

ClipLoader::ClipLoader (std::size_t n) : capacity (std::max<std::size_t> (1, n)) { thread = std::thread ([this] { run(); }); }
ClipLoader::~ClipLoader()
{
    { std::lock_guard<std::mutex> l (m); stopping = true; }
    cv.notify_all();
    thread.join();
}

void ClipLoader::request (std::int64_t id, std::filesystem::path file, double rate, Callback cb)
{
    { std::lock_guard<std::mutex> l (m); urgent = Job { id, std::move (file), rate, std::move (cb) }; }
    cv.notify_one();
}

void ClipLoader::prefetch (std::int64_t id, std::filesystem::path file, double rate)
{
    { std::lock_guard<std::mutex> l (m);
      if (background.size() > 8) background.pop_front();
      background.push_back (Job { id, std::move (file), rate, nullptr }); }
    cv.notify_one();
}

ClipPtr ClipLoader::cached (std::int64_t id, double rate)
{
    std::lock_guard<std::mutex> l (m);
    for (auto it = cache.begin(); it != cache.end(); ++it)
        if ((*it)->sampleId == id && std::abs ((*it)->sampleRate - rate) < 1e-6)
        {
            auto c = *it;
            cache.erase (it);
            cache.push_front (c);    // most recently used first
            return c;
        }
    return nullptr;
}

void ClipLoader::clear() { std::lock_guard<std::mutex> l (m); cache.clear(); }

void ClipLoader::run()
{
    for (;;)
    {
        Job job;
        {
            std::unique_lock<std::mutex> l (m);
            cv.wait (l, [&] { return stopping || urgent || ! background.empty(); });
            if (stopping) return;
            if (urgent) { job = std::move (*urgent); urgent.reset(); }
            else { job = std::move (background.front()); background.pop_front(); }
        }
        ClipPtr clip = cached (job.id, job.rate);
        std::string error;
        if (! clip)
        {
            auto decoded = audio::decodeFile (job.file, &error);
            if (decoded)
            {
                auto c = std::make_shared<AudioClip>();
                c->sampleId = job.id;
                c->channels = decoded->info.channels;
                c->sampleRate = job.rate;
                c->samples = resampleInterleaved (decoded->samples, decoded->info.channels, decoded->info.sampleRate, job.rate);
                clip = c;
                std::lock_guard<std::mutex> l (m);
                cache.push_front (clip);
                while (cache.size() > capacity) cache.pop_back();
            }
            else log::warning ("audition: cannot load " + job.file.string() + ": " + error);
        }
        if (job.cb) job.cb (clip, error);
    }
}

} // namespace sv::engine
