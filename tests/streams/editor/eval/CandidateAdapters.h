#pragma once
// S-5 evaluation only (lead decision of 14 December 2026, E-9): the two candidates without a licence
// blocker behind the stretcher adapter interface (sv::dsp::OfflineStretcher), so the preregistered
// criteria (docs/research/editor/S5-CRITERIA.md) are measured by the same harness as the WSOLA baseline.
// Built only with -DSV_S5_CANDIDATES=ON (tests/streams/editor.cmake), into the evaluation tool
// sv_s5_eval; never linked into the app, a module or any shipped target. Registered as evaluation-only
// dependencies (docs/registers). Choosing one for the product is a separate ADR and an owner decision.
//
// - Signalsmith Stretch 1.4.0 (MIT) with Signalsmith Linear 0.6.4 (MIT): the library's own whole-buffer
//   call SignalsmithStretch::exact() with presetDefault(), float processing.
// - Bungee v2.4.43 open-source edition "Basic" (MPL-2.0) with Eigen and PFFFT: the grain loop of the
//   library's own command line (specifyGrain, analyseGrain, synthesiseGrain, next), preroll, and the
//   preroll output trimmed as its command line does; float processing.
// Both take the planar double input as float and give float output back as double; the conversion is
// part of what is measured. Neither is configured beyond the library's defaults, except Signalsmith's
// random seed, fixed because the criteria render with deterministic settings.
#include "sv/dsp/Stretcher.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#if SV_S5_HAVE_SIGNALSMITH
#include "signalsmith-stretch.h"
#endif
#if SV_S5_HAVE_BUNGEE
#include "bungee/Bungee.h"
#endif

namespace svtest::eval {

#if SV_S5_HAVE_SIGNALSMITH
class SignalsmithStretcher final : public sv::dsp::OfflineStretcher
{
public:
    sv::dsp::StretchInfo info() const override { return { "signalsmith.stretch/1.4.0", "MIT", false, false }; }
    bool process (const sv::dsp::StretchRequest& rq, const double* const* in, std::int64_t inFrames, double* const* out,
                  std::int64_t outFrames, const std::atomic<bool>*) override
    {
        if (rq.channels <= 0 || inFrames <= 0 || outFrames <= 0) return false;
        ratio = rq.timeRatio;
        std::vector<std::vector<float>> fin ((std::size_t) rq.channels, std::vector<float> ((std::size_t) inFrames));
        std::vector<std::vector<float>> fout ((std::size_t) rq.channels, std::vector<float> ((std::size_t) outFrames, 0.f));
        for (int c = 0; c < rq.channels; ++c)
            for (std::int64_t i = 0; i < inFrames; ++i) fin[(std::size_t) c][(std::size_t) i] = (float) in[c][i];
        // a fixed seed: S5-CRITERIA.md renders with deterministic settings. The default constructor seeds
        // from std::random_device, used above ratio 2 for phase randomisation; the first run used it and
        // read T10 "differs" at x2, 44.1 kHz (S5-EVALUATION-PLAN.md section 8, run 1)
        signalsmith::stretch::SignalsmithStretch<float> st (kSeed);
        st.presetDefault (rq.channels, (float) rq.sampleRate);
        st.setTransposeFactor ((float) rq.pitchRatio);
        const bool ok = st.exact (fin, (int) inFrames, fout, (int) outFrames);
        for (int c = 0; c < rq.channels; ++c)
            for (std::int64_t i = 0; i < outFrames; ++i) out[c][i] = (double) fout[(std::size_t) c][(std::size_t) i];
        return ok;
    }
    double mapPosition (double inputFrame) const override { return inputFrame * ratio; }
    static constexpr long kSeed = 1;
private:
    double ratio = 1;
};
#endif

#if SV_S5_HAVE_BUNGEE
class BungeeStretcher final : public sv::dsp::OfflineStretcher
{
public:
    sv::dsp::StretchInfo info() const override { return { "bungee.basic/2.4.43", "MPL-2.0", false, false }; }
    bool process (const sv::dsp::StretchRequest& rq, const double* const* in, std::int64_t inFrames, double* const* out,
                  std::int64_t outFrames, const std::atomic<bool>*) override
    {
        if (rq.channels <= 0 || inFrames <= 0 || outFrames <= 0) return false;
        ratio = rq.timeRatio;
        const int rate = (int) std::lround (rq.sampleRate);
        Bungee::Stretcher<Bungee::Basic> st ({ rate, rate }, rq.channels);
        // the input with zero padding on both sides, planar with one stride, so every chunk the stretcher
        // asks for lies inside the buffer (the mute counts tell it which frames are outside the audio)
        const std::int64_t pad = std::max<std::int64_t> (4 * st.maxInputFrameCount(), 65536);
        const std::int64_t stride = inFrames + 2 * pad;
        std::vector<float> buffer ((std::size_t) (stride * rq.channels), 0.f);
        for (int c = 0; c < rq.channels; ++c)
            for (std::int64_t i = 0; i < inFrames; ++i) buffer[(std::size_t) (c * stride + pad + i)] = (float) in[c][i];
        Bungee::Request request {};
        request.position = 0;
        request.speed = 1.0 / rq.timeRatio;
        request.pitch = rq.pitchRatio;
        request.reset = true;
        request.resampleMode = resampleMode_autoOut;
        st.preroll (request);
        std::int64_t written = 0;
        for (int guard = 0; written < outFrames && guard < 1000000; ++guard)
        {
            const auto chunk = st.specifyGrain (request);
            const int muteHead = std::max (0, -chunk.begin);
            const int muteTail = (int) std::max<std::int64_t> (0, (std::int64_t) chunk.end - inFrames);
            if (chunk.begin < -pad || (std::int64_t) chunk.end > inFrames + pad) return false;   // outside the padding
            st.analyseGrain (buffer.data() + pad + chunk.begin, (intptr_t) stride, muteHead, muteTail);
            Bungee::OutputChunk oc {};
            st.synthesiseGrain (oc);
            st.next (request);
            // as the library's command line: skip the output that belongs to the preroll (before frame 0)
            const double begin = oc.request[0]->position, end = oc.request[1]->position;
            if (std::isnan (begin) || begin == end || oc.frameCount <= 0) continue;
            const int skipInput = std::max (0, (int) std::round (-begin));
            const int skip = (int) std::round (skipInput * (oc.frameCount / std::abs (end - begin)));
            for (int f = std::min (skip, oc.frameCount); f < oc.frameCount && written < outFrames; ++f, ++written)
                for (int c = 0; c < rq.channels; ++c) out[c][written] = (double) oc.data[f + c * oc.channelStride];
        }
        return written == outFrames;
    }
    double mapPosition (double inputFrame) const override { return inputFrame * ratio; }
private:
    double ratio = 1;
};
#endif

} // namespace svtest::eval
