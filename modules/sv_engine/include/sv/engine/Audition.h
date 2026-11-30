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
#include <vector>

namespace sv::engine {

struct AudioClip
{
    std::int64_t sampleId = 0;
    double sampleRate = 0;            // equals the device rate once prepared
    int channels = 0;
    std::vector<float> samples;       // interleaved
    std::int64_t frames() const { return channels > 0 ? (std::int64_t) samples.size() / channels : 0; }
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
    };
    void startVoice (Command& c) noexcept;
    void retire (Voice& v) noexcept;
    void retireClip (ClipPtr&& c) noexcept;

    double rate = 48000;
    int fadeFrames = 240;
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
class ClipLoader
{
public:
    using Callback = std::function<void (ClipPtr clip, std::string error)>;
    explicit ClipLoader (std::size_t cacheClips = 24);
    ~ClipLoader();
    /** Most recent request wins; older pending requests are dropped (fast browsing). */
    void request (std::int64_t sampleId, std::filesystem::path file, double deviceRate, Callback onReady);
    /** Decode into the cache without playing (neighbours of the selection). */
    void prefetch (std::int64_t sampleId, std::filesystem::path file, double deviceRate);
    ClipPtr cached (std::int64_t sampleId, double deviceRate);
    void clear();
private:
    struct Job { std::int64_t id; std::filesystem::path file; double rate; Callback cb; };
    void run();
    std::mutex m;
    std::condition_variable cv;
    std::optional<Job> urgent;
    std::deque<Job> background;
    std::list<ClipPtr> cache;
    std::size_t capacity;
    bool stopping = false;
    std::thread thread;
};

/** High-quality sample-rate conversion (r8brain, ADR-0004) used when preparing clips. */
std::vector<float> resampleInterleaved (const std::vector<float>& in, int channels, double fromRate, double toRate);

} // namespace sv::engine
