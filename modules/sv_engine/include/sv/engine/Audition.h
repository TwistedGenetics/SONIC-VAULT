#pragma once
// Real-time audition engine (§13, R-13.1, rule 3). The audio thread never allocates, frees, locks or
// touches disk: clips are decoded and converted to the device rate on a loader thread, handed over
// through a wait-free queue, and returned through a second queue to be released off the audio thread.
// Switching samples cross-fades the outgoing sound with an equal-power curve over declickMs. Only an exchange for another
// render of the same sound at the same place, which the caller declares, uses an equal-gain curve (ADR-0038). When the new render has another
// length, start or speed (pitch, crop, A/B), the audio thread works out the same place of the source itself (ADR-0042).
#include "sv/core/SpscQueue.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <map>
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

/** Which part of which sound a clip holds (ADR-0042): its frame p is the frame start + p * step of the source; step is negative when it plays
    backwards. Written before the clip is handed over, only read afterwards.
    A break fitted to a tempo by slices is not one straight line: with `pieces` each slice has its own place (Review 12), and `start` is not used. Reading takes no lock and no memory; the
    pieces go with the clip, never on the audio thread. */
struct Timeline
{
    /** One slice. In frames of the clip: where its slot starts and how long the slot is. In frames of the source: where the slice starts and how long it is. */
    struct Piece
    {
        double at = 0, slot = 0, source = 0, holds = 0;
        bool operator== (const Piece&) const = default;
    };
    const void* source = nullptr;     // what the clip was rendered from: compared, never followed; null = not known
    double start = 0, step = 1;
    std::shared_ptr<const std::vector<Piece>> pieces {};   // ascending in both; null = one straight line
    /** The source's frame at frame `pos` of the clip. In the silence behind a slice: the slice's end, which is where the next one starts. */
    double at (double pos) const noexcept
    {
        if (pieces == nullptr || pieces->empty()) return start + pos * step;
        const auto& p = *std::prev (std::upper_bound (pieces->begin() + 1, pieces->end(), pos, [] (double v, const Piece& q) { return v < q.at; }));
        if (&p == &pieces->back() && pos >= p.at + p.slot) return p.source + p.holds + (pos - p.at - p.slot) * step;      // beyond the end
        return p.source + std::min ((pos - p.at) * step, p.holds);
    }
    /** The clip's frame that holds the source's frame `from`. What a shorter slot cuts away is at the slot's end, where the next slice starts. step must not be 0. */
    double placeOf (double from) const noexcept
    {
        if (pieces == nullptr || pieces->empty()) return (from - start) / step;
        const auto& p = *std::prev (std::upper_bound (pieces->begin() + 1, pieces->end(), from, [] (double v, const Piece& q) { return v < q.source; }));
        if (&p == &pieces->back() && from >= p.source + p.holds) return p.at + p.slot + (from - p.source - p.holds) / step;
        return p.at + std::min ((from - p.source) / step, p.slot);
    }
    bool operator== (const Timeline& o) const noexcept
    {
        return source == o.source && start == o.start && step == o.step && (pieces == o.pieces || (pieces != nullptr && o.pieces != nullptr && *pieces == *o.pieces));
    }
};

using ClipSamples = std::vector<float, DefaultInitAllocator<float>>;

/** How loud what a clip was made from is (D-74): measured where the clip is made, never by the audio thread and never read by it. `sound` names the finished
    render completely (the same name is the same sound); the peak is the SAMPLE peak of that render, before it was brought to the device's rate. */
