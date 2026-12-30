#include "sv/virtual/UndoSession.h"
#include "sv/db/Database.h"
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

void UndoSession::otherStepsDropped (const std::vector<std::size_t>& undoSteps, const std::vector<std::size_t>& redoSteps)
{
    auto drop = [] (std::vector<Step>& order, const std::vector<std::size_t>& places)
    {
        std::size_t place = 0;                                  // both lists end with their newest step
        for (std::size_t i = order.size(); i-- > 0;)
        {
            if (order[i].organisation) continue;
            if (std::find (places.begin(), places.end(), place++) != places.end()) order.erase (order.begin() + (std::ptrdiff_t) i);
        }
    };
    drop (undoOrder, undoSteps);
    drop (redoOrder, redoSteps);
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

Result<void> UndoSession::nameNew (NodeId id, std::string_view name)
{
    const auto newest = nextUndoStep();
    return newest && newest == org.undoTopId() && ! canRedo() ? org.nameNew (id, name) : org.rename (id, name);
}

void UndoSession::adoptOrganisationStep (std::int64_t journalId)
{
    // As organisation(): a newer organisation step ends the other stack's redo history.
    push ({ true, journalId });
    if (stack.clearRedo) stack.clearRedo();
}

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
            const auto did = stack.undo().kind;
            if (did == StepResult::Kind::failed) return fail (errc::conflict, "The change could not be undone.");
            undoOrder.pop_back();
            if (did == StepResult::Kind::done) redoOrder.push_back (s);
            return {};
        }
        undoOrder.pop_back();
        if (org.undoTopId() != s.journalId)
            return fail (errc::conflict, "Another change to the organisation is newer; this step is kept in the history and can be undone from there.");
        if (auto r = org.undo(); ! r) return r;
        redoOrder.push_back (s);
        return {};
    }
    return fail (errc::nothingToUndo, "There is nothing to undo.");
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
            const auto did = stack.redo().kind;
            if (did == StepResult::Kind::failed) { redoOrder.push_back (s); return fail (errc::conflict, "The change could not be redone."); }
            if (did == StepResult::Kind::done) undoOrder.push_back (s);
            return {};
        }
        if (org.redoTopId() != s.journalId)
            return fail (errc::conflict, "The organisation history changed; this step cannot be redone from here.");
        if (auto r = org.redo(); ! r) return r;
        undoOrder.push_back (s);
        return {};
    }
    return fail (errc::nothingToUndo, "There is nothing to redo.");
}

Result<void> UndoSession::redoMany (std::size_t count)
{
    const auto undoWas = undoOrder, redoWas = redoOrder;
    const auto back = [&] (Error e) { undoOrder = undoWas; redoOrder = redoWas; return Result<void> (std::move (e)); };
    if (count > redoOrder.size()) return fail (errc::nothingToUndo, "There is nothing to redo.");
    for (std::size_t i = 0; i < count; ++i)       // only organisation steps: the other stack cannot be taken back here
        if (! redoOrder[redoOrder.size() - 1 - i].organisation) return fail (errc::notAllowed, "Another kind of change lies in between.");
    try
    {
        db::Transaction t (org.database());
        for (std::size_t i = 0; i < count; ++i) if (auto r = redo(); ! r) return back (r.error());
        t.commit();
        return {};
    }
    catch (const db::Error& e) { return back (fail (errc::database, e.what())); }
}

std::vector<std::optional<std::int64_t>> UndoSession::redoSteps() const
{
    std::vector<std::optional<std::int64_t>> out;
    for (auto it = redoOrder.rbegin(); it != redoOrder.rend(); ++it) out.push_back (it->organisation ? std::optional<std::int64_t> (it->journalId) : std::nullopt);
    return out;
}

std::optional<std::int64_t> UndoSession::nextUndoStep() const
{
    if (undoOrder.empty() || ! undoOrder.back().organisation) return std::nullopt;
    return undoOrder.back().journalId;
}

std::optional<std::int64_t> UndoSession::nextRedoStep() const
{
    if (redoOrder.empty() || ! redoOrder.back().organisation) return std::nullopt;
    return redoOrder.back().journalId;
}

Result<void> UndoSession::undoneElsewhere (std::int64_t journalId)
{
    // After the other Organiser's undo the step is the journal's next redo step.
    if (nextUndoStep() != journalId || org.redoTopId() != journalId)
        return fail (errc::conflict, "The organisation history does not show that step as undone.");
    redoOrder.push_back (undoOrder.back());
    undoOrder.pop_back();
    return {};
}

Result<void> UndoSession::redoneElsewhere (std::int64_t journalId)
{
    if (nextRedoStep() != journalId || org.undoTopId() != journalId)
        return fail (errc::conflict, "The organisation history does not show that step as redone.");
    undoOrder.push_back (redoOrder.back());
    redoOrder.pop_back();
    return {};
}

bool UndoSession::canUndoEarlier() const
{
    if (std::any_of (undoOrder.begin(), undoOrder.end(), [] (const Step& s) { return s.organisation; })) return false;
    return org.canUndo();
}

std::string UndoSession::undoEarlierLabel() const { return canUndoEarlier() ? org.undoLabel() : std::string(); }

Result<void> UndoSession::undoEarlier()
{
    if (! canUndoEarlier()) return fail (errc::nothingToUndo, "There is no earlier organisation change to undo.");
    const auto id = org.undoTopId();
    if (auto r = org.undo(); ! r) return r;
    redoOrder.push_back ({ true, *id });
    return {};
}

} // namespace sv::virt
