#include "sv/engine/Audition.h"
#include "sv/core/Realtime.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace sv::engine {

AuditionEngine::AuditionEngine() = default;
AuditionEngine::~AuditionEngine() = default;

void AuditionEngine::prepare (double deviceRate, int)
{
    rate = deviceRate > 0 ? deviceRate : 48000;
    fadeFrames = std::max (1, (int) std::lround (rate * declickMs / 1000.0));
    rampFrames = std::max (1, (int) std::lround (rate * underrunRampMs / 1000.0));
    recoverFrames = rampFrames + std::max (1, (int) std::lround (rate * underrunRecoverMs / 1000.0));
}

void AuditionEngine::play (ClipPtr clip, bool loop, std::int64_t startFrame)
{
    Command c { Command::Type::play, std::move (clip), loop, startFrame };
    loopFlag.store (loop);
    commands.push (std::move (c));
}

void AuditionEngine::stop() { commands.push (Command { Command::Type::stop, nullptr, false, 0 }); }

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

void AuditionEngine::startVoice (Command& c) noexcept
{
    // Selection-to-sound measurement: when the audio thread starts rendering this clip (a monotonic
    // clock read; no lock, no allocation).
    startedAtNanos.store ((std::int64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count());
    startedCount.fetch_add (1);
    // Fade out everything that is sounding, then take a free voice (or the quietest fading one).
    for (auto& v : voices)
        if (v.active && v.fade != -1) { v.fade = -1; v.primary = false; v.step = 1.0f / (float) fadeFrames; }
    Voice* slot = nullptr;
    for (auto& v : voices) if (! v.active) { slot = &v; break; }
    if (! slot)
    {
        slot = &voices[0];
        for (auto& v : voices) if (v.phase < slot->phase) slot = &v;
        retire (*slot);
    }
    Voice& v = *slot;
    v.clip = std::move (c.clip);
    v.raw = v.clip.get();
    v.pos = std::clamp<std::int64_t> (c.start, 0, std::max<std::int64_t> (0, v.raw->frames() - 1));
    v.loop = c.loop;
    v.active = v.raw->frames() > 0;
    v.primary = true;
    // From the start, play the sample's own attack untouched; from a cursor, fade in.
    v.fade = c.start > 0 ? 1 : 0;
    v.phase = c.start > 0 ? 0.0f : 1.0f;
    v.step = 1.0f / (float) fadeFrames;
    v.under = 0;
    v.underGain = 1.0f;
    if (! v.active) retire (v);
}

void AuditionEngine::process (float* const* out, int numChannels, int numFrames) noexcept
{
    rt::RealtimeScope realtime;
    for (int ch = 0; ch < numChannels; ++ch) std::fill (out[ch], out[ch] + numFrames, 0.0f);

    // Hand over clips that could not be retired earlier.
    while (overflowCount > 0 && retired.push (std::move (overflow[overflowCount - 1]))) --overflowCount;

    Command c;
    while (commands.pop (c))
    {
        if (c.type == Command::Type::play && c.clip) startVoice (c);
        else if (c.type == Command::Type::stop)
            for (auto& v : voices) if (v.active && v.fade != -1) { v.fade = -1; v.primary = false; v.step = 1.0f / (float) fadeFrames; }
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
    currentGain = target;
    playing.store (anyPlaying, std::memory_order_relaxed);
}

} // namespace sv::engine
