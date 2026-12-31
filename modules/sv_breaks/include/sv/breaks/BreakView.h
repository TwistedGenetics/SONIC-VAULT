#pragma once
// The Break view without drawing (D-74; drawings: docs/design/d73-break-workflow, approved D-75): what it shows, in words
// and numbers, and what its controls do. All edits go through the editor's session, so Undo is the editor's own.
// It never renders, plays or writes. The interface's thread. Library target sv_breaks_app.
#include "sv/breaks/EditorSlices.h"
#include "sv/breaks/Target.h"
#include "sv/breaks/TimeWays.h"

namespace sv::breaks {

/** What the slices are now, read from the markers: none of the three when a person placed or moved them, or they fit another grid. */
enum class SliceChoice { own, hits, eighth, sixteenth };
enum class TargetChoice { typed, project };

class BreakView
{
public:
    /** `session` must outlive this. `projects`: the song projects this sample is in (projectTemposOf). */
    BreakView (editor::EditSession& session, std::string name, ProjectTempos projects = {}, render::RenderOptions options = {});

    /** Undo, or an edit elsewhere, changed the session: the number of bars that belonged to these markers comes back with them. */
    void refresh();

    // ---- the selected part
    SourceRegion region() const { return regionOf (edit); }
    const std::string& name() const { return title; }
    void setName (std::string n) { title = std::move (n); }
    std::string partText() const;                               // "1.412 s to 4.235 s"
    std::string formatText() const;                             // "124,518 frames, 44.1 kHz stereo"

    // ---- 1 Original tempo. Bars are stated by a person: 0 until then. Nothing is detected.
    int bars() const { return stated; }
    /** Slices on 1/8 or 1/16 follow, in the same undo step. False, with refusal(): not 1 to 64, or no usable tempo. */
    bool setBars (int);
    bool stepBars (int by) { return setBars (stated + by); }
    bool canStep (int by) const { return stated + by >= minBars && stated + by <= maxBars; }
    bool setBarsText (std::string_view text);
    Result<Tempo> tempo() const;
    std::string tempoText() const;                              // "170.00", or a dash
    std::string tempoNote() const;

    // ---- 2 Slices
    SliceChoice choice() const;
    bool canChoose (SliceChoice) const;
    /** One undo step. Markers a person placed, and those with slices in the library, stay. */
    bool choose (SliceChoice);
    std::size_t sliceCount() const { return edit.slices().size() + 1; }
    /** Where the slices start, the first at the part's start. */
    std::vector<std::int64_t> starts() const;
    std::string sliceNote() const;
    /** How the MIDI notes will lie: straight on a grid, or the break's own timing (Review 13, ruling 6). */
    std::string timingText() const;
    /** What of the edit is not in the slices as in the whole break, for the Break Out screen; empty when nothing is. */
    std::string soundNote() const;
    Result<std::vector<GridLine>> grid (Division) const;
    /** The lines to draw: 1/16 when that is chosen, else 1/8. Empty without a tempo. */
    std::vector<GridLine> lines() const;

    // ---- 3 Target tempo. Only shown and worked out here: it never reaches Break Out.
    TargetChoice targetChoice() const { return source; }
    void setTargetChoice (TargetChoice);
    const std::string& typedText() const { return typed; }
    /** False, with refusal(), when it is no tempo; the text stays. Empty: no target. */
    bool typeTarget (std::string_view text);
    const std::vector<Tempo>& projects() const { return inProjects.tempos; }
    int project() const { return chosenProject; }               // -1: none chosen
    void chooseProject (int);
    std::optional<Tempo> target() const;
    std::string targetText() const;                             // "2.824 s → 2.759 s", or what is missing
    std::string targetNote() const;                             // "a little faster", "from this song project"
    struct Way { std::string name; bool available = false; std::string badge, reason; };
    std::vector<Way> ways() const;

    // ---- the bar at the top and at the foot
    bool canUndo() const { return edit.canUndo(); }
    std::string undoText() const;                               // "Undo Beat Grid Slices"
    bool undo();
    std::string breakOutText() const;                           // "Break Out 16 slices…"
    /** Why Break Out cannot be opened; empty when it can. */
    std::string whyNoBreakOut() const;
    /** Of the last thing that was refused; empty after one that worked. */
    const std::string& refusal() const { return refused; }

    // ---- keyboard. Tab goes through these in this order; the arrows move inside one.
    enum class Part { views, undo, close, barsLess, bars, barsMore, slices, target, tempo, play, breakOut };
    enum class Key { left, right, up, down, press };            // press: Return or Space
    enum class Action { none, done, showEdit, close, play, breakOut };
    static const std::vector<Part>& order();
    static Part next (Part, bool back);
    static const char* nameOf (Part);                           // what a screen reader says
    Action key (Part, Key);

private:
    struct Remembered { SourceRegion region; std::vector<std::int64_t> frames; int bars; };
    void remember();
    bool fits (Division) const;
    bool put (Division);
    bool no (std::string why) { refused = std::move (why); return false; }
    bool yes() { refused.clear(); return true; }

    editor::EditSession& edit;
    std::string title;
    ProjectTempos inProjects;
    render::RenderOptions renderOptions;
    int stated = 0;
    TargetChoice source = TargetChoice::typed;
    std::string typed;
    int chosenProject = -1;
    bool noHits = false;
    std::string refused;
    std::vector<Remembered> memory;
    std::vector<std::int64_t> seen;
    SourceRegion seenRegion;
};

} // namespace sv::breaks