struct ClipLevel
{
    std::string sound;
    double peak = 0;                  // the largest |sample|, linear
    bool notFinite = false;           // a value that is not a number: the peak means nothing
    bool original = false;            // the decoded source, nothing applied
    bool bound = false;               // not measured: nothing that is played is above `peak` (ClipLoader)
};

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
    /** The file gave fewer frames than its header promised (Stream 1, D-53). What was read plays, but the clip is not
        kept as the file's audio: a file on a drive that went away reads short in exactly this way, and it must load
        whole once the drive is back. The reader does not tell an error from the end, so every such clip is read again
        when it is next asked for. Never read by the audio thread. */
    bool shorterThanHeader = false;
    /** ClipLoader, D-77: the source's numbers can exceed full scale (32- or 64-bit float, or a lossy decoder's), and what the file was when it was
        read. Such a clip is given out again only after its file was looked at (request()), not straight from cached(). */
    bool canExceed = false;
    std::int64_t fileSize = -1, fileTime = 0;
    Timeline timeline;
    std::shared_ptr<const ClipLevel> level;   // null: not measured. Written before the clip is handed over; not for the audio thread
    LoadTiming timing;
    std::int64_t capacityFrames() const { return channels > 0 ? (std::int64_t) samples.size() / channels : 0; }
    std::int64_t frames() const { const auto e = endFrames.load (std::memory_order_acquire); return e >= 0 ? std::min (e, capacityFrames()) : capacityFrames(); }
    std::int64_t available() const { const auto r = readyFrames.load (std::memory_order_acquire); return r < 0 ? frames() : std::min (r, frames()); }
};
using ClipPtr = std::shared_ptr<const AudioClip>;

/** What left the engine, measured on the finished output: after every voice, note, exchange, the volume and the fold to one channel (D-73, Review 12
    section 4). It is the SAMPLE peak: what a converter makes between two samples (the true peak) can be higher and is not measured. Nor is what the
    system's mixer, the driver or the device does with it: "over" means over 0 dBFS here, never "the device clipped". */
