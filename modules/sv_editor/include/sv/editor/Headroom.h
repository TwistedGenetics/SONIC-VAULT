#pragma once
// What the editor knows about the peak of the edit that is open (D-73, Review 12 section 4). No interface shows it yet: the lines it is for wait for the
// owner's approval (docs/design/d73-processing). It decides one thing: which number, if any, may be shown for the edit as it is NOW.
//   - It is the SAMPLE peak of the finished render, after gain and normalising (render::peakReport). Not the true peak, not what a device gets.
//   - The moment the edit changes the old number is gone (wanted()). A report that comes later for another edit is dropped, in whatever order reports come.
//   - A render that failed, or that holds a value that is not a number, has no peak: it is never "quiet" and never "fits".
//   - Exactly 0 dBFS is not over.
// Nothing here turns a sound down. A message-thread object: a worker renders and measures, and posts the report with the id it was asked for.
#include "sv/render/PeakReport.h"
#include <string>
#include <utility>

namespace sv::editor {

class Headroom
{
public:
    enum class State { nothing, measuring, silent, fits, over, failed };

    /** The edit is now this one. The id names a render completely (the render key's digest, or the recipe's hash within one run of the app): the same id is the same
        sound, so a number that is known for it stays. An edit that failed is measured again. */
    void wanted (std::string id)
    {
        if (id == current && now != State::failed) return;
        current = std::move (id);
        now = State::measuring;
        last = {};
        why.clear();
    }
    /** A render was measured. False: it is not the edit as it is now, and nothing was changed. */
    bool measured (const std::string& id, const render::PeakReport& r)
    {
        if (now == State::nothing || id != current) return false;
        if (r.notFinite > 0) { fail (std::to_string (r.notFinite) + " samples of this edit are not numbers"); return true; }
        last = r;
        why.clear();
        now = r.overFullScale > 0 ? State::over : r.peak > 0 ? State::fits : State::silent;
        return true;
    }
    /** It could not be rendered. False: that was another edit. */
    bool failed (const std::string& id, std::string reason)
    {
        if (now == State::nothing || id != current) return false;
        fail (std::move (reason));
        return true;
    }

    State state() const { return now; }
    const std::string& id() const { return current; }
    /** Why there is no peak (failed only). */
    const std::string& reason() const { return why; }
    /** The report, or null while there is none for the edit as it is now. */
    const render::PeakReport* report() const { return now == State::silent || now == State::fits || now == State::over ? &last : nullptr; }

private:
    void fail (std::string reason) { now = State::failed; last = {}; why = std::move (reason); }
    State now = State::nothing;
    std::string current, why;
    render::PeakReport last;
};

} // namespace sv::editor
