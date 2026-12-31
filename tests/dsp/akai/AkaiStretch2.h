#pragma once
// PROTOTYPE, never shipped (D-70): tg.akai.*/2, the Classic Akai style with a fixed rule for places that fit equally well. It is not
// part of sv_dsp; the app does not call it and no recipe can name it. Rule, limits: docs/research/editor/AKAI-TIE-CRITERIA-1.md and -2.md.
// classic and hard do not search, so they are the same as /1; they are here only so that this can be shown.
#include "sv/dsp/AkaiStretch.h"

namespace sv::dsp::proto {

const char* akaiMethod2 (AkaiMode);

class AkaiStretcher2 : public OfflineStretcher
{
public:
    AkaiStretcher2 (AkaiMode mode, int cycleLength) : mode_ (mode), cycle_ (cycleLength) {}
    using Join = AkaiStretcher::Join;

    StretchInfo info() const override;
    bool process (const StretchRequest&, const double* const* in, std::int64_t inFrames,
                  double* const* out, std::int64_t outFrames, const std::atomic<bool>* cancel) override;
    double mapPosition (double inputFrame) const override { return inputFrame * ratio_; }
    const std::vector<Join>& joins() const { return joins_; }

private:
    AkaiMode mode_;
    int cycle_;
    double ratio_ = 1;
    std::vector<Join> joins_;
};

} // namespace sv::dsp::proto
