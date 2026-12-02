#include "sv/virtual/UndoSession.h"
#include <algorithm>

namespace sv::virt {

UndoSession::UndoSession (Organiser& organiser, OtherStack other) : org (organiser), stack (std::move (other)) {}

void UndoSession::trim()
{
    if (undoOrder.size() > orderLimit) undoOrder.erase (undoOrder.begin(), undoOrder.begin() + (std::ptrdiff_t) (undoOrder.size() - orderLimit));
}

void UndoSession::push (Step s)
{
    undoOrder.push_back (s);
    redoOrder.clear();
    trim();
}

void UndoSession::otherStepRecorded()
{
    push ({ false, 0 });
    (void) org.clearRedo();     // a newer change ends the organisation redo history too
}

Result<void> UndoSession::organisation (const std::function<Result<void>()>& operation)
{
    const auto before = org.undoTopId();
    auto r = operation();
    const auto after = org.undoTopId();
    if (after && after != before)
    {
        push ({ true, *after });
        if (stack.clearRedo) stack.clearRedo();
    }
    return r;
}

void UndoSession::adoptOrganisationStep (std::int64_t journalId) { push ({ true, journalId }); }

bool UndoSession::canUndo() const
{
    for (auto it = undoOrder.rbegin(); it != undoOrder.rend(); ++it)
        if (it->organisation || (stack.canUndo && stack.canUndo())) return true;
    return false;
}

bool UndoSession::canRedo() const
{
    for (auto it = redoOrder.rbegin(); it != redoOrder.rend(); ++it)
        if (it->organisation || (stack.canRedo && stack.canRedo())) return true;
    return false;
}

bool UndoSession::nextUndoIsOrganisation() const { return ! undoOrder.empty() && undoOrder.back().organisation; }
bool UndoSession::nextRedoIsOrganisation() const { return ! redoOrder.empty() && redoOrder.back().organisation; }

std::string UndoSession::undoLabel() const
{
    if (undoOrder.empty()) return {};
    return undoOrder.back().organisation ? org.undoLabel() : (stack.undoLabel ? stack.undoLabel() : std::string());
}

std::string UndoSession::redoLabel() const
{
    if (redoOrder.empty()) return {};
    return redoOrder.back().organisation ? org.redoLabel() : (stack.redoLabel ? stack.redoLabel() : std::string());
}

Result<void> UndoSession::undo()
{
    while (! undoOrder.empty())
    {
        const Step s = undoOrder.back();
        if (! s.organisation)
        {
            // The application's stack keeps at most 200 steps: an entry it no longer has is skipped.
            if (! stack.canUndo || ! stack.canUndo()) { undoOrder.pop_back(); continue; }
            if (! stack.undo()) return fail (ErrorCode::conflict, "The change could not be undone.");
            undoOrder.pop_back();
            redoOrder.push_back (s);
            return {};
        }
        undoOrder.pop_back();
        if (org.undoTopId() != s.journalId)
            return fail (ErrorCode::conflict, "Another change to the organisation is newer; this step is kept in the history and can be undone from there.");
        if (auto r = org.undo(); ! r) return r;
        redoOrder.push_back (s);
        return {};
    }
    return fail (ErrorCode::nothingToUndo, "There is nothing to undo.");
}

Result<void> UndoSession::redo()
{
    while (! redoOrder.empty())
    {
        const Step s = redoOrder.back();
        redoOrder.pop_back();
        if (! s.organisation)
        {
            if (! stack.canRedo || ! stack.canRedo()) continue;
            if (! stack.redo()) { redoOrder.push_back (s); return fail (ErrorCode::conflict, "The change could not be redone."); }
            undoOrder.push_back (s);
            return {};
        }
        if (org.redoTopId() != s.journalId)
            return fail (ErrorCode::conflict, "The organisation history changed; this step cannot be redone from here.");
        if (auto r = org.redo(); ! r) return r;
        undoOrder.push_back (s);
        return {};
    }
    return fail (ErrorCode::nothingToUndo, "There is nothing to redo.");
}

bool UndoSession::canUndoEarlier() const
{
    if (std::any_of (undoOrder.begin(), undoOrder.end(), [] (const Step& s) { return s.organisation; })) return false;
    return org.canUndo();
}

std::string UndoSession::undoEarlierLabel() const { return canUndoEarlier() ? org.undoLabel() : std::string(); }

Result<void> UndoSession::undoEarlier()
{
    if (! canUndoEarlier()) return fail (ErrorCode::nothingToUndo, "There is no earlier organisation change to undo.");
    const auto id = org.undoTopId();
    if (auto r = org.undo(); ! r) return r;
    redoOrder.push_back ({ true, *id });
    return {};
}

} // namespace sv::virt