struct OutputReport
{
    std::uint64_t over = 0;           // finite samples with |x| > 1, all channels together. Exactly 1 (0 dBFS) is not over
    std::uint64_t notFinite = 0;      // never expected; counted apart, so that it can neither pass for quiet nor for a level
    float peak = 0;                   // the largest finite |x|; 0: only silence was put out
};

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
    /** Replaces the sound that plays by another render of the SAME sound, from the same place (ADR-0038: the sample editor,
        while a gain, a width, a fade, an equaliser or a vintage stage changes). The two add up as one signal, so their
        gains add up to 1; the equal-power curve of play() would swell what they share by 3 dB. The caller says so; the
        engine does not guess. The audio thread takes the place from the sound it replaces, so not a frame is repeated or left
        out; startFrame is used only when nothing plays (then it is play()). A sound still in play()'s own fade keeps that curve. */
    void exchange (ClipPtr clip, bool loop, std::int64_t startFrame);
    /** Which place of the new clip belongs to the place that sounds: the same place of the source, or the same time from the clip's start. */
    enum class Place { source, time };
    enum class Curve { equalPower, equalGain };
    /** ADR-0042: replaces the sound that plays by another render of the same source, of any length, start or speed. The audio thread takes the place
        from the voice that sounds, at the moment of the exchange, so nothing is repeated or left out. A place that the new clip does not have
        (it was cropped away) gives its beginning, with the sample's own attack. When nothing plays any more, or another sound does, the clip is
        dropped: an exchange never starts a sound. `curve`: equal gain for two renders that carry the same signal there. */
    void exchangeAtPlace (ClipPtr clip, bool loop, Place place, Curve curve);
    void stop();
    void setLoop (bool loop) { loopFlag.store (loop); }
    void setVolume (float linearGain) { targetGain.store (linearGain); }
    /** Releases clips the audio thread has finished with. Call regularly (e.g. from a 30 Hz timer). */
    void collectGarbage();

    // ---- audio thread -------------------------------------------------------------------------
    /** Two channels: the sound as it is. One channel (ADR-0039): (L + R) / 2 of the finished two-channel sound, as the very last step. */
    void process (float* const* out, int numChannels, int numFrames) noexcept;

    // ---- state for the UI (atomics) -----------------------------------------------------------
    /** The output since the engine was made or the last clear. Any thread. Each number is right by itself; while a block is being finished one can be a
        block newer than another. It only measures: nothing is limited or turned down. */
    OutputReport outputReport() const noexcept;
    /** Starts again from nothing (one thread at a time, the interface's). outputReport() is empty from this call on; the audio thread forgets its own numbers at its next block, so a
        block that was being made when this was called is not in the new report. */
    void clearOutputReport() noexcept { clearsAsked.fetch_add (1); }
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

    // ---- note voices: the sample editor's keyboard (P-11; GUI-DEVIATIONS K-1, K-2) ------------------
    // A second, independent pool beside the single sound above: play(), stop(), setLoop(), isPlaying()
    // and the position/length state concern the single sound only and are unchanged; noteOn() and
    // noteOff() never touch it. The master volume (setVolume) applies to both. Every voice slot is
    // pre-allocated in the engine; a note's clip is made and owned off the audio thread, and a voice's
    // reference goes back through the same retire queue as the single sound's (collectGarbage), so the
    // audio thread never allocates, frees, locks or touches disk for a note (rule 3).
    /** Notes that may sound at once (held, or ringing on after a one-shot release is not yet due).
        A note-on beyond this steals the voice started longest ago, which fades out over noteFadeMs. */
    static constexpr int maxNotes = 16;
    /** Voice slots: twice maxNotes, so a stolen, released or retriggered voice keeps its slot while it
        fades. Only when every slot is busy (more than maxNotes fades started within one noteFadeMs) is
        the quietest fading voice cut at once; that is counted (notesCut). */
    static constexpr int noteSlots = 2 * maxNotes;
    /** The fade of a note-off, a stolen voice, a retriggered key and allNotesOff: 5 ms (declickMs, the
        same equal-power curve as the single sound's stop), after which the voice outputs exact silence.
        A note starts at its clip's first frame without a fade (the sample's own attack). */
    static constexpr double noteFadeMs = declickMs;
    /** MIDI velocity to linear gain (provisional, for the owner): square law, gain = (v / 127)^2, that is
        40 log10 (v / 127) dB: 127 -> 1 (0 dB, the clip's own level), 100 -> 0.620 (-4.2 dB), 64 -> 0.254
        (-11.9 dB), 1 -> 0.000062 (-84 dB); 0 or less -> 0; above 127 -> 1. */
    static constexpr float velocityGain (int velocity) noexcept
    {
        if (velocity <= 0) return 0.0f;
        const float x = (float) (velocity < 127 ? velocity : 127) / 127.0f;
        return x * x;
    }

    /** Message thread (wait-free). Starts `clip` from its first frame as the note `key` (any int the
        caller chooses: one voice per key) at linear `gain` (e.g. velocityGain (v)), looping its whole
        length when `loop`. A voice still held for the same key fades out (a retriggered note or slice
        key). The clip must be complete (every frame ready) and at the device rate. Returns false, and
        plays nothing, when the clip is null, empty or still loading, or the command queue is full. */
    bool noteOn (int key, ClipPtr clip, float gain, bool loop = false);
    /** Message thread (wait-free). Releases the held voice of `key` (fade of noteFadeMs). */
    void noteOff (int key);
    /** Message thread (wait-free). Releases every held note voice. */
    void allNotesOff();
    /** Note voices sounding, fades included (published by the audio thread after each block). */
    int notesSounding() const { return notesActive.load(); }
    /** A voice for `key` is sounding and not released (published by the audio thread after each block). */
    bool noteSounding (int key) const;
    /** The gain of the held voice for `key` as the audio thread applies it (0 when none). */
    float noteGain (int key) const;
    std::uint64_t notesStarted() const { return noteStartCount.load(); }
    std::uint64_t notesStolen() const { return noteStealCount.load(); }
    std::uint64_t notesCut() const { return noteCutCount.load(); }

