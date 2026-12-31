#include "TransientStage.h"
#include "sv/dsp/Transient.h"
#include "sv/recipe/NumberText.h"
#include <cmath>

namespace sv::render {

using namespace sv::recipe;

std::vector<Error> checkTransientStage (const Effect& e, const TransientParams& p)
{
    std::vector<Error> out;
    const std::string version (rendererVersion);
    if (e.algorithm != dsp::transientMethod)
        return { { "unsupported_algorithm", "effect transient_shaper pins " + e.algorithm + "; renderer " + version + " implements " + dsp::transientMethod } };
    for (const auto& [name, value] : { std::pair { "attack", p.attackDb }, std::pair { "sustain", p.sustainDb } })
        if (std::abs (value) > dsp::transientMaxDb)
            out.push_back ({ "unsupported_stage", std::string ("a transient shaper with ") + name + " " + canonicalNumber (value) + " dB is outside what renderer "
                                                  + version + " renders: -12 to 12 dB" });
    return out;
}

void applyTransientStage (RenderedAudio& audio, const TransientParams& p)
{
    dsp::applyTransient (audio.channels, p.attackDb, p.sustainDb, p.speed.value_or (0.5), (double) audio.sampleRate);
    audio.methods.emplace_back (dsp::transientMethod);
}

} // namespace sv::render
