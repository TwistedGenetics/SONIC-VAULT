#include "sv/engine/Audition.h"
#include <thread>
#include <limits>
#include "sv/audio_io/AudioReader.h"
#include "sv/core/Log.h"
#include <CDSPResampler.h>
#include <algorithm>
#include <chrono>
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
    if (const auto seams = seamsForTests; seams && seams->destructionBegun) seams->destructionBegun();
    thread.join();
}

namespace {
std::int64_t nowNs() { return (std::int64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count(); }
}

void ClipLoader::request (std::int64_t id, std::filesystem::path file, double rate, Callback cb)
{
    {
        std::lock_guard<std::mutex> l (m);
        urgent = Job { id, std::move (file), rate, std::move (cb), generation.fetch_add (1) + 1, nowNs() };
        urgentWaiting = true;
    }
    cv.notify_one();
}

void ClipLoader::prefetch (std::int64_t id, std::filesystem::path file, double rate)
{
    { std::lock_guard<std::mutex> l (m);
      if (background.size() > 8) background.pop_front();
      background.push_back (Job { id, std::move (file), rate, nullptr, 0, nowNs() }); }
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

void ClipLoader::addToCache (const ClipPtr& clip)
{
    const std::size_t bytes = clip->samples.size() * sizeof (float);
    if (bytes > cacheBytes / 8) return;                       // long clips are reloaded, not cached
    std::lock_guard<std::mutex> l (m);
    cache.push_front (clip);
    std::size_t total = 0, kept = 0;
    for (auto it = cache.begin(); it != cache.end(); )
    {
        total += (*it)->samples.size() * sizeof (float);
        if (++kept > capacity || total > cacheBytes) it = cache.erase (it); else ++it;
    }
}

ClipPtr ClipLoader::load (const Job& job, bool isUrgent, std::string& error, bool& handedOver)
{
    handedOver = false;
    loadsBegunForTests.fetch_add (1);
    const auto seams = seamsForTests;   // tests only; null in the app
    if (seams && seams->loadBegun) seams->loadBegun (job.id);
    int blocksRead = 0;
    // A newer request makes this load obsolete: the urgent one by generation, a prefetch by any request.
    auto superseded = [&] { return stopping || (isUrgent ? generation.load() != job.generation : urgentWaiting.load()); };
    auto c = std::make_shared<AudioClip>();
    c->sampleId = job.id;
    c->sampleRate = job.rate;
    c->timing.requestedNs = job.requestedNs;
    c->timing.startedNs = nowNs();
    c->timing.extension = job.file.has_extension() ? job.file.extension().string().substr (1) : std::string();
    auto reader = audio::openFile (job.file, &error);
    c->timing.openedNs = nowNs();
    if (! reader) return nullptr;
    const auto info = reader->info();
    const int ch = std::max (1, info.channels);
    c->channels = ch;
    if (info.sampleRate <= 0) { error = "invalid sample rate"; return nullptr; }
    // SV-R18: a stream whose exact length is known only after decoding (MP3) still loads
    // progressively, into a buffer sized from the reader's upper bound; playback ends where the
    // decoded audio ends. Only a reader with no bound at all decodes everything before playing.
    const std::int64_t knownFrames = info.frames > 0 ? info.frames : reader->framesUpperBound();
    c->timing.lengthFromBound = info.frames <= 0 && knownFrames > 0;
    c->timing.sourceSeconds = knownFrames > 0 ? (double) knownFrames / info.sampleRate : -1;   // approximate when from a bound
    if (! isUrgent && (knownFrames <= 0 || c->timing.sourceSeconds > prefetchMaxSeconds)) return nullptr;   // prefetch short sounds only

    const double ratio = job.rate / info.sampleRate;
    const bool convert = std::abs (ratio - 1.0) > 1e-9;
    const std::int64_t limitIn = (std::int64_t) (maxAuditionSeconds * info.sampleRate);
    constexpr int chunk = 16384;
    std::vector<float> block ((std::size_t) chunk * (std::size_t) ch);

    if (knownFrames <= 0)
    {
        // Length unknown before decoding (rare): decode up to the limit, then convert in one pass.
        std::vector<float> all;
        std::int64_t total = 0;
        for (std::int64_t got; total < limitIn && (got = reader->read (block.data(), chunk)) > 0; total += got)
        {
            all.insert (all.end(), block.begin(), block.begin() + got * ch);
            if (superseded()) return nullptr;
        }
        c->limitedForAudition = total >= limitIn;
        const auto converted = resampleInterleaved (all, ch, info.sampleRate, job.rate);
        c->samples.assign (converted.begin(), converted.end());
        c->fullyLoaded = true;
        c->timing.firstReadyNs = nowNs();
        c->timing.completedNs = c->timing.firstReadyNs;
        return c;
    }

    const std::int64_t inFrames = std::min (knownFrames, limitIn);
    c->limitedForAudition = info.frames > limitIn;                     // a bound alone does not say the file is longer
    const std::int64_t outFrames = convert ? (std::int64_t) std::ceil ((double) inFrames * ratio) : inFrames;
    c->samples.resize ((std::size_t) outFrames * (std::size_t) ch);   // sized once: the audio thread never sees a reallocation
    if (poisonUnwrittenForTests) std::fill (c->samples.begin(), c->samples.end(), std::numeric_limits<float>::quiet_NaN());
    c->readyFrames.store (0, std::memory_order_release);

    std::vector<std::unique_ptr<r8b::CDSPResampler24>> rs;
    if (convert) for (int k = 0; k < ch; ++k) rs.push_back (std::make_unique<r8b::CDSPResampler24> (info.sampleRate, job.rate, chunk));
    std::vector<double> in ((std::size_t) chunk, 0.0);
    std::vector<std::int64_t> written ((std::size_t) ch, 0);
    std::int64_t consumed = 0, ready = 0;
    const std::int64_t startAfter = std::min<std::int64_t> (outFrames, (std::int64_t) (startAfterSeconds * job.rate));
    Callback cb = job.cb;

    auto publish = [&] (std::int64_t frames)
    {
        ready = frames;
        c->readyFrames.store (ready, std::memory_order_release);
        if (! handedOver && ready >= startAfter && cb && ready < outFrames)
        {
            c->timing.firstReadyNs = nowNs();
            c->timing.progressive = true;
            handedOver = true;
            cb (c, {});        // playback starts while the rest loads
        }
    };
    auto feed = [&] (const float* src, int n, bool zeros)
    {
        if (! convert)
        {
            if (src == nullptr) return;
            std::copy (src, src + (std::size_t) n * (std::size_t) ch, c->samples.begin() + (std::ptrdiff_t) (ready * ch));
            publish (ready + n);
            return;
        }
        for (int k = 0; k < ch; ++k)
        {
            if (zeros) std::fill (in.begin(), in.begin() + n, 0.0);
            else for (int i = 0; i < n; ++i) in[(std::size_t) i] = src[(std::size_t) i * (std::size_t) ch + (std::size_t) k];
            double* out = nullptr;
            const int produced = rs[(std::size_t) k]->process (in.data(), n, out);
            auto& w = written[(std::size_t) k];
            const int use = (int) std::min<std::int64_t> (produced, outFrames - w);
            for (int i = 0; i < use; ++i) c->samples[(std::size_t) (w + i) * (std::size_t) ch + (std::size_t) k] = (float) out[i];
            w += use;
        }
        publish (*std::min_element (written.begin(), written.end()));
    };

    while (consumed < inFrames)
    {
        const auto got = reader->read (block.data(), (std::int64_t) std::min<std::int64_t> (chunk, inFrames - consumed));
        if (const int d = readDelayMicrosForTests.load()) std::this_thread::sleep_for (std::chrono::microseconds (d));
        if (got <= 0) break;
        if (seams && seams->blockRead) seams->blockRead (job.id, ++blocksRead);
        consumed += got;
        feed (block.data(), (int) got, false);
        if (superseded())
        {
            c->endFrames.store (ready, std::memory_order_release);     // what is loaded plays; nothing more
            c->readyFrames.store (-1, std::memory_order_release);
            return c;
        }
    }
    // The file may hold less than its header said; play exactly what it holds.
    const std::int64_t expected = convert ? std::min (outFrames, (std::int64_t) std::ceil ((double) consumed * ratio)) : consumed;
    for (int guard = 0; convert && ready < expected && guard < 1024; ++guard) feed (nullptr, chunk, true);   // flush the filters
    if (expected < outFrames)
    {
        c->endFrames.store (expected, std::memory_order_release);
        c->shorterThanHeader = info.frames > 0;       // a length from a bound (MP3) may be longer than the audio: that clip is whole
    }
    c->fullyLoaded = true;
    c->readyFrames.store (-1, std::memory_order_release);
    c->timing.completedNs = nowNs();
    if (! handedOver) c->timing.firstReadyNs = c->timing.completedNs;
    return c;
}

void ClipLoader::run()
{
    for (;;)
    {
        Job job;
        bool isUrgent = false;
        {
            std::unique_lock<std::mutex> l (m);
            cv.wait (l, [&] { return stopping || urgent || ! background.empty(); });
            if (stopping) return;
            if (urgent) { job = std::move (*urgent); urgent.reset(); urgentWaiting = false; isUrgent = true; }
            else { job = std::move (background.front()); background.pop_front(); }
        }
        if (ClipPtr hit = cached (job.id, job.rate)) { if (job.cb) job.cb (hit, {}); continue; }
        std::string error;
        bool handedOver = false;
        ClipPtr clip = load (job, isUrgent, error, handedOver);
        if (clip)
        {
            const bool complete = clip->readyFrames.load() < 0 && (clip->endFrames.load() < 0 || clip->frames() > 0);
            const bool abandoned = isUrgent ? generation.load() != job.generation : false;
            if (complete && ! abandoned && clip->fullyLoaded && ! clip->shorterThanHeader) addToCache (clip);
            if (job.cb && ! handedOver && ! abandoned) job.cb (clip, error);
        }
        else if (! error.empty())
        {
            log::warning ("audition: cannot load " + job.file.string() + ": " + error);
            if (job.cb) job.cb (nullptr, error);
        }
        if (const auto seams = seamsForTests; seams && seams->loadEnded) seams->loadEnded (job.id);   // tests only
    }
}

} // namespace sv::engine
