#pragma once
// The browser's selection (SV-BETA-022, D-57): which samples the person chose, by what they are and never by the row they
// were on. A list is made again whenever something is searched, sorted, scanned or edited, and a row number then names
// another sample; an identity does not. No JUCE and no database here, so the rules are tested alone.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace sv::gui {

/** The two sample lists of the main window (D-61): the library's (above; the only one while Groups is closed) and the one
    of the folder chosen in Groups (below). */
enum class ListId { library, groups };

/** What a listed row is: a catalogue sample, a virtual sample, or a reference from a restored backup that matched
    nothing yet (screen 07). */
enum class RowKind { original, virtualSample, pending };

/** A row's identity: its row id and its kind together. A catalogue sample's id is sample_files.id; the other two are
    listed with negative ids, and a virtual sample and a pending reference can have the same one. `uuid` says which sample
    had that id when it was chosen (SV-ENG-005); a listed row does not carry it, so it takes part in a comparison only
    when both have one. */
struct RowIdentity
{
    std::int64_t id = 0;
    RowKind kind = RowKind::original;
    std::string uuid = {};
    bool operator== (const RowIdentity& o) const { return id == o.id && kind == o.kind && (uuid.empty() || o.uuid.empty() || uuid == o.uuid); }
};

class SelectionSet
{
public:
    struct Hash { std::size_t operator() (const RowIdentity& r) const noexcept { return std::hash<std::int64_t>() (r.id * 4 + (std::int64_t) r.kind); } };
    /** The chosen rows, in the order they were chosen (a range in list order). */
    const std::vector<RowIdentity>& items() const { return order; }
    std::size_t size() const { return order.size(); }
    bool empty() const { return order.empty(); }
    bool contains (const RowIdentity& r) const { return set.count (r) > 0; }
    /** Where a Shift-click's range starts: the last row clicked without Shift. */
    const std::optional<RowIdentity>& anchor() const { return anchorRow; }
    /** The chosen row the inspector shows: the one clicked last, or the last one still chosen. Nothing when none is. */
    const std::optional<RowIdentity>& primary() const { return primaryRow; }

    /** A click: this row alone. */
    void setOnly (const RowIdentity& r) { order.assign (1, r); set.clear(); set.insert (r); anchorRow = primaryRow = r; }
    /** A Command-click: adds the row, or takes it out. Returns whether it is chosen now. */
    bool toggle (const RowIdentity& r)
    {
        anchorRow = r;
        if (! contains (r)) { order.push_back (r); set.insert (r); primaryRow = r; return true; }
        remove ({ r });
        return false;
    }
    /** A Shift-click: exactly the rows from the anchor to the one clicked (`clicked`, the one the inspector shows). The
        anchor stays, so another Shift-click makes the range again from the same place. */
    void setRange (std::vector<RowIdentity> rows, const RowIdentity& clicked) { assign (std::move (rows)); primaryRow = contains (clicked) ? std::optional<RowIdentity> (clicked) : last(); }
    /** Command-A: every row given. The inspector keeps the row it showed when that is one of them. */
    void setAll (std::vector<RowIdentity> rows)
    {
        const auto shown = primaryRow;
        assign (std::move (rows));
        if (! shown || ! contains (*shown)) primaryRow = order.empty() ? std::nullopt : std::optional<RowIdentity> (order.front());
        if (! anchorRow || ! contains (*anchorRow)) anchorRow = primaryRow;
    }
    void clear() { order.clear(); set.clear(); anchorRow.reset(); primaryRow.reset(); }
    void remove (const std::vector<RowIdentity>& rows)
    {
        const std::unordered_set<RowIdentity, Hash> gone (rows.begin(), rows.end());
        keepOnly ([&] (const RowIdentity& r) { return gone.count (r) == 0; });
    }
    /** Drops the rows `keep` refuses (deleted from the library, taken out of the collection). Returns how many went. */
    std::size_t keepOnly (const std::function<bool (const RowIdentity&)>& keep)
    {
        std::vector<RowIdentity> kept;
        for (const auto& r : order) if (keep (r)) kept.push_back (r); else set.erase (r);
        const auto n = order.size() - kept.size();
        order = std::move (kept);
        if (primaryRow && ! contains (*primaryRow)) primaryRow = last();
        return n;
    }

    /** Drops the rows that are no longer in the library, and where a range starts when that is one of them. */
    void forget (const std::function<bool (const RowIdentity&)>& there)
    {
        keepOnly (there);
        if (anchorRow && ! there (*anchorRow)) anchorRow.reset();
    }

private:
    std::optional<RowIdentity> last() const { return order.empty() ? std::nullopt : std::optional<RowIdentity> (order.back()); }
    void assign (std::vector<RowIdentity> rows)
    {
        order.clear(); set.clear();
        order.reserve (rows.size()); set.reserve (rows.size());
        for (const auto& r : rows) if (set.insert (r).second) order.push_back (r);
    }
    std::vector<RowIdentity> order;
    std::unordered_set<RowIdentity, Hash> set;
    std::optional<RowIdentity> anchorRow, primaryRow;
};

} // namespace sv::gui
