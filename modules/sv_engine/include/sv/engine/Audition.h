#pragma once
// Real-time audition engine (§13, R-13.1, rule 3). The audio thread never allocates, frees, locks or
// touches disk: clips are decoded and converted to the device rate on a loader thread, handed over
// through a wait-free queue, and returned through a second queue to be released off the audio thread.
// Switching samples cross-fades the outgoing sound with an equal-power curve over declickMs.
#include "sv/core/SpscQueue.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace sv::engine {

/** How a clip was loaded, for the selection-to-sound breakdown (SV-R18). steady_clock nanoseconds;
    every field except completedNs is written before the clip is handed over. */
struct LoadTiming
{
    std::int64_t requestedNs = 0, startedNs = 0, openedNs = 0, firstReadyNs = 0;
    std::atomic<std::int64_t> completedNs { 0 };
    std::string extension;
    double sourceSeconds = -1;      // from the header; -1 unknown
    bool progressive = false;       // playback started before the whole clip was decoded
    bool lengthFromBound = false;   // the length was an upper bound (MP3), not the header's (SV-R18)
};

/** An allocator whose resize() leaves new elements uninitialised (default-initialised). A clip's
    buffer is sized once for the whole sound and then written by the loader; zero-filling it first
    cost about 0.1 s for a 10-minute stereo clip before the first block could play (SV-R18, round 5).
    Nothing reads a frame before the loader has written it: the audio thread reads only below
    readyFrames/endFrames, which are published after the frames are written. */
template <typename T>
struct DefaultInitAllocator : std::allocator<T>
{
    template <typename U> struct rebind { using other = DefaultInitAllocator<U>; };
    DefaultInitAllocator() noexcept = default;
    template <typename U> DefaultInitAllocator (const DefaultInitAllocator<U>&) noexcept {}
    template <typename U> void construct (U* p) noexcept (std::is_nothrow_default_constructible_v<U>) { ::new (static_cast<void*> (p)) U; }
    template <typename U, typename... A> void construct (U* p, A&&... a) { ::new (static_cast<void*> (p)) U (std::forward<A> (a)...); }
};
template <typename T, typename U>
bool operator== (const DefaultInitAllocator<T>&, const DefaultInitAllocator<U>&) noexcept { return true; }
template <typename T, typename U>
bool operator!= (const DefaultInitAllocator<T>&, const DefaultInitAllocator<U>&) noexcept { return false; }

using ClipSamples = std::vector<float, DefaultInitAllocator<float>>;

struct AudioClip
{
    std::int64_t sampleId = 0;
    double sampleRate = 0;            // equals the device rate once prepared
    int channels = 0;
    ClipSamples samples;              // interleaved; sized before publication and filled progressively
    /** Frames decoded so far (-1 = all). The audio thread reads only below this mark (SV-R18). */
    std::atomic<std::int64_t> readyFrames { -1 };
    /** Where playback ends when a load was abandoned or the file was shorter than its header (-1 = the whole buffer). */
    std::atomic<std::int64_t> endFrames { -1 };
    bool limitedForAudition = false;  // longer than the audition limit: only the start was loaded
    /** The load read the file to its end (or the audition limit), as opposed to being abandoned part
        way. Set by the loader before the final publication; never read by the audio thread. A clip
        sized from a length bound (MP3) ends before its buffer and is still complete (SV-R18). */
    bool fullyLoaded = false;
    LoadTiming timing;
    std::int64_t capacityFrames() const { return channels > 0 ? (std::int64_t) samples.size() / channels : 0; }
    std::int64_t frames() const { const auto e = endFrames.load (std::memory_order_acquire); return e >= 0 ? std::min (e, capacityFrames()) : capacityFrames(); }
    std::int64_t available() const { const auto r = readyFrames.load (std::memory_order_acquire); return r < 0 ? frames() : std::min (r, frames()); }
};
using ClipPtr = std::shared_ptr<const AudioClip>;

class AuditionEngine
{
public:
    static constexpr double declickMs = 5.0;
    static constexpr int maxVoices = 4;

    AuditionEngine();
    ~AuditionEngine();

    /** Message thread, while audio is stopped. */
    void prepare (double deviceRate, int maxBlockSize);
    double deviceRate() const { return rate; }

    // ---- message thread (wait-free) -----------------------------------------------------------
    void play (ClipPtr clip, bool loop, std::int64_t startFrame = 0);
    void stop();
    void setLoop (bool loop) { loopFlag.store (loop); }
    void setVolume (float linearGain) { targetGain.store (linearGain); }
    /** Releases clips the audio thread has finished with. Call regularly (e.g. from a 30 Hz timer). */
    void collectGarbage();

    // ---- audio thread -------------------------------------------------------------------------
    void process (float* const* out, int numChannels, int numFrames) noexcept;

