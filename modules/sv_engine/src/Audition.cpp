#include "sv/engine/Audition.h"
#include "sv/core/Realtime.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace sv::engine {

AuditionEngine::AuditionEngine()
{
    for (int i = 0; i < noteSlots; ++i) { heldKey[i].store (noKey); heldGain[i].store (0.0f); }
}
AuditionEngine::~AuditionEngine() = default;

void AuditionEngine::prepare (double deviceRate, int)
{
    rate = deviceRate > 0 ? deviceRate : 48000;
    fadeFrames = std::max (1, (int) std::lround (rate * declickMs / 1000.0));
    noteFadeFrames = std::max (1, (int) std::lround (rate * noteFadeMs / 1000.0));
    rampFrames = std::max (1, (int) std::lround (rate * underrunRampMs / 1000.0));
    recoverFrames = rampFrames + std::max (1, (int) std::lround (rate * underrunRecoverMs / 1000.0));
}

void AuditionEngine::play (ClipPtr clip, bool loop, std::int64_t startFrame)
{
    Command c { Command::Type::play, std::move (clip), loop, startFrame };
    loopFlag.store (loop);
    commands.push (std::move (c));
}

void AuditionEngine::exchange (ClipPtr clip, bool loop, std::int64_t startFrame)
{
    Command c { Command::Type::play, std::move (clip), loop, startFrame };
    c.same = true;
    loopFlag.store (loop);
    commands.push (std::move (c));
}

void AuditionEngine::exchangeAtPlace (ClipPtr clip, bool loop, Place place, Curve curve)
{
    Command c { Command::Type::play, std::move (clip), loop, 0 };
    c.placed = true;
    c.place = place;
    c.curve = curve;
    loopFlag.store (loop);
    commands.push (std::move (c));
}

void AuditionEngine::stop() { commands.push (Command { Command::Type::stop, nullptr, false, 0 }); }

bool AuditionEngine::noteOn (int key, ClipPtr clip, float gain, bool loop)
{
    // only a complete clip: a note voice has no progressive-loading (underrun) handling
    if (! clip || clip->channels <= 0 || clip->frames() <= 0 || clip->available() < clip->frames()) return false;
    Command c;
    c.type = Command::Type::noteOn;
    c.clip = std::move (clip);
    c.loop = loop;
    c.key = key;
    c.gain = std::max (0.0f, gain);
    return commands.push (std::move (c));   // when full, c (and the clip) is released here, on this thread
}

void AuditionEngine::noteOff (int key)
{
    Command c;
    c.type = Command::Type::noteOff;
    c.key = key;
    commands.push (std::move (c));
}

void AuditionEngine::allNotesOff()
{
    Command c;
    c.type = Command::Type::notesOff;
    commands.push (std::move (c));
}

bool AuditionEngine::noteSounding (int key) const
{
    for (const auto& k : heldKey) if (k.load (std::memory_order_relaxed) == key) return true;
    return false;
}

float AuditionEngine::noteGain (int key) const
{
    for (int i = 0; i < noteSlots; ++i)
        if (heldKey[i].load (std::memory_order_relaxed) == key) return heldGain[i].load (std::memory_order_relaxed);
    return 0.0f;
}

void AuditionEngine::collectGarbage()
{
    ClipPtr c;
    while (retired.pop (c)) c.reset();   // last reference dropped here, never on the audio thread
}

void AuditionEngine::retireClip (ClipPtr&& c) noexcept
{
    if (! c) return;
    if (retired.push (std::move (c))) return;
    if (overflowCount < overflowSize) { overflow[overflowCount++] = std::move (c); return; }
    // Both full (over 1,280 sounds started without the UI collecting): the caller keeps ownership
    // because c was not moved from. Covered by the rapid-switching test up to that limit.
}

void AuditionEngine::retire (Voice& v) noexcept
{
    v.active = false;
    v.raw = nullptr;
    retireClip (std::move (v.clip));
}

/** A voice that does not sound, or the quietest one, cut. */
AuditionEngine::Voice& AuditionEngine::freeVoice() noexcept
{
    for (auto& v : voices) if (! v.active) return v;
    Voice* slot = &voices[0];
    for (auto& v : voices) if (v.phase < slot->phase) slot = &v;
    retire (*slot);
    return *slot;
}