private:
    struct Command
    {
        enum class Type { none, play, stop, noteOn, noteOff, notesOff } type = Type::none;
        ClipPtr clip;
        bool loop = false;
        std::int64_t start = 0;
        int key = 0;                  // noteOn, noteOff
        float gain = 1;               // noteOn
        bool same = false;            // play: exchange()
        bool placed = false;          // play: exchangeAtPlace(), with these two
        Place place = Place::source;
        Curve curve = Curve::equalPower;
    };
    struct Voice
    {
        ClipPtr clip;                 // ownership parked here; moved to the retire queue when done
        const AudioClip* raw = nullptr;
        std::int64_t pos = 0;
        double between = 0;           // -0.5..0.5: the exact place is pos + between (exchangeAtPlace), so that many exchanges do not drift
        float gain = 1, step = 0;     // cross-fade gain and per-frame change (equal-power via phase)
        float phase = 1;              // 0..1 along the fade curve
        int fade = 0;                 // +1 fading in, -1 fading out, 0 steady
        bool loop = false, active = false, primary = false;
        bool equalGain = false;       // this voice's fade is sin² (exchange), not sin
        int under = 0;                // underrun state: 0 steady, 1 fading down, 2 held (silent), 3 fading up
        float underGain = 1;          // 0..1 underrun ramp
    };
    struct NoteVoice
    {
        ClipPtr clip;                 // ownership parked here; moved to the retire queue when done
        const AudioClip* raw = nullptr;
        std::int64_t pos = 0, len = 0;
        std::uint64_t order = 0;      // start order: the smallest is the voice started longest ago
        int key = 0;
        float gain = 1;               // the note's velocity gain
        float phase = 1;              // fade position along the equal-power curve: 1 full, 0 silent
        bool active = false, loop = false, released = false;
    };
    void mix (float* const* out, int numChannels, int numFrames) noexcept;
    void measureOutput (const float* const* out, int numChannels, int numFrames) noexcept;
    void startVoice (Command& c) noexcept;
    void exchangeVoice (Command& c) noexcept;
    Voice& freeVoice() noexcept;
    void retire (Voice& v) noexcept;
    void retireClip (ClipPtr&& c) noexcept;
    void startNote (Command& c) noexcept;
    void releaseNote (NoteVoice& v) noexcept;
    void retireNote (NoteVoice& v) noexcept;
    void renderNotes (float* const* out, int numChannels, int numFrames, float gainFrom, float gainStep) noexcept;

    double rate = 48000;
    int fadeFrames = 240;
    int rampFrames = 144, recoverFrames = 1104;   // set by prepare()
    std::atomic<std::uint64_t> underrunCount { 0 }, lowWaterCount { 0 };
    SpscQueue<Command> commands { 255 };   // 64 before the note voices: a chord's note-ons and offs share it
    SpscQueue<ClipPtr> retired { 1024 };
    // Audio-thread overflow for retired clips when the UI has not collected for a long time; retried
    // every block, so a last reference is never dropped on the audio thread.
    static constexpr int overflowSize = 256;
    ClipPtr overflow[overflowSize];
    int overflowCount = 0;
    Voice voices[maxVoices];
    static constexpr int foldFrames = 4096;
    float foldRight[foldFrames] {};               // the right side of the sound for an output with one channel: made with the engine, never on the audio thread
    std::atomic<bool> loopFlag { false }, playing { false };
    std::atomic<float> targetGain { 1.0f };
    float currentGain = 1.0f;
    std::atomic<std::int64_t> playingId { 0 }, position { 0 }, length { 0 };
    std::atomic<std::uint64_t> startedCount { 0 };
    std::atomic<std::int64_t> startedAtNanos { 0 };

    // the output report: written by the audio thread only (load and store, no read-modify-write), read anywhere
    std::atomic<std::uint64_t> outOver { 0 }, outNotFinite { 0 };
    std::atomic<float> outPeak { 0.0f };
    std::atomic<std::uint32_t> clearsAsked { 0 }, clearsDone { 0 };
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free);

    // note voices (audio thread only, except the published atomics)
    NoteVoice notes[noteSlots];
    std::uint64_t noteOrder = 0;
    int noteFadeFrames = 240;     // set by prepare()
    static constexpr int noKey = std::numeric_limits<int>::min();
    std::atomic<int> heldKey[noteSlots];          // per slot: the held voice's key, or noKey
    std::atomic<float> heldGain[noteSlots];
    std::atomic<int> notesActive { 0 };
    std::atomic<std::uint64_t> noteStartCount { 0 }, noteStealCount { 0 }, noteCutCount { 0 };
};

/** Decodes and converts clips to the device rate on a background thread, with a small cache so
    re-auditioning and arrow-key browsing are immediate. */
