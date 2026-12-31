#include "sv/breaks/Target.h"

namespace sv::breaks {

Result<TargetPlan> planTarget (const SourceRegion& region, const Tempo& source, const Tempo& target, const std::vector<SourceFrame>& starts)
{
    if (auto ok = checkRegion (region); ! ok) return ok.error();
    if (target.origin == TempoOrigin::source) return Error { errc::badTarget, "The target tempo must be typed or come from a song project." };
    const auto ratio = over (source.bpm, target.bpm);
    if (! ratio || source.bpm.num <= 0) return Error { errc::badTarget, "Both tempos are needed." };
    if (less (*ratio, minRatio) || less (maxRatio, *ratio))
        return Error { errc::badTarget, "From " + bpmText (source.bpm) + " to " + bpmText (target.bpm) + " BPM is more than four times faster or slower." };
    if (starts.empty() || starts.front().value != region.start)
        return Error { errc::badSlices, "The first slice must start where the selected part starts." };
    TargetPlan out { source, target, *ratio, starts, {}, region.length(), 0 };
    for (std::size_t i = 0; i < starts.size(); ++i)
    {
        if (starts[i].value >= region.end || (i > 0 && starts[i] <= starts[i - 1]))
            return Error { errc::badSlices, "Slice " + std::to_string (i + 1) + " is not inside the selected part, after the one before it." };
        const auto to = roundedTimes (starts[i].value - region.start, *ratio, Rounding::halfEven);
        if (! to) return Error { errc::badTarget, "The break is too long." };
        out.to.push_back (TargetFrame { *to });
    }
    const auto length = roundedTimes (region.length(), *ratio, Rounding::halfEven);
    if (! length) return Error { errc::badTarget, "The break is too long." };
    out.targetLength = *length;
    return out;
}

} // namespace sv::breaks
