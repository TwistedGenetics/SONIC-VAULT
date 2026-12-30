#include "FilterStage.h"
#include "sv/dsp/Svf.h"
#include "sv/recipe/NumberText.h"

namespace sv::render {

using namespace sv::recipe;

std::vector<Error> checkFilterStage (const Effect& e, const FilterParams& p, const Recipe& r)
{
    std::vector<Error> out;
    const std::string version (rendererVersion);
    if (e.algorithm != dsp::svfMethod)
        return { { "unsupported_algorithm", "effect filter pins " + e.algorithm + "; renderer " + version + " implements " + dsp::svfMethod } };
    if (! dsp::svfHasSlope (p.slopeDbOct))
        out.push_back ({ "unsupported_stage", "a filter of " + std::to_string (p.slopeDbOct) + " dB per octave is not implemented in renderer " + version + "; 12 and 24 are" });
    const double top = dsp::svfMaxCutoff ((double) r.source.sampleRate);
    if (p.cutoffHz < dsp::svfMinCutoff || p.cutoffHz > top)
        out.push_back ({ "unsupported_stage", "a filter at " + canonicalNumber (p.cutoffHz) + " Hz is outside what renderer " + version + " renders: 20 Hz to "
                                              + canonicalNumber (top) + " Hz for a sound of this rate (" + std::to_string (r.source.sampleRate) + " Hz)" });
    return out;
}

void applyFilterStage (RenderedAudio& audio, const FilterParams& p)
{
    const auto shape = p.shape == FilterShape::lowpass ? dsp::SvfShape::lowpass : p.shape == FilterShape::highpass ? dsp::SvfShape::highpass
                     : p.shape == FilterShape::bandpass ? dsp::SvfShape::bandpass : dsp::SvfShape::notch;
    for (auto& c : audio.channels) dsp::applySvf (c, shape, p.cutoffHz, p.resonance, (int) p.slopeDbOct, (double) audio.sampleRate);
    audio.methods.emplace_back (dsp::svfMethod);
}

} // namespace sv::render