    // ---- state for the UI (atomics) -----------------------------------------------------------
    bool isPlaying() const { return playing.load(); }
    std::int64_t playingSampleId() const { return playingId.load(); }
    std::int64_t positionFrames() const { return position.load(); }
    std::int64_t lengthFrames() const { return length.load(); }
    /** How many clips the audio thread has started, and the steady_clock time (ns since its epoch)
        of the most recent start: the moment the first block containing that clip was rendered. */
    std::uint64_t clipsStarted() const { return startedCount.load(); }
    /** Progressive-playback underruns (round 4, Q4): times playback caught up with the loader and
        went silent (after a fade-down), and times the low watermark started a fade-down at all
        (some recover before reaching silence). Counted on the audio thread with atomics only. */
    std::uint64_t underruns() const { return underrunCount.load(); }
    std::uint64_t lowWatermarkEvents() const { return lowWaterCount.load(); }
    static constexpr double underrunRampMs = 3.0;      // fade-down and fade-up (2-5 ms window)
    static constexpr double underrunRecoverMs = 20.0;  // audio buffered ahead before playing resumes
    std::int64_t lastStartNanos() const { return startedAtNanos.load(); }

private:
    struct Command
    {
        enum class Type { none, play, stop } type = Type::none;
        ClipPtr clip;
        bool loop = false;
        std::int64_t start = 0;
    };
    struct Voice
    {
        ClipPtr clip;                 // ownership parked here; moved to the retire queue when done
        const AudioClip* raw = nullptr;
        std::int64_t pos = 0;
        float gain = 1, step = 0;     // cross-fade gain and per-frame change (equal-power via phase)
        float phase = 1;              // 0..1 along the fade curve
        int fade = 0;                 // +1 fading in, -1 fading out, 0 steady
        bool loop = false, active = false, primary = false;
        int under = 0;                // underrun state: 0 steady, 1 fading down, 2 held (silent), 3 fading up
        float underGain = 1;          // 0..1 underrun ramp
    };
    void startVoice (Command& c) noexcept;
    void retire (Voice& v) noexcept;
    void retireClip (ClipPtr&& c) noexcept;

    double rate = 48000;
    int fadeFrames = 240;
    int rampFrames = 144, recoverFrames = 1104;   // set by prepare()
    std::atomic<std::uint64_t> underrunCount { 0 }, lowWaterCount { 0 };
    SpscQueue<Command> commands { 64 };
    SpscQueue<ClipPtr> retired { 1024 };
    // Audio-thread overflow for retired clips when the UI has not collected for a long time; retried
    // every block, so a last reference is never dropped on the audio thread.
    static constexpr int overflowSize = 256;
    ClipPtr overflow[overflowSize];
    int overflowCount = 0;
    Voice voices[maxVoices];
    std::atomic<bool> loopFlag { false }, playing { false };
    std::atomic<float> targetGain { 1.0f };
    float currentGain = 1.0f;
    std::atomic<std::int64_t> playingId { 0 }, position { 0 }, length { 0 };
    std::atomic<std::uint64_t> startedCount { 0 };
    std::atomic<std::int64_t> startedAtNanos { 0 };
};

/** Decodes and converts clips to the device rate on a background thread, with a small cache so
    re-auditioning and arrow-key browsing are immediate. */
/** Decodes and converts clips on its own thread. Long files start playing after the first part is
    decoded and keep loading while they play; a newer request abandons the current load (SV-R18). */
class ClipLoader
{
public:
    using Callback = std::function<void (ClipPtr clip, std::string error)>;
    static constexpr double maxAuditionSeconds = 600;     // longer files are auditioned for their first 10 minutes
    static constexpr double startAfterSeconds = 0.25;     // playback may start once this much is ready
    static constexpr double prefetchMaxSeconds = 30;      // neighbours are prefetched only when short
    static constexpr std::size_t cacheBytes = 512u << 20; // cache budget; larger clips are never cached
    /** Tests only (round 6): fill each new buffer with NaN before loading, so a frame read before the
        loader has written it would show; and wait this long after each block read (slow storage). */
    static inline std::atomic<bool> poisonUnwrittenForTests { false };
    static inline std::atomic<int> readDelayMicrosForTests { 0 };
    explicit ClipLoader (std::size_t cacheClips = 24);
    ~ClipLoader();
    /** Most recent request wins; older pending requests are dropped (fast browsing). */
    void request (std::int64_t sampleId, std::filesystem::path file, double deviceRate, Callback onReady);
    /** Decode into the cache without playing (neighbours of the selection). */
    void prefetch (std::int64_t sampleId, std::filesystem::path file, double deviceRate);
    ClipPtr cached (std::int64_t sampleId, double deviceRate);
    void clear();
private:
    struct Job { std::int64_t id; std::filesystem::path file; double rate; Callback cb; std::uint64_t generation = 0; std::int64_t requestedNs = 0; };
    void run();
    ClipPtr load (const Job& job, bool urgent, std::string& error, bool& handedOver);
    void addToCache (const ClipPtr& clip);
    std::atomic<std::uint64_t> generation { 0 };
    std::atomic<bool> urgentWaiting { false };
    std::mutex m;
    std::condition_variable cv;
    std::optional<Job> urgent;
    std::deque<Job> background;
    std::list<ClipPtr> cache;
    std::size_t capacity;
    std::atomic<bool> stopping { false };
    std::thread thread;
};

/** High-quality sample-rate conversion (r8brain, ADR-0004) used when preparing clips. */
std::vector<float> resampleInterleaved (const std::vector<float>& in, int channels, double fromRate, double toRate);

} // namespace sv::engine
