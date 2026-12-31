#include "sv/engine/Audition.h"
#include <thread>
#include <limits>
#include "sv/audio_io/AudioReader.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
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

/** Size and time of a file, as the library tells a changed file (size_bytes, mtime_ns). size -1: it is not there. */
struct Stamp { std::int64_t size = -1, time = 0; bool operator== (const Stamp&) const = default; };
Stamp stampOf (const std::filesystem::path& p)
{
    std::error_code a, b;
    const auto size = std::filesystem::file_size (p, a);
    const auto time = std::filesystem::last_write_time (p, b);
    if (a || b) return {};
    return { (std::int64_t) size, (std::int64_t) time.time_since_epoch().count() };
}

enum class Range { bounded, measured, watched };
/** What a source's decoded numbers can be. Unknown codecs are watched. */
Range rangeOf (const audio::AudioInfo& i)
{
    if (i.isFloat) return Range::measured;
    for (const char* c : { "pcm_s", "flac", "alac", "mp3", "alaw", "mulaw", "adpcm" }) if (i.codec.rfind (c, 0) == 0) return i.decoder.rfind ("coreaudio", 0) == 0 && i.codec == "mp3" ? Range::watched : Range::bounded;
    return Range::watched;
}

/** The largest |x| of a block. Not a number, or infinite: false. */
bool blockPeak (const float* x, std::size_t n, double& peak)
{
    float top = 0;
    bool finite = true;
    for (std::size_t i = 0; i < n; ++i)
    {
        const float a = std::abs (x[i]);
        finite = finite && a <= std::numeric_limits<float>::max();       // false for NaN too
        top = a > top ? a : top;
    }
    peak = std::max (peak, (double) top);
    return finite;
}

std::shared_ptr<const ClipLevel> levelOf (const std::string& path, Stamp s, double peak, bool notFinite, bool bound)
{
    auto l = std::make_shared<ClipLevel>();
    l->peak = peak; l->notFinite = notFinite; l->bound = bound; l->original = true;
    if (! bound) l->sound = "file " + path + " " + std::to_string (s.size) + " " + std::to_string (s.time) + " " + std::to_string (peak);
    return l;
}
}

void ClipLoader::request (std::int64_t id, std::filesystem::path file, double rate, Callback cb, std::function<void()> onMeasuring)
{
    {
        std::lock_guard<std::mutex> l (m);
        urgent = Job { id, std::move (file), rate, std::move (cb), generation.fetch_add (1) + 1, nowNs(), std::move (onMeasuring) };
        urgentWaiting = true;
    }
    cv.notify_one();
}

void ClipLoader::cancel()
{
    std::lock_guard<std::mutex> l (m);
    urgent.reset();
    urgentWaiting = false;
    generation.fetch_add (1);
}

