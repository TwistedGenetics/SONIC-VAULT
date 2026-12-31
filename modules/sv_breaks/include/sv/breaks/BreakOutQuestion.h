#pragma once
// The Break Out screen without drawing (D-74; pictures 3 and 4 of docs/design/d73-break-workflow): place, name, what is
// written, and what its two buttons do. It looks at the disk through one function and writes nothing.
// An existing folder is never an answer: the button then offers the next free name. Library target sv_breaks_app.
#include "sv/breaks/BreakOutService.h"

namespace sv::breaks {

class BreakOutQuestion
{
public:
    /** What is at `folder`/`name` now. */
    struct Found { bool folderThere = false, insideLibrary = false, nameTaken = false, isFolder = false; std::size_t files = 0; };
    using Look = std::function<Found (const std::filesystem::path& folder, const std::string& name)>;
    /** The real one. Links count as something that is there; nothing is followed or opened. */
    static Look lookOnDisk (std::vector<std::filesystem::path> libraryRoots);

    struct Facts
    {
        std::string breakName;
        Tempo tempo;                                            // the break's own
        std::size_t slices = 0;
        int baseNote = defaultBaseNote;
        std::string timing;                                     // BreakView::timingText
        int sampleRate = 44100, bitDepth = 16, channels = 2;    // of the files that are written
        bool isFloat = false;
        bool likeSource = true;                                 // plain cuts in the source's own word length
        std::string soundNote {};                               // BreakView::soundNote
    };
    BreakOutQuestion (Facts, Look);

    void setFolder (std::filesystem::path);
    void setName (std::string);
    const std::filesystem::path& folder() const { return place; }
    const std::string& name() const { return typed; }
    void lookAgain();                                           // the disk may have changed

    enum class State { ready, noFolder, folderMissing, insideLibrary, badName, taken };
    State state() const { return now; }
    bool isError() const { return now != State::ready && now != State::noFolder; }
    std::string heading() const;                                // "Amen_Break, 2 bars at 170.00 BPM, 16 slices"
    std::string folderText() const;                             // "Music › Ableton › Breaks": the last three
    std::string messageLead() const;                            // bold; "This folder is already there."
    std::string message() const;
    std::string soundText() const;
    std::string tempoText() const;
    const std::string& timing() const { return facts.timing; }
    struct Line { std::string name, what, shorter {}; };      // shorter: where the name has no room
    std::vector<Line> lines() const;                            // the folder first
    std::vector<std::string> abletonSteps() const;
    std::size_t files() const { return facts.slices + 3; }

    /** "Write 19 files", or "Use “Amen Kit 2”". */
    std::string primaryText() const;
    bool primaryEnabled() const { return now == State::ready || (now == State::taken && ! free.empty()); }
    /** True: write now. False: it took the free name instead, or there is nothing to do. */
    bool press();
    const std::string& freeName() const { return free; }

    enum class Part { choose, name, cancel, primary };
    enum class Key { press, escape };                           // press: Return or Space
    enum class Action { none, done, choose, cancel, write };
    static const std::vector<Part>& order();
    static Part next (Part, bool back);
    Action key (Part, Key);

private:
    std::string outputName (const std::string&) const;          // as the folder will be called; empty: refused
    Facts facts;
    Look look;
    std::filesystem::path place;
    std::string typed, output, problem, free;
    Found found;
    State now = State::noFolder;
};

/** After the run, for people: what was written, or why not and that nothing is left. `ok` false: an error. */
struct BreakOutResult { bool ok = false, cancelled = false; std::string lead, text; };
BreakOutResult resultOf (const Result<exp::ExportOutcome>&);

} // namespace sv::breaks
