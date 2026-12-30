#pragma once
// One Edit > Undo for the interface (Stream B; for AppModel, see
// design/organisation/proposals/toggle-collapsed.md). Phase 1 keeps its metadata edits on its own
// session stack; organisation steps are in the persistent journal (Organiser). This class keeps the
// order of both kinds within the session, so Undo and Redo always take the newest step of either kind.
//
// Session rule: undo() and canUndo() reach only steps made in this session. Organisation steps from
// earlier sessions stay in the journal and are reached only through undoEarlier(), so code that
// undoes "everything" (the self-test scripts' `while (canUndo()) undo();`) can never undo a person's
// earlier organisation history. An organisation undo or redo that is refused (rows changed elsewhere)
// returns the error and leaves the session's list without that step, so such loops always end; the
// step itself stays in the journal.
#include "sv/virtual/Organiser.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sv::virt {

class UndoSession
{
public:
    /** What the application's stack did with its newest step: applied it (true), could not (false: it stays where it
        was, as in Phase 1), or dropped it, because nothing it changed is in the library any more (gone, SV-ENG-005). */
    struct StepResult
    {
        enum class Kind { failed, done, gone } kind;
        StepResult (bool applied) : kind (applied ? Kind::done : Kind::failed) {}
        StepResult (Kind k) : kind (k) {}
    };
    /** The application's own (metadata) undo stack. */
    struct OtherStack
    {
        std::function<bool()> canUndo, canRedo;
        std::function<StepResult()> undo, redo;
        std::function<std::string()> undoLabel, redoLabel;
        std::function<void()> clearRedo;        // a newer organisation step ends this stack's redo history
    };

    UndoSession (Organiser& organiser, OtherStack other);

    /** Call after the application pushed a step on its own stack: it becomes the newest step, and
        every redo (both kinds) is dropped. */
    void otherStepRecorded();
    /** Call after the application took steps out of its own stacks, wherever they were: their places, counted from the
        newest (0 = the step Undo, or Redo, would have taken next of that stack), as they were before. The order of all
        other steps stays. */
    void otherStepsDropped (const std::vector<std::size_t>& undoSteps, const std::vector<std::size_t>& redoSteps);
    /** Runs an organisation operation; when it recorded a step, that step becomes the newest. */
    /** The name typed for a node just made, to be run inside organisation(): it joins the step that made it (Organiser::nameNew) only while that
        is the newest step of all and there is nothing to redo, of either kind; else it is a step of its own, and Undo takes it back first. */
    Result<void> nameNew (NodeId id, std::string_view name);
    Result<void> organisation (const std::function<Result<void>()>& operation);
    /** A step recorded in this session through another Organiser on the same database (a restore
        on a background connection): adopt it by its journal id. */
    void adoptOrganisationStep (std::int64_t journalId);

    bool canUndo() const;
    bool canRedo() const;
    std::string undoLabel() const;
    std::string redoLabel() const;
    Result<void> undo();
    Result<void> redo();
    /** The next `count` redo steps, or none of them: when one is refused, all stay as they were, in the library and in the redo order (SV-ENG-047). */
    Result<void> redoMany (std::size_t count);
    /** What Redo would take, next first: the journal id of an organisation step, nothing for a step of the other stack. */
    std::vector<std::optional<std::int64_t>> redoSteps() const;
    /** The newest step undo()/redo() would take is an organisation step (the interface refreshes the tree). */
    bool nextUndoIsOrganisation() const;
    bool nextRedoIsOrganisation() const;
    /** The journal id of the organisation step undo()/redo() would take next; nothing when the next step
        is the other stack's, or there is none. */
    std::optional<std::int64_t> nextUndoStep() const;
    std::optional<std::int64_t> nextRedoStep() const;
    /** That organisation step was undone (redone) through another Organiser on the same database (a large
        step on a background connection, SV-R26): it moves as undo() (redo()) would move it, without being
        applied again. Refused, changing nothing, unless it is the next step and the journal agrees. */
    Result<void> undoneElsewhere (std::int64_t journalId);
    Result<void> redoneElsewhere (std::int64_t journalId);

    /** Organisation steps from earlier sessions, when nothing from this session is left to undo there. */
    bool canUndoEarlier() const;
    std::string undoEarlierLabel() const;
    Result<void> undoEarlier();

    /** Steps kept in the session's order (older entries are dropped; the Phase 1 stack keeps 200). */
    static constexpr std::size_t orderLimit = 400;

private:
    struct Step { bool organisation = false; std::int64_t journalId = 0; };
    void trim();
    void push (Step s);
    Organiser& org;
    OtherStack stack;
    std::vector<Step> undoOrder, redoOrder;
};

} // namespace sv::virt
