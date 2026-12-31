#pragma once
// What the editor says about how loud a sound is (D-74; approved drawings: docs/design/d73-processing, lines.png, D-75). Text and state only, no drawing.
// The Peak line is the finished edit's SAMPLE peak, the Output line what this app sent out. Neither ever says "true peak" or "clipped": the app cannot measure those here.
#include "sv/editor/Headroom.h"
#include "sv/engine/Audition.h"
#include "sv/recipe/Recipe.h"
#include <string>
#include <utility>
#include <vector>

namespace sv::editor {

/** The name of an edit's finished sound (engine::ClipLevel::sound, Headroom's id): the recipe's hash, which holds the source's too. */
std::string soundName (const recipe::Recipe& r);
/** And of the original as decoded. */
inline constexpr const char* originalSoundName = "original";

struct LoudLine
{
    enum class Look { plain, quiet, warning } look = Look::quiet;     // quiet: nothing is known; warning: with the sign
    std::string text;
    std::string button;      // "Details", "Clear", or none
    std::string note;        // at the right, small: "Original"
    std::string tooltip;
    bool details = false;    // a click on the line opens the details (over full scale only)
    bool operator== (const LoudLine&) const = default;
};

LoudLine peakLine (const Headroom&, bool original);
LoudLine outputLine (const engine::OutputReport&);

/** Behind "Details": the rows, left and right (**bold** parts). Empty when there is no report over full scale. */
struct LoudDetails { std::string title; std::vector<std::pair<std::string, std::string>> rows; };
LoudDetails loudDetails (const Headroom&, double sampleRate, int channels = 2);

/** What Turn Down to Fit would do to the edit as it is now. */
struct Fit
{
    double gainDb = 0;       // the Gain it sets
    std::string why;         // not empty: it cannot, and this is why ("Not turned down: ...")
    bool ok() const { return why.empty(); }
};
/** The peak it aims at: -0.1 dBFS. */
inline constexpr double fitPeakDb = -0.1;

/** The question before a very loud sound. */
struct LoudQuestion { std::string title, says, advice, fit; bool canFit = false; };
/** fit: nothing when Turn Down to Fit is not offered (the original, a list). */
LoudQuestion loudQuestion (const engine::ClipLevel&, const Fit* fit);

/** "+7.4", "−3.2", "0.0": one decimal, the window's minus sign, never "−0.0". */
std::string decibels (double dB, bool plus = false);
/** "7.4 dB"; "under 0.1 dB" for an excess that would be rounded away. */
std::string excess (double linearPeak);

} // namespace sv::editor
