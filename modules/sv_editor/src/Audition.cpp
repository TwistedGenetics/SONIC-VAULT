#include "sv/editor/Audition.h"
#include "sv/render/PeakReport.h"
#include <memory>
#include <utility>

namespace sv::editor {

std::shared_ptr<const engine::ClipLevel> clipLevel (const render::RenderedAudio& audio, std::string sound, bool original)
{
    const auto r = render::peakReport (audio);
    return std::make_shared<const engine::ClipLevel> (engine::ClipLevel { std::move (sound), r.peak, r.notFinite > 0, original });
}

engine::ClipPtr makeAuditionClip (const render::RenderedAudio& audio, double deviceRate, std::int64_t clipId, engine::Timeline timeline, std::string sound, bool original)
{
    const int ch = (int) audio.channels.size();
    const std::int64_t frames = audio.frames();
    std::vector<float> interleaved ((std::size_t) (frames * ch));
    for (std::int64_t i = 0; i < frames; ++i)
        for (int c = 0; c < ch; ++c)
            interleaved[(std::size_t) (i * ch + c)] = (float) audio.channels[(std::size_t) c][(std::size_t) i];
    if (deviceRate > 0 && deviceRate != (double) audio.sampleRate && frames > 0)
        interleaved = engine::resampleInterleaved (interleaved, ch, audio.sampleRate, deviceRate);
    auto clip = std::make_shared<engine::AudioClip>();
    clip->sampleId = clipId;
    clip->sampleRate = deviceRate > 0 ? deviceRate : audio.sampleRate;
    clip->channels = ch;
    timeline.step *= audio.sampleRate / clip->sampleRate;
    if (timeline.pieces != nullptr && clip->sampleRate != (double) audio.sampleRate)
    {   // the places in the clip are in the clip's own frames
        auto pieces = *timeline.pieces;
        for (auto& p : pieces) { p.at *= clip->sampleRate / audio.sampleRate; p.slot *= clip->sampleRate / audio.sampleRate; }
        timeline.pieces = std::make_shared<const std::vector<engine::Timeline::Piece>> (std::move (pieces));
    }
    clip->timeline = timeline;
    clip->level = clipLevel (audio, std::move (sound), original);
    clip->samples.assign (interleaved.begin(), interleaved.end());
    clip->fullyLoaded = true;
    clip->readyFrames.store (-1);
    clip->endFrames.store (-1);
    return clip;
}

} // namespace sv::editor