// ADR-0042. Everything is read here, on the audio thread, from the voice that sounds now: what the caller saw may be blocks old.
void AuditionEngine::exchangeVoice (Command& c) noexcept
{
    Voice* old = nullptr;
    for (auto& v : voices) if (v.active && v.primary && v.fade != -1) old = &v;
    const Timeline& to = c.clip->timeline;
    if (old == nullptr || c.clip->frames() <= 0 || to.source == nullptr || to.source != old->raw->timeline.source || to.step == 0) return;   // ended, stopped, or another sound: nothing starts
    startedAtNanos.store ((std::int64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count());
    startedCount.fetch_add (1);

    const std::int64_t oldLen = old->raw->frames(), len = c.clip->frames();
    double place = (double) old->pos + old->between;
    if (old->pos >= oldLen && c.loop) place += (double) (std::min<std::int64_t> (64, oldLen / 4) - oldLen);   // its next frame, as mix() would go round
    if (c.place == Place::source && ! (to == old->raw->timeline)) place = (old->raw->timeline.at (place) - to.start) / to.step;
    // Half a frame either way belongs to the clip: only rounding puts a place there. At its very end mix() goes round or ends, as the other would.
    const bool inside = place >= -0.5 && place < (double) len + 0.5;
    const std::int64_t pos = inside ? std::clamp<std::int64_t> ((std::int64_t) std::floor (place + 0.5), 0, len) : 0;

    // A curve changes only where both agree (steady, at 1); in the middle of a fade the old voice keeps its own, and the new one takes its counterpart.
    if (old->fade == 0) old->equalGain = c.curve == Curve::equalGain;
    const bool equalGain = c.curve == Curve::equalGain && old->equalGain;
    for (auto& v : voices)
        if (v.active && v.fade != -1) { v.fade = -1; v.primary = false; v.step = 1.0f / (float) fadeFrames; }
    Voice& v = freeVoice();
    v.clip = std::move (c.clip);
    v.raw = v.clip.get();
    v.pos = pos;
    v.between = inside ? place - (double) pos : 0;
    v.loop = c.loop;
    v.active = true;
    v.primary = true;
    v.equalGain = equalGain;
    v.fade = inside ? 1 : 0;           // from its beginning, the sample's own attack, as play() does
    v.phase = inside ? 0.0f : 1.0f;
    v.step = 1.0f / (float) fadeFrames;
    v.under = 0;
    v.underGain = 1.0f;
}

void AuditionEngine::startVoice (Command& c) noexcept
{
    // Selection-to-sound measurement: when the audio thread starts rendering this clip (a monotonic
    // clock read; no lock, no allocation).
    startedAtNanos.store ((std::int64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count());
    startedCount.fetch_add (1);
    // Fade out everything that is sounding, then take a free voice (or the quietest fading one).
    // An exchange (ADR-0038) takes the equal-gain curve only from a voice where both curves agree (steady, at 1) or that has it already:
    // changing the curve of a voice in the middle of its fade would itself be a jump.
    // The place is taken from that voice here, not from startFrame: a block may have played since the caller read the position, and
    // the sound would then repeat that block.
    bool same = false;
    std::int64_t place = -1;
    for (auto& v : voices)
        if (c.same && v.active && v.primary && v.fade != -1)
        {
            place = v.pos;
            if (v.fade == 0 || v.equalGain) { same = true; v.equalGain = true; }
        }
    for (auto& v : voices)
        if (v.active && v.fade != -1) { v.fade = -1; v.primary = false; v.step = 1.0f / (float) fadeFrames; }
    Voice& v = freeVoice();
    v.clip = std::move (c.clip);
    v.between = 0;
    v.raw = v.clip.get();
    v.pos = std::clamp<std::int64_t> (c.start, 0, std::max<std::int64_t> (0, v.raw->frames() - 1));
    if (place >= 0) v.pos = std::min (place, v.raw->frames());   // at the very end: process() repeats or ends, as the other would
    v.loop = c.loop;
    v.active = v.raw->frames() > 0;
    v.primary = true;
    // From the start, play the sample's own attack untouched; from a cursor, fade in.
    // An exchange always fades in: the sound it replaces is fading out at the same place.
    v.equalGain = same;
    v.fade = c.start > 0 || place >= 0 ? 1 : 0;
    v.phase = c.start > 0 || place >= 0 ? 0.0f : 1.0f;
    v.step = 1.0f / (float) fadeFrames;
    v.under = 0;
    v.underGain = 1.0f;
    if (! v.active) retire (v);
}

// ------------------------------------------------------------------------------ note voices (P-11)
void AuditionEngine::retireNote (NoteVoice& v) noexcept
{
    v.active = false;
    v.released = false;
    v.raw = nullptr;
    retireClip (std::move (v.clip));
}

void AuditionEngine::releaseNote (NoteVoice& v) noexcept
{
    if (v.active) v.released = true;   // fades from where it is along the curve (phase 1 for a held voice)
}

void AuditionEngine::startNote (Command& c) noexcept
{
    // One voice per key: a voice still held for this key fades out (a retriggered note or slice key).
    int held = 0;
    for (auto& v : notes)
        if (v.active && ! v.released)
        {
            if (v.key == c.key) releaseNote (v);
            else ++held;
        }
    // Polyphony: beyond maxNotes held voices, the one started longest ago fades out (stolen).
    if (held >= maxNotes)
    {
        NoteVoice* oldest = nullptr;
        for (auto& v : notes)
            if (v.active && ! v.released && (oldest == nullptr || v.order < oldest->order)) oldest = &v;
        if (oldest != nullptr) { releaseNote (*oldest); noteStealCount.fetch_add (1, std::memory_order_relaxed); }
    }
    // A free slot; when every slot is fading (more than maxNotes fades within noteFadeMs), the quietest
    // fading voice is cut at once and counted. At most maxNotes voices are held, so one is fading.
    NoteVoice* slot = nullptr;
    for (auto& v : notes) if (! v.active) { slot = &v; break; }
    if (slot == nullptr)
    {
        for (auto& v : notes) if (v.released && (slot == nullptr || v.phase < slot->phase)) slot = &v;
        if (slot == nullptr) slot = &notes[0];
        retireNote (*slot);
        noteCutCount.fetch_add (1, std::memory_order_relaxed);
    }
    NoteVoice& v = *slot;
    v.clip = std::move (c.clip);
    v.raw = v.clip.get();
    v.len = v.raw->frames();
    v.pos = 0;
    v.order = ++noteOrder;
    v.key = c.key;
    v.gain = c.gain;
    v.phase = 1.0f;                    // from the clip's first frame, untouched: the sample's own attack
    v.loop = c.loop;
    v.released = false;
    v.active = v.len > 0;
    noteStartCount.fetch_add (1, std::memory_order_relaxed);
    if (! v.active) retireNote (v);
}

void AuditionEngine::renderNotes (float* const* out, int numChannels, int numFrames, float gainFrom, float gainStep) noexcept
{
    constexpr float halfPi = 1.57079632679f;
    const float fadeStep = 1.0f / (float) noteFadeFrames;
    int active = 0;
    for (int n = 0; n < noteSlots; ++n)
    {
        NoteVoice& v = notes[n];
        if (v.active)
        {
            const AudioClip& clip = *v.raw;
            const std::int64_t len = v.len;      // a complete clip (noteOn checks): every frame below len is ready
            const int cc = clip.channels;
            const float* data = clip.samples.data();
            const std::int64_t xf = v.loop ? std::min<std::int64_t> (64, len / 4) : 0;   // loop-seam cross-fade, as play()
            float g = gainFrom;
            for (int i = 0; i < numFrames; ++i, g += gainStep)
            {
                if (v.pos >= len)
                {
                    if (v.loop) v.pos = xf;
                    else { v.active = false; break; }
                }
                float env = 1.0f;
                if (v.released)
                {
                    v.phase -= fadeStep;
                    if (v.phase <= 0.0f) { v.phase = 0.0f; v.active = false; break; }
                    env = std::sin (v.phase * halfPi);   // the single sound's equal-power fade curve
                }
                const float* s = data + v.pos * cc;
                float l = s[0], r = cc > 1 ? s[1] : s[0];
                if (xf > 0 && v.pos >= len - xf)
                {
                    const std::int64_t k = v.pos - (len - xf);
                    const float t = ((float) k + 0.5f) / (float) xf;
                    const float* h = data + k * cc;
                    const float a = std::cos (t * halfPi), b = std::sin (t * halfPi);
                    l = l * a + h[0] * b;
                    r = r * a + (cc > 1 ? h[1] : h[0]) * b;
                }
                const float m = env * g * v.gain;
                out[0][i] += l * m;
                if (numChannels > 1) out[1][i] += r * m;
                ++v.pos;
            }
            if (! v.active) retireNote (v);
        }
        const bool held = v.active && ! v.released;
        heldKey[n].store (held ? v.key : noKey, std::memory_order_relaxed);
        heldGain[n].store (held ? v.gain : 0.0f, std::memory_order_relaxed);
        active += v.active ? 1 : 0;
    }
    notesActive.store (active, std::memory_order_relaxed);
}

void AuditionEngine::process (float* const* out, int numChannels, int numFrames) noexcept
{
    rt::RealtimeScope realtime;
    if (numChannels != 1)
    {
        mix (out, numChannels, numFrames);
        measureOutput (out, numChannels, numFrames);
        return;
    }
    // ADR-0039: the finished sound is folded down here, after everything that has two channels. A block larger than the engine's room goes in parts.
    for (int done = 0; done < numFrames;)
    {
        const int n = std::min (foldFrames, numFrames - done);
        float* two[2] { out[0] + done, foldRight };
        mix (two, 2, n);
        for (int i = 0; i < n; ++i) two[0][i] = (two[0][i] + two[1][i]) * 0.5f;
        done += n;
    }
    measureOutput (out, 1, numFrames);
}

// D-73: reads the finished block once and stores three numbers. No lock, no allocation, no wait: one writer, plain loads and stores.
void AuditionEngine::measureOutput (const float* const* out, int numChannels, int numFrames) noexcept
{
    const auto asked = clearsAsked.load (std::memory_order_acquire);
    const bool fresh = asked != clearsDone.load (std::memory_order_relaxed);
    constexpr float most = std::numeric_limits<float>::max();
    std::uint32_t over = 0, bad = 0;
    float peak = 0;
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* x = out[ch];
        for (int i = 0; i < numFrames; ++i)
        {
            const float v = std::abs (x[i]);
            const bool finite = v <= most;          // false for infinity and for what is not a number
            bad += ! finite;
            over += finite && v > 1.0f;
            peak = finite && v > peak ? v : peak;
        }
    }
    outOver.store ((fresh ? 0 : outOver.load (std::memory_order_relaxed)) + over, std::memory_order_relaxed);
    outNotFinite.store ((fresh ? 0 : outNotFinite.load (std::memory_order_relaxed)) + bad, std::memory_order_relaxed);
    outPeak.store (fresh ? peak : std::max (peak, outPeak.load (std::memory_order_relaxed)), std::memory_order_relaxed);
    if (fresh) clearsDone.store (asked, std::memory_order_release);
}

OutputReport AuditionEngine::outputReport() const noexcept
{
    if (clearsDone.load (std::memory_order_acquire) != clearsAsked.load (std::memory_order_relaxed)) return {};
    return { outOver.load (std::memory_order_relaxed), outNotFinite.load (std::memory_order_relaxed), outPeak.load (std::memory_order_relaxed) };
}

void AuditionEngine::mix (float* const* out, int numChannels, int numFrames) noexcept
{
    for (int ch = 0; ch < numChannels; ++ch) std::fill (out[ch], out[ch] + numFrames, 0.0f);

    // Hand over clips that could not be retired earlier.
    while (overflowCount > 0 && retired.push (std::move (overflow[overflowCount - 1]))) --overflowCount;

    Command c;
    while (commands.pop (c))
    {
        if (c.type == Command::Type::play && c.clip) { if (c.placed) exchangeVoice (c); else startVoice (c); }
        else if (c.type == Command::Type::stop)
        {
            for (auto& v : voices) if (v.active && v.fade != -1) { v.fade = -1; v.primary = false; v.step = 1.0f / (float) fadeFrames; }
        }
        else if (c.type == Command::Type::noteOn && c.clip) startNote (c);
        else if (c.type == Command::Type::noteOff)
        {
            for (auto& n : notes) if (n.active && ! n.released && n.key == c.key) releaseNote (n);
        }
        else if (c.type == Command::Type::notesOff)
        {
            for (auto& n : notes) releaseNote (n);
        }
        retireClip (std::move (c.clip));
    }

    const float target = targetGain.load (std::memory_order_relaxed);
    const float gainStep = (target - currentGain) / (float) std::max (1, numFrames);
    const bool loopNow = loopFlag.load (std::memory_order_relaxed);
    constexpr float halfPi = 1.57079632679f;
    bool anyPlaying = false;

    for (auto& v : voices)
    {
        if (! v.active) continue;
        const AudioClip& clip = *v.raw;
        const std::int64_t len = clip.frames();
        const std::int64_t avail = clip.available();       // a clip still loading plays up to here (SV-R18)
        const int cc = clip.channels;
        if (v.primary) v.loop = loopNow;
        const std::int64_t xf = v.loop ? std::min<std::int64_t> (64, len / 4) : 0;   // loop-seam cross-fade
        float g = currentGain;
        for (int i = 0; i < numFrames; ++i, g += gainStep)
        {
            if (v.pos >= len)
            {
                if (v.loop && len > 0 && avail >= len) v.pos = xf;
                else { v.active = false; break; }
            }
            // Progressive playback catching up with the loader (round 4, Q4). At the low watermark
            // (fewer frames ready than a ramp) the voice fades down so it reaches zero exactly where
            // the ready audio ends, holds silently, and fades up once 20 ms is buffered ahead again.
            // Atomics only: no locks, allocation or file access on this thread.
            if (avail < len)
            {
                const std::int64_t ahead = avail - v.pos;
                if (v.under == 0 && ahead <= rampFrames) { v.under = 1; lowWaterCount.fetch_add (1, std::memory_order_relaxed); }
                else if ((v.under == 1 || v.under == 2) && ahead >= recoverFrames) v.under = 3;
            }
            else if (v.under == 1 || v.under == 2) v.under = 3;     // loading finished
            if (v.under == 2 || v.pos >= avail)
            {
                // Hold the position (silence for the rest of this block). A sound fading out simply ends.
                if (v.fade == -1) { v.active = false; break; }
                if (v.under != 2) { v.under = 2; v.underGain = 0.0f; underrunCount.fetch_add (1, std::memory_order_relaxed); }
                break;
            }
            if (v.under == 1)
                v.underGain = std::max (0.0f, v.underGain - v.underGain / (float) std::max<std::int64_t> (1, avail - v.pos));
            else if (v.under == 3)
            {
                v.underGain = std::min (1.0f, v.underGain + 1.0f / (float) rampFrames);
                if (v.underGain >= 1.0f) v.under = 0;
            }
            float fadeGain = 1.0f;
            if (v.fade != 0)
            {
                v.phase += v.fade == 1 ? v.step : -v.step;
                if (v.phase >= 1.0f) { v.phase = 1.0f; v.fade = 0; }
                if (v.phase <= 0.0f) { v.phase = 0.0f; v.active = false; break; }
                fadeGain = std::sin (v.phase * halfPi);    // equal power: sin² + cos² = 1 across the pair
                if (v.equalGain) fadeGain *= fadeGain;     // equal gain: the same 1, for the sum of two like signals (ADR-0038)
            }
            const float* s = clip.samples.data() + v.pos * cc;
            float l = s[0], r = cc > 1 ? s[1] : s[0];
            if (xf > 0 && v.pos >= len - xf)
            {
                const std::int64_t k = v.pos - (len - xf);              // 0..xf-1
                const float t = ((float) k + 0.5f) / (float) xf;
                const float* h = clip.samples.data() + k * cc;           // the loop's head
                const float a = std::cos (t * halfPi), b = std::sin (t * halfPi);
                l = l * a + h[0] * b;
                r = r * a + (cc > 1 ? h[1] : h[0]) * b;
            }
            const float m = fadeGain * g * v.underGain;
            out[0][i] += l * m;
            if (numChannels > 1) out[1][i] += r * m;
            ++v.pos;
        }
        if (! v.active) retire (v);
        else if (v.primary)
        {
            anyPlaying = true;
            playingId.store (clip.sampleId, std::memory_order_relaxed);
            position.store (v.pos, std::memory_order_relaxed);
            length.store (len, std::memory_order_relaxed);
        }
    }
    renderNotes (out, numChannels, numFrames, currentGain, gainStep);   // the keyboard's voices, mixed in
    currentGain = target;
    playing.store (anyPlaying, std::memory_order_relaxed);
}

} // namespace sv::engine
