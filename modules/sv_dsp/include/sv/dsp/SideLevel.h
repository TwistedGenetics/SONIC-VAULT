#pragma once
// D-63 (owner decision R06-07): how much stereo two channels hold, measured, for the notice at the sample editor's Stereo width.
// M = (L + R) / 2 and S = (L - R) / 2 as in StereoWidth.h; the measure is 10 log10 (sum S^2 / sum M^2) over the part that is edited, in dB.
// A constant offset (DC) is left out of both: nobody hears it, and width would only move it. The measure does not depend on how loud the sound is. No decision about the sound itself: a narrow sample is not a faulty one.
//
// The limit, PROVISIONAL (for the reviewer). The strongest setting, 200 %, doubles the side; 0 % takes it away. So the most that the control can do to
// the sound as a whole follows from the measure alone, whatever the side is made of (r = the side's share of the middle, as an amplitude):
//   the side in step with the middle (a sound a little to one side): the channels then differ by 20 log10 ((1 + 2 r) / (1 - 2 r)) dB at 200 %;
//   the side unrelated to the middle (room, hats, noise): left and right are then alike to (1 - 4 r^2) / (1 + 4 r^2).
// At -31 dB that is 0.98 dB and 0.994. Published smallest differences that listeners notice are 0.5 to 1 dB between the ears, and 0.96 against 1. Below
// the limit the whole travel of the control stays inside the larger of the two for both kinds. That is arithmetic on published figures, not a listening test,
// and it is about the part as a whole: a quiet wide sound between loud ones in the middle can be heard although the whole lies below the limit.
#include <atomic>
#include <cstdint>
#include <optional>

namespace sv::dsp {

inline constexpr double littleStereoDb = -31.0;

enum class StereoContent
{
    silent,     // nothing in either channel: nothing to say
    same,       // both channels the same, sample for sample: width changes nothing
    little,     // a side at or below littleStereoDb
    stereo      // more than that, one silent channel and opposite channels included
};

struct SideLevel
{
    double middle = 0, side = 0;     // mean squares, without the offset
    bool identical = true;           // every sample of the two channels is the same
    StereoContent content() const;
    /** The side against the middle in dB; -infinity without a side, +infinity without a middle. Meaningless when silent. */
    double decibels() const;
};

/** One pass over `frames` of two channels. Nothing when `cancelled` becomes true on the way. Not for the audio thread nor the message thread. */
std::optional<SideLevel> measureSideLevel (const float* left, const float* right, std::int64_t frames, const std::atomic<bool>* cancelled = nullptr);

} // namespace sv::dsp