void ClipLoader::prefetch (std::int64_t id, std::filesystem::path file, double rate)
{
    { std::lock_guard<std::mutex> l (m);
      if (background.size() > 8) background.pop_front();
      background.push_back (Job { id, std::move (file), rate, nullptr, 0, nowNs(), {} }); }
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

std::optional<ClipLoader::Peak> ClipLoader::measure (const Job& job, const std::function<bool()>& superseded, std::string& error, bool& whole)
{
    whole = false;
    const auto began = nowNs();
    bool said = false;
    for (int tries = 0; tries < 3; ++tries)
    {
        Peak p;
        const auto before = stampOf (job.file);
        auto reader = audio::openFile (job.file, &error);
        if (! reader) return std::nullopt;
        const auto info = reader->info();
        const int ch = std::max (1, info.channels);
        if (info.sampleRate <= 0) { error = "invalid sample rate"; return std::nullopt; }
        measured.fetch_add (1);
        constexpr int chunk = 16384;
        std::vector<float> block ((std::size_t) chunk * (std::size_t) ch);
        const std::int64_t limit = (std::int64_t) (maxAuditionSeconds * info.sampleRate);      // what a list plays at most
        std::int64_t read = 0;
        while (read < limit)
        {
            if (superseded()) return std::nullopt;
            const auto got = reader->read (block.data(), std::min<std::int64_t> (chunk, limit - read));
            if (const int d = readDelayMicrosForTests.load()) std::this_thread::sleep_for (std::chrono::microseconds (d));
            if (got <= 0) break;
            read += got;
            if (! blockPeak (block.data(), (std::size_t) got * (std::size_t) ch, p.peak)) { p.notFinite = true; break; }
            if (! said && (double) (nowNs() - began) / 1e6 > sayMeasuringAfterMs) { said = true; if (job.onMeasuring) job.onMeasuring(); }
        }
        if (superseded()) return std::nullopt;
        if (stampOf (job.file) != before) continue;                        // changed meanwhile: again
        p.size = before.size;
        p.time = before.time;
        whole = p.notFinite || info.frames <= 0 || read >= std::min (info.frames, limit);       // a drive that went away reads short
        return p;
    }
    error = "the file keeps changing while it is read";
    return std::nullopt;
}

ClipPtr ClipLoader::load (const Job& job, bool isUrgent, std::string& error, bool& handedOver, bool remeasure, bool& exceeded)
{
    handedOver = exceeded = false;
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
    auto info = reader->info();
    if (info.sampleRate <= 0) { error = "invalid sample rate"; return nullptr; }
    // D-77: how loud it can be is known before a frame of it can be played.
    const auto range = rangeOf (info);
    double allowed = 1;                                             // no block above this is made playable
    if (range == Range::bounded && ! remeasure)
    {
        static const auto fullScale = levelOf ({}, {}, 1, false, true);
        c->level = fullScale;
    }
    else
    {
        if (! isUrgent && info.frames > 0 && (double) info.frames / info.sampleRate > prefetchMaxSeconds) return nullptr;      // as below: do not even measure it
        c->canExceed = true;
        const auto path = pathToUtf8 (job.file);
        auto stamp = stampOf (job.file);
        auto known = peaks.find (path);
        if (known != peaks.end() && (remeasure || known->second.size != stamp.size || known->second.time != stamp.time)) { peaks.erase (known); known = peaks.end(); }
        std::optional<Peak> p;
        if (known != peaks.end()) { known->second.used = ++peakUse; p = known->second; }
        else if (range == Range::measured || remeasure)
        {
            reader.reset();
            bool whole = false;
            p = measure (job, superseded, error, whole);
            if (! p) return nullptr;
            if (whole)
            {
                if (peaks.size() >= peaksKept)                      // the half that was used longest ago goes
                {
                    std::vector<std::uint64_t> uses;
                    for (const auto& [f, q] : peaks) uses.push_back (q.used);
                    std::nth_element (uses.begin(), uses.begin() + (std::ptrdiff_t) (uses.size() / 2), uses.end());
                    std::erase_if (peaks, [middle = uses[uses.size() / 2]] (const auto& q) { return q.second.used < middle; });
                }
                p->used = ++peakUse;
                peaks[path] = *p;
            }
            stamp = { p->size, p->time };
            if (! p->notFinite)
            {
                reader = audio::openFile (job.file, &error);
                if (! reader) return nullptr;
                info = reader->info();
                if (info.sampleRate <= 0) { error = "invalid sample rate"; return nullptr; }
            }
        }
        c->fileSize = stamp.size;
        c->fileTime = stamp.time;
        c->level = p ? levelOf (path, stamp, p->peak, p->notFinite, false) : levelOf (path, stamp, unmeasuredPeak, false, true);
        allowed = std::max (unmeasuredPeak, p ? p->peak * 1.001 : 0.0);      // a system decoder need not repeat its last digits
        if (p && p->notFinite) { c->channels = std::max (1, info.channels); c->timing.firstReadyNs = nowNs(); c->timing.completedNs = c->timing.firstReadyNs; return c; }      // no frame of it
    }
    const int ch = std::max (1, info.channels);
    c->channels = ch;
    /** False: the block holds what the level does not say, so it is not to be heard. */
    auto asKnown = [&] (const float* x, std::int64_t frames)
    {
        if (! c->canExceed) return true;
        double peak = 0;
        return blockPeak (x, (std::size_t) frames * (std::size_t) ch, peak) && peak <= allowed;
    };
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
            if (! asKnown (block.data(), got)) { exceeded = true; return nullptr; }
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
        if (! asKnown (block.data(), got)) exceeded = true;
        else { consumed += got; feed (block.data(), (int) got, false); }
        if (exceeded || superseded())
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
        if (ClipPtr hit = cached (job.id, job.rate))
        {
            // a file that is not there now plays from memory, as every clip does: its level is that of exactly this sound
            const auto now = hit->canExceed ? stampOf (job.file) : Stamp {};
            if (now.size < 0 || now == Stamp { hit->fileSize, hit->fileTime }) { if (job.cb && generation.load() == job.generation) job.cb (hit, {}); continue; }
            std::lock_guard<std::mutex> l (m);
            cache.remove (hit);
        }
        std::string error;
        bool handedOver = false, exceeded = false;
        ClipPtr clip = load (job, isUrgent, error, handedOver, false, exceeded);
        if (exceeded && job.cb && generation.load() == job.generation)
        {
            // what was handed over has ended before that block; now the measured clip, for the question
            clip = load (job, isUrgent, error, handedOver, true, exceeded);
            if (exceeded && ! handedOver) { clip = nullptr; error = "the file keeps changing while it is read"; }
        }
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
