#include "sv/editor/KeyboardAudition.h"
#include "sv/editor/Audition.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace sv::editor {

KeyPlan planKey (int note, int root, std::pair<int, int> zone, bool slicesMode, int sliceCount)
{
    KeyPlan p;
    if (note < 0 || note > 127) return p;
    if (slicesMode)
    {
        const int i = note - root;
        if (i >= 0 && i < sliceCount) { p.kind = KeyPlan::Kind::slice; p.slice = i; }
        return p;
    }
    if (note < zone.first || note > zone.second) return p;
    p.kind = KeyPlan::Kind::sample;
    p.semitones = note - root;
    p.ratio = std::pow (2.0, p.semitones / 12.0);
    return p;
}

std::pair<int, int> defaultZone (int root) { return { std::max (0, root - 12), std::min (127, root + 12) }; }

engine::ClipPtr noteClip (const render::RenderedAudio& audio, double ratio, double deviceRate, std::int64_t clipId, std::string sound, bool original)
{
    const int ch = (int) audio.channels.size();
    const std::int64_t frames = audio.frames();
    std::vector<float> interleaved ((std::size_t) (frames * ch));
    for (std::int64_t i = 0; i < frames; ++i)
        for (int c = 0; c < ch; ++c)
            interleaved[(std::size_t) (i * ch + c)] = (float) audio.channels[(std::size_t) c][(std::size_t) i];
    const double from = (double) audio.sampleRate * ratio;
    if (deviceRate > 0 && frames > 0 && ch > 0) interleaved = engine::resampleInterleaved (interleaved, ch, from, deviceRate);
    auto clip = std::make_shared<engine::AudioClip>();
    clip->sampleId = clipId;
    clip->sampleRate = deviceRate > 0 ? deviceRate : from;
    clip->channels = ch;
    clip->samples.assign (interleaved.begin(), interleaved.end());
    clip->level = clipLevel (audio, std::move (sound), original);
    clip->fullyLoaded = true;
    clip->readyFrames.store (-1);
    clip->endFrames.store (-1);
    return clip;
}

int qwertyNote (int keyCode, int base)
{
    static const char row[] = "AWSEDFTGYHUJKOLP;";
    if (keyCode <= 0 || keyCode > 127) return -1;
    const char c = (char) std::toupper (keyCode);
    const char* at = std::strchr (row, c);
    if (c == 0 || at == nullptr) return -1;
    const int note = base + (int) (at - row);
    return note >= 0 && note <= 127 ? note : -1;
}

int qwertyOctaveStep (int keyCode)
{
    const int c = keyCode > 0 && keyCode <= 127 ? std::toupper (keyCode) : 0;
    return c == 'Z' ? -1 : c == 'X' ? 1 : 0;
}

} // namespace sv::editor
