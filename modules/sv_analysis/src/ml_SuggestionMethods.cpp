// Stream D (D-51, item 1): the methods the app runs for suggestions (see ml_SuggestionMethods.h).
#include "sv/analysis/ml_SuggestionMethods.h"
#include <algorithm>
#include <cmath>
#include <exception>

namespace sv::analysis::ml {

void appendMonoMix (const float* const* channels, int numChannels, std::int64_t frames, std::vector<float>& mono)
{
    if (numChannels <= 0 || frames <= 0) return;
    const auto start = mono.size();
    mono.resize (start + (std::size_t) frames, 0.0f);
    const double scale = 1.0 / numChannels;
    for (std::int64_t i = 0; i < frames; ++i)
    {
        double sum = 0;
        for (int c = 0; c < numChannels; ++c)
        {
            const float v = channels[c][i];
            if (std::isfinite (v)) sum += v;
        }
        mono[start + (std::size_t) i] = (float) (sum * scale);
    }
}

SuggestionResults computeSuggestions (const std::vector<float>& mono, double sampleRate, std::optional<double> measuredF0Hz)
{
    SuggestionResults r;
    const auto n = (std::int64_t) mono.size();
    const float* x = mono.empty() ? nullptr : mono.data();
    auto guarded = [&r] (const char* stage, auto&& run)
    {
        try { run(); }
        catch (const std::exception& e) { r.errors[stage] = e.what(); }
        catch (...) { r.errors[stage] = "unknown error"; }
    };
    guarded ("tempo", [&]
    {
        TempoSettings s;          // preferred octave 88-176 BPM: the default until the owner answers F-D17
        s.method = suggestionTempoMethod;
        r.tempo = estimateTempo (x, n, sampleRate, s);
    });
    guarded ("key", [&] { r.key = detectKey (x, n, sampleRate, KeyProfile::krumhansl, suggestionKeyMethod); });
    guarded ("root_note", [&] { r.rootNote = estimateRootNote (x, n, sampleRate, true, suggestionRootNoteMethod); });
    if (measuredF0Hz && std::isfinite (*measuredF0Hz) && *measuredF0Hz > 0 && n > 0)
        guarded ("octave_check", [&]
        {
            const auto m = std::min<std::int64_t> (n, (std::int64_t) std::llround (octaveCheckSeconds * sampleRate));
            r.measuredPitchOctave = checkOctave (x, m, sampleRate, *measuredF0Hz);
        });
    return r;
}

} // namespace sv::analysis::ml