/** Decodes and converts clips on its own thread. Long files start playing after the first part is
    decoded and keep loading while they play; a newer request abandons the current load (SV-R18).
    D-77 (Review 14, ruling 1): every clip carries its level (ClipLevel) before a frame of it can be played.
      - Integer PCM, FLAC, ALAC, MP3 (its decoder gives 16-bit numbers): cannot exceed full scale. The level is that bound; nothing is measured, nothing waits.
      - Float files: read to their end once and measured, then loaded as any other. The peak is kept in memory for exactly this file (path, size, time).
        A value that is not a number: a clip without a frame, whose level says so.
      - Other lossy files (Vorbis, AAC): start at once. Every block is looked at before it can be played.
    While any but the first kind loads, a block above what its level says (or above 1.995, just under 6 dB) is never made playable: the clip ends before it, the file is
    measured, and the callback comes a second time, with the measured clip. That is also what happens when a file is changed while it is read. */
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
    /** Tests only: how many loads the loader threads have begun (a request taken from the queue and its file about to be
        opened), so a test can wait until its request is really being loaded instead of sleeping and hoping. */
    static inline std::atomic<int> loadsBegunForTests { 0 };
    /** Tests only (D-52): seams at the points where a load's lifetime is decided, each called on the thread named. A
        test blocks in one (a gate it opens itself) to hold the loader exactly there, so every lifetime and cancellation
        path is reached without sleeps. Set before a loader is made and cleared after it is destroyed; null in the app.
        - loadBegun: loader thread; a request was taken from the queue, its file is about to be opened.
        - blockRead: loader thread; block number `n` (1, 2, ...) of the known-length path was read from the decoder and
          has not been fed yet (the early hand-over and the superseded check come after it).
        - destructionBegun: the destroying thread; the loader was told to stop and its thread is about to be joined.
        - loadEnded: loader thread; the request taken at loadBegun is finished with (its load returned and whatever
          callback it had was called). Not called for a request answered from the cache. */
    struct TestSeams
    {
        std::function<void (std::int64_t sampleId)> loadEnded;
        std::function<void (std::int64_t sampleId)> loadBegun;
        std::function<void (std::int64_t sampleId, int n)> blockRead;
        std::function<void()> destructionBegun;
    };
    static inline std::shared_ptr<const TestSeams> seamsForTests;
    explicit ClipLoader (std::size_t cacheClips = 24);
    ~ClipLoader();
    /** A block of a file whose peak is not known may hold this much and no more: under the 6 dB from which a sound is asked about. */
    static constexpr double unmeasuredPeak = 1.995;
    static constexpr double sayMeasuringAfterMs = 100;    // a shorter measurement is not worth a word
    /** Most recent request wins; older pending requests are dropped (fast browsing). onMeasuring: on the loader's thread, at most once, when the file has
        been measured for sayMeasuringAfterMs and is not done. */
    void request (std::int64_t sampleId, std::filesystem::path file, double deviceRate, Callback onReady, std::function<void()> onMeasuring = {});
    /** The last request is no longer wanted: its measuring or loading ends at the next block. What of it was handed over ends where it was loaded to. */
    void cancel();
    /** How many files were measured (tests). */
    int measurements() const { return measured.load(); }
    /** Decode into the cache without playing (neighbours of the selection). */
    void prefetch (std::int64_t sampleId, std::filesystem::path file, double deviceRate);
    ClipPtr cached (std::int64_t sampleId, double deviceRate);
    void clear();
private:
    struct Job { std::int64_t id; std::filesystem::path file; double rate; Callback cb; std::uint64_t generation = 0; std::int64_t requestedNs = 0; std::function<void()> onMeasuring {}; };
    /** Of one file as it was: its peak, or that it holds something that is not a number. Loader thread only, in memory only. */
    struct Peak { std::int64_t size = -1, time = 0; double peak = 0; bool notFinite = false; std::uint64_t used = 0; };
    std::map<std::string, Peak> peaks;
    std::uint64_t peakUse = 0;
    static constexpr std::size_t peaksKept = 20000;
    std::atomic<int> measured { 0 };
    std::optional<Peak> measure (const Job& job, const std::function<bool()>& superseded, std::string& error, bool& whole);
    void run();
    /** remeasure: what was known of the file was wrong. exceeded: a block was above what was known, and is not in the clip. */
    ClipPtr load (const Job& job, bool urgent, std::string& error, bool& handedOver, bool remeasure, bool& exceeded);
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
