#include "OrgNodes.h"
#include "sv/virtual/Destinations.h"
#include "sv/core/Util.h"
#include <algorithm>

namespace sv::gui {

namespace {
bool insideOf (virt::Organiser& o, std::optional<std::int64_t> candidate, std::int64_t dragged)
{
    // Whether `candidate` is `dragged` or anything inside it (a drop there would make a cycle).
    for (int guard = 0; candidate && guard <= virt::maxDepth; ++guard)
    {
        if (*candidate == dragged) return true;
        auto info = o.node (virt::NodeId { *candidate });
        if (! info || ! info->parent) return false;
        candidate = info->parent->value;
    }
    return false;
}
juce::String quotedName (const std::string& s) { return juce::String::fromUTF8 (("\xE2\x80\x9C" + s + "\xE2\x80\x9D").c_str()); }
DropPlan askFolder (DropPlan plan, const virt::NodeInfo& divider)
{
    plan.mode = DragView::Mode::into;
    plan.parent = divider.id.value;
    plan.askFolder = true;
    plan.title = "Make a new folder in " + juce::String::fromUTF8 (divider.name.c_str());
    plan.hint = "A divider holds folders: you are asked for the folder's name.";
    return plan;
}
bool inGroups (AppModel& model, std::int64_t node)
{
    if (node <= 0) return false;
    const auto a = virt::areaOf (model.organisation(), virt::NodeId { node });
    return a && *a == virt::Area::groups;
}
} // namespace

void nudgeNode (AppModel& model, std::int64_t node, int by)
{
    auto& o = model.organisation();
    const auto info = o.node (virt::NodeId { node });
    if (! info) return;
    const auto all = o.children (info->parent);
    if (! all) return;
    std::vector<virt::NodeId> beside;
    for (auto s : *all) { if (! info->parent) if (auto si = o.node (s); ! si || si->kind != info->kind) continue; beside.push_back (s); }
    const auto at = std::find (beside.begin(), beside.end(), info->id);
    if (at == beside.end() || (by < 0 ? at == beside.begin() : at + 1 == beside.end())) return;
    const auto other = by < 0 ? *(at - 1) : *(at + 1);
    // The position counts every node there but the moved one, whatever area shows it.
    std::size_t position = 0;
    for (auto s : *all) { if (s == info->id) continue; if (s == other) break; ++position; }
    if (by > 0) ++position;
    model.organise ("Could not move it", [&] { return o.move (info->id, info->parent, position); });
}

bool isEditorTile (const juce::var& d) { return d.isObject() && d.hasProperty ("sonicVaultEditorTile"); }

juce::var DraggedItems::toVar() const
{
    auto* o = new juce::DynamicObject();
    juce::Array<juce::var> r, ids;
    for (const auto& x : refs) r.add (juce::String (x.kind == virt::ItemRef::Kind::virtualSample ? "v" : "s") + juce::String (x.id));
    for (auto id : itemIds) ids.add ((juce::int64) id);
    o->setProperty ("sonicVaultItems", r);
    o->setProperty ("itemIds", ids);
    o->setProperty ("fromNode", (juce::int64) fromNode);
    o->setProperty ("name", firstName);
    return juce::var (o);
}

std::optional<DraggedItems> DraggedItems::fromVar (const juce::var& d)
{
    if (! d.isObject()) return std::nullopt;
    const auto list = d.getProperty ("sonicVaultItems", {}), numbers = d.getProperty ("itemIds", {});
    const auto* r = list.getArray();
    if (r == nullptr || r->isEmpty()) return std::nullopt;
    DraggedItems out;
    for (const auto& x : *r)
    {
        const auto s = x.toString();
        out.refs.push_back ({ s.startsWithChar ('v') ? virt::ItemRef::Kind::virtualSample : virt::ItemRef::Kind::sample, (std::int64_t) s.substring (1).getLargeIntValue() });
    }
    if (const auto* ids = numbers.getArray()) for (const auto& x : *ids) out.itemIds.push_back ((std::int64_t) (juce::int64) x);
    if (out.itemIds.size() != out.refs.size()) out.itemIds.clear();
    out.fromNode = (std::int64_t) (juce::int64) d.getProperty ("fromNode", 0);
    out.firstName = d.getProperty ("name", "").toString();
    return out;
}

juce::String groupsWordOf (AppModel& model, std::int64_t node, virt::NodeKind kind)
{
    if (kind != virt::NodeKind::group) return kindWordOf (kind);
    const auto info = model.organisation().node (virt::NodeId { node });
    return info && info->parent ? "group" : "divider";
}

DropPlan planNodeOn (AppModel& model, std::int64_t dragged, const NodeRow& row, float y, bool copy)
{
    DropPlan plan;
    auto& o = model.organisation();
    auto draggedInfo = o.node (virt::NodeId { dragged });
    if (! draggedInfo || row.id <= 0 || ! row.node || row.id == dragged) return plan;
    const auto kind = draggedInfo->kind;
    auto target = o.node (virt::NodeId { row.id });
    if (! target) return plan;
    const float zone = (y - row.top) / row.height;
    const bool into = row.heading ? row.groups || zone >= 0.25f : (zone >= 0.25f && zone <= 0.75f);
    auto refuse = [&] (juce::String title, juce::String hint) { plan.mode = DragView::Mode::deny; plan.target = row.id; plan.title = std::move (title); plan.hint = std::move (hint); return plan; };
    const auto word = juce::String (kindWordOf (kind));
    if (row.groups && row.heading && kind == virt::NodeKind::group)
    {
        // Groups (D-61): a divider goes before or after a divider; putting it inside one is in the menu, "Move to...".
        const auto top = o.children (std::nullopt);
        if (! top) return plan;
        std::size_t index = 0;
        for (auto s : *top) { if (s.value == dragged) continue; if (s.value == row.id) break; ++index; }
        const bool after = zone >= 0.5f;
        plan.mode = DragView::Mode::insert;
        plan.position = index + (after ? 1 : 0);
        plan.lineY = after ? row.top + row.height : row.top;
        plan.lineX = row.lineX;
        plan.after = after;
        return plan;
    }
    if (into)
    {
        if (insideOf (o, row.id, dragged))
            return refuse ("A " + word + " can't go inside its own sub-folder.", "Drop it on another folder, or between rows.");
        if (! virt::childAllowed (target->kind, kind))
            return refuse ("A " + word + " can't go inside a " + juce::String (kindWordOf (target->kind)) + ".",
                           target->kind == virt::NodeKind::collection || target->kind == virt::NodeKind::smartFolder ? "Collections and smart folders hold no folders. Drop it between rows."
                                                                                                                       : "Drop it on a group, a folder or between rows.");
        plan.mode = DragView::Mode::into;
        plan.target = row.id;
        plan.parent = row.id;
        plan.title = (copy ? "Copy " : "Move ") + quotedName (draggedInfo->name) + " into " + juce::String::fromUTF8 (target->name.c_str());
        plan.hint = juce::String::fromUTF8 (copy ? "Release \xE2\x8C\xA5 to move instead." : "Hold \xE2\x8C\xA5 to copy instead.");
        if (row.collapsed && row.hasChildren) plan.hint += " Waiting here opens the folder.";
        return plan;
    }
    // Between rows: beside the row under the pointer, in its parent.
    const std::optional<std::int64_t> parent = target->parent ? std::optional<std::int64_t> (target->parent->value) : std::nullopt;
    std::optional<virt::NodeKind> parentKind;
    if (parent) if (auto pi = o.node (virt::NodeId { *parent })) parentKind = pi->kind;
    if (insideOf (o, parent, dragged)) return refuse ("A " + word + " can't go inside its own sub-folder.", "Drop it on another folder, or between rows.");
    if (! virt::childAllowed (parentKind, kind))
        return refuse ("A " + word + " can't go " + (parentKind ? "inside a " + juce::String (kindWordOf (*parentKind)) : juce::String ("at the top level")) + ".", "Drop it on another folder, or between other rows.");
    std::size_t index = 0;
    if (auto siblings = o.children (parent ? std::optional<virt::NodeId> (virt::NodeId { *parent }) : std::nullopt))
        for (auto s : *siblings) { if (s.value == dragged) continue; if (s.value == row.id) break; ++index; }
    const bool after = zone > 0.75f;
    plan.mode = DragView::Mode::insert;
    plan.parent = parent;
    plan.after = after;
    plan.position = index + (after ? 1 : 0);
    plan.lineY = after ? row.top + row.height : row.top;
    plan.lineX = row.lineX;
    return plan;
}

DropPlan planSamplesOn (AppModel& model, const std::vector<std::int64_t>& samples, const NodeRow& row, bool dividersAsk)
{
    DropPlan plan;
    auto& o = model.organisation();
    plan.target = row.id;
    auto refuse = [&] (juce::String title, juce::String hint) { plan.mode = DragView::Mode::deny; plan.title = std::move (title); plan.hint = std::move (hint); return plan; };
    if (samples.empty()) return refuse ("These files are not in your libraries.", "Add their folder as a library first; Sonic Vault never copies files into a library.");
    if (row.id <= 0 || ! row.node)
        return refuse ("Library folders show the files on disk.", "Drop the samples on a folder or collection in your organisation.");
    auto target = o.node (virt::NodeId { row.id });
    if (! target) return plan;
    if (target->kind == virt::NodeKind::smartFolder) return refuse ("A smart folder fills itself from its rules.", "Edit its rules instead, or drop the samples on a folder.");
    if (dividersAsk && target->kind == virt::NodeKind::group) return askFolder (plan, *target);
    if (! virt::holdsItems (target->kind)) return refuse ("A " + juce::String (kindWordOf (target->kind)) + " holds no samples itself.", "Drop the samples on a folder or collection inside it.");
    std::size_t already = 0;
    if (auto existing = o.items (virt::NodeId { row.id }))
        for (auto id : samples)
            if (std::any_of (existing->begin(), existing->end(), [&] (const virt::ItemInfo& x) { return x.ref.kind == virt::ItemRef::Kind::sample && x.ref.id == id; })) ++already;
    plan.mode = DragView::Mode::into;
    plan.parent = row.id;
    const auto n = samples.size() - already;
    plan.title = "Add " + juce::String ((int) n) + (n == 1 ? " sample to " : " samples to ") + juce::String::fromUTF8 (target->name.c_str());
    plan.hint = already == 0 ? juce::String ("The files stay where they are.")
              : juce::String ((int) already) + (already == 1 ? " is already there and is skipped." : " are already there and are skipped.") + " The files stay where they are.";
    return plan;
}

DropPlan planTileOn (AppModel& model, const juce::var& tile, const NodeRow& row, bool dividersAsk)
{
    DropPlan plan;
    if (! isEditorTile (tile)) return plan;
    auto& o = model.organisation();
    const auto virtualId = (std::int64_t) (juce::int64) tile.getProperty ("virtualId", 0);
    const auto name = tile.getProperty ("name", "").toString();
    const bool unsaved = (bool) tile.getProperty ("unsaved", false);
    plan.target = row.id;
    auto refuse = [&] (juce::String title, juce::String hint) { plan.mode = DragView::Mode::deny; plan.title = std::move (title); plan.hint = std::move (hint); return plan; };
    if (row.id <= 0 || ! row.node)
        return refuse ("Library folders show the files on disk.", "Drop the virtual sample on a folder or collection in your organisation.");
    auto target = o.node (virt::NodeId { row.id });
    if (! target) return plan;
    if (target->kind == virt::NodeKind::smartFolder) return refuse ("A smart folder fills itself from its rules.", "Drop the virtual sample on a folder or collection.");
    if (dividersAsk && target->kind == virt::NodeKind::group) return askFolder (plan, *target);
    if (! virt::holdsItems (target->kind)) return refuse ("A " + juce::String (kindWordOf (target->kind)) + " holds no samples itself.", "Drop it on a folder or collection inside it.");
    const juce::String where = juce::String::fromUTF8 (target->name.c_str());
    if (virtualId > 0)
        if (auto existing = o.items (virt::NodeId { row.id }))
            if (std::any_of (existing->begin(), existing->end(), [&] (const virt::ItemInfo& x) { return x.ref.kind == virt::ItemRef::Kind::virtualSample && x.ref.id == virtualId; }))
                return refuse (juce::String::fromUTF8 ("\xE2\x80\x9C") + name + juce::String::fromUTF8 ("\xE2\x80\x9D is already in ") + where + ".", "A folder or collection holds a sample once.");
    plan.mode = DragView::Mode::into;
    plan.parent = row.id;
    plan.title = juce::String::fromUTF8 ("Add \xE2\x80\x9C") + name + juce::String::fromUTF8 ("\xE2\x80\x9D to ") + where;
    plan.hint = unsaved ? juce::String ("The editor asks to save first; the saved version is added.")
                        : juce::String ("A reference to the virtual sample: nothing is copied or rendered.");
    return plan;
}

DropPlan planItemsOn (AppModel& model, const DraggedItems& items, const NodeRow& row, bool copy, bool dividersAsk)
{
    DropPlan plan;
    plan.target = row.id;
    auto refuse = [&] (juce::String title, juce::String hint) { plan.mode = DragView::Mode::deny; plan.title = std::move (title); plan.hint = std::move (hint); return plan; };
    if (row.id <= 0 || ! row.node) return refuse ("Library folders show the files on disk.", "Drop the samples on a folder or collection in your organisation.");
    auto& o = model.organisation();
    const auto target = o.node (virt::NodeId { row.id });
    if (! target) return plan;
    if (target->kind == virt::NodeKind::smartFolder) return refuse ("A smart folder fills itself from its rules.", "Edit its rules instead, or drop the samples on a folder.");
    // Only from a folder of Groups, when it is known which of its references they are, can they be moved or copied out of it.
    const bool between = inGroups (model, items.fromNode) && ! items.itemIds.empty() && inGroups (model, row.id);
    plan.move = between && ! copy;
    if (dividersAsk && target->kind == virt::NodeKind::group)
    {
        plan = askFolder (plan, *target);
        plan.title << (between ? (copy ? " and copy" : " and move") : " and add") << (items.refs.size() == 1 ? " the sample" : " the samples");
        return plan;
    }
    if (! virt::holdsItems (target->kind)) return refuse ("A " + juce::String (kindWordOf (target->kind)) + " holds no samples itself.", "Drop the samples on a folder or collection inside it.");
    const auto where = juce::String::fromUTF8 (target->name.c_str());
    if (between && row.id == items.fromNode && ! copy) return refuse ((items.refs.size() == 1 ? "It is already in " : "They are already in ") + where + ".", "Drop on another folder.");
    std::size_t already = 0;
    if (const auto existing = o.items (virt::NodeId { row.id }))
        for (const auto& ref : items.refs)
            if (std::any_of (existing->begin(), existing->end(), [&] (const virt::ItemInfo& x) { return x.ref == ref; })) ++already;
    plan.mode = DragView::Mode::into;
    plan.parent = row.id;
    const auto count = [] (std::size_t n) { return juce::String ((int) n) + (n == 1 ? " sample" : " samples"); };
    if (between)
    {
        plan.title = (copy ? "Copy " : "Move ") + count (items.refs.size()) + " to " + where;
        plan.hint = juce::String::fromUTF8 (copy ? "Release \xE2\x8C\xA5 to move instead. An edited sample becomes an independent copy." : "Hold \xE2\x8C\xA5 to copy instead.");
        return plan;
    }
    plan.title = "Add " + count (items.refs.size() - already) + " to " + where;
    plan.hint = already == 0 ? juce::String ("The files stay where they are.")
              : juce::String ((int) already) + (already == 1 ? " is already there and is skipped." : " are already there and are skipped.") + " The files stay where they are.";
    return plan;
}

bool dropNode (AppModel& model, std::int64_t node, const DropPlan& plan, bool copy)
{
    if (plan.mode != DragView::Mode::insert && plan.mode != DragView::Mode::into) return false;
    std::optional<virt::NodeId> to;
    if (plan.parent) to = virt::NodeId { *plan.parent };
    auto& o = model.organisation();
    if (! copy) return model.organise ("Could not move it", [&] { return o.move (virt::NodeId { node }, to, plan.position); });
    // Stream B (D-51; screen 04 deviation 4): the copy and its place are one undo step.
    const auto info = o.node (virt::NodeId { node });
    const std::string label = std::string ("Copy ") + kindWordOf (info ? info->kind : virt::NodeKind::folder) + " \xE2\x80\x9C" + (info ? info->name : std::string()) + "\xE2\x80\x9D";
    return model.organise ("Could not copy it", [&]() -> sv::Result<void>
    {
        return o.batch (label, [&]() -> sv::Result<void>
        {
            auto c = o.duplicate (virt::NodeId { node });
            if (! c) return c.error();
            return o.move (*c, to, plan.position);
        });
    });
}

std::optional<std::int64_t> dropItems (AppModel& model, const DraggedItems& items, const DropPlan& plan, const std::string& newFolder)
{
    if (plan.mode != DragView::Mode::into || ! plan.parent || items.refs.empty()) return std::nullopt;
    auto& o = model.organisation();
    const bool between = inGroups (model, items.fromNode) && ! items.itemIds.empty() && inGroups (model, *plan.parent);
    virt::Destination to;
    if (plan.askFolder) to.create = virt::NewFolder { virt::NodeId { *plan.parent }, { newFolder } };
    else to.node = virt::NodeId { *plan.parent };
    std::int64_t where = 0;
    auto put = [&]() -> sv::Result<void>
    {
        auto node = virt::openDestination (o, to);
        if (! node) return node.error();
        where = node->value;
        if (between) return o.moveItems (items.itemIds, *node, std::nullopt, ! plan.move);
        auto r = o.addItems (*node, items.refs);
        if (! r) return r.error();
        return {};
    };
    const std::string what = plan.move ? "Could not move the samples" : between ? "Could not copy the samples" : "Could not add the samples";
    const std::string label = (plan.move ? "Move samples to new folder \xE2\x80\x9C" : between ? "Copy samples to new folder \xE2\x80\x9C" : "Add samples to new folder \xE2\x80\x9C") + newFolder + "\xE2\x80\x9D";
    const bool ok = plan.askFolder ? model.organise (what, [&] { return o.batch (label, put); }) : model.organise (what, put);
    return ok ? std::optional<std::int64_t> (where) : std::nullopt;
}

std::vector<OrgMenu::Item> nodeMenuItems (AppModel& model, std::int64_t node, NodeView v)
{
    auto info = model.organisation().node (virt::NodeId { node });
    if (! info) return {};
    using Item = OrgMenu::Item;
    const auto kind = info->kind;
    const auto word = v.groups ? groupsWordOf (model, node, kind).toStdString() : kindWordOf (kind);
    const auto name = info->name;
    auto& o = model.organisation();
    std::vector<Item> items;
    auto action = [&] (std::string icon, juce::String text, juce::String shortcut, std::function<void()> f, bool enabled = true)
    {
        Item it; it.icon = std::move (icon); it.text = std::move (text); it.shortcut = std::move (shortcut); it.action = std::move (f); it.enabled = enabled;
        items.push_back (std::move (it));
    };
    auto separator = [&] { Item it; it.kind = Item::Kind::separator; items.push_back (it); };
    auto quote = [] (const std::string& s) { return juce::String::fromUTF8 (("\xE2\x80\x9C" + s + "\xE2\x80\x9D").c_str()); };
    const virt::NodeId id { node };
    if (kind == virt::NodeKind::smartFolder)
    {
        action ("ui.smart", juce::String::fromUTF8 ("Edit smart folder\xE2\x80\xA6"), {}, [v, &model, node] { if (auto s = SmartFolderEditor::forExisting (model, node)) v.smartFolder (*s); });
        separator();
    }
    const bool folders = virt::childAllowed (kind, virt::NodeKind::folder), collections = virt::childAllowed (kind, virt::NodeKind::collection)
                         && model.organisation().capabilities().collectionKind, smart = virt::childAllowed (kind, virt::NodeKind::smartFolder);
    if (folders) action ("ui.folder", "New folder inside " + quote (name), juce::String::fromUTF8 ("\xE2\x87\xA7\xE2\x8C\x98N"), [v, &model, node] { if (v.create) v.create (node, virt::NodeKind::folder); else model.createNode (node, virt::NodeKind::folder); });
    if (collections) action ("ui.collection", "New collection inside", {}, [v, &model, node] { if (v.create) v.create (node, virt::NodeKind::collection); else model.createNode (node, virt::NodeKind::collection); });
    if (smart) action ("ui.smart", juce::String::fromUTF8 ("New smart folder inside\xE2\x80\xA6"), {}, [v, &model, node] { v.smartFolder (SmartFolderEditor::forNew (model, node)); });
    if (v.groups && kind == virt::NodeKind::group && v.create) action ("ui.group", "New divider", {}, [v] { v.create (std::nullopt, virt::NodeKind::group); });
    if (folders || collections || smart) separator();
    action ({}, "Rename", juce::String::fromUTF8 ("\xE2\x86\xA9"), [v, &model, node] { v.rename (node); });
    {
        Item label; label.kind = Item::Kind::label; label.text = "Colour"; items.push_back (label);
        Item dots; dots.kind = Item::Kind::colours; dots.swatches = organisationSwatches (false);
        for (int k = 0; k < (int) dots.swatches.size(); ++k)
        {
            const auto& c = dots.swatches[(std::size_t) k];
            const bool current = c ? (info->colour && juce::String (*info->colour).equalsIgnoreCase ("#" + c->toDisplayString (false))) : ! info->colour.has_value();
            if (current) dots.current = k;
        }
        const auto swatches = dots.swatches;
        dots.pick = [v, &model, id, swatches] (int k)
        {
            const auto& c = swatches[(std::size_t) k];
            const std::optional<std::string> hex = c ? std::optional<std::string> ("#" + c->toDisplayString (false).toUpperCase().toStdString()) : std::nullopt;
            model.organise ("Could not change the colour", [&] { return model.organisation().setColour (id, hex); });
        };
        dots.custom = [v, &model, node] { v.colourIcon (node); };
        items.push_back (dots);
    }
    action ("ui.image", juce::String::fromUTF8 ("Icon\xE2\x80\xA6"), {}, [v, &model, node] { v.colourIcon (node); });
    action ({}, juce::String::fromUTF8 ("Description\xE2\x80\xA6"), {}, [v, &model, id, word, name]
    {
        auto current = model.organisation().node (id);
        OrgDialog::Setup s;
        s.title = juce::String::fromUTF8 (("Description of \xE2\x80\x9C" + name + "\xE2\x80\x9D").c_str());
        s.message = "A note for yourself, shown in the inspector. It is kept with the " + juce::String (word) + " in backups and portable collections.";
        s.textField = true; s.multiLine = true;
        s.text = current && current->description ? juce::String::fromUTF8 (current->description->c_str()) : juce::String();
        s.icon = "ui.folder";
        s.onConfirm = [v, &model, id] (const juce::String& text)
        {
            const auto t = trim (text.toStdString());
            model.organise ("Could not change the description", [&] { return model.organisation().setDescription (id, t.empty() ? std::nullopt : std::optional<std::string> (t)); });
        };
        if (auto* owner2 = v.owner()) OrgDialog::show (*owner2, s);
    });
    separator();
    if (v.choosePlace)
    {
        std::size_t at = 0, count = 0;
        if (auto siblings = o.children (info->parent))
            for (auto s : *siblings)
            {
                // Dividers are counted among dividers: other nodes at the top level are shown elsewhere.
                if (! info->parent) if (auto si = o.node (s); ! si || si->kind != kind) continue;
                if (s == id) at = count;
                ++count;
            }
        auto step = [v, &model, node] (int by) { nudgeNode (model, node, by); v.repaint(); };
        action ({}, "Move up", juce::String::fromUTF8 ("\xE2\x8C\xA5\xE2\x86\x91"), [step] { step (-1); }, at > 0);
        action ({}, "Move down", juce::String::fromUTF8 ("\xE2\x8C\xA5\xE2\x86\x93"), [step] { step (1); }, at + 1 < count);
        action ("ui.folder", juce::String::fromUTF8 ("Move to\xE2\x80\xA6"), {}, [v, node] { v.choosePlace (node, false); });
        action ({}, juce::String::fromUTF8 ("Copy to\xE2\x80\xA6"), {}, [v, node] { v.choosePlace (node, true); });
    }
    else
    {
        // Move to: the top level, and every group, folder and project that may hold this kind; never the
        // node itself or anything inside it.
        Item move; move.text = "Move to"; move.submenu = true;
        std::vector<std::pair<std::optional<std::int64_t>, std::string>> targets;
        if (virt::childAllowed (std::nullopt, kind)) targets.push_back ({ std::nullopt, "Top level" });
        std::function<void (std::optional<virt::NodeId>, int)> walk = [&] (std::optional<virt::NodeId> at2, int depth)
        {
            auto kids = o.children (at2);
            if (! kids) return;
            for (auto k : *kids)
            {
                if (k.value == node) continue;                       // not into itself or its contents
                auto ki = o.node (k);
                if (! ki) continue;
                if (virt::childAllowed (ki->kind, kind) && ki->id.value != (info->parent ? info->parent->value : -1))
                {
                    auto label = o.label (k);
                    targets.push_back ({ k.value, std::string ((std::size_t) depth * 3, ' ') + (label ? label->display() : ki->name) });
                }
                if (ki->kind == virt::NodeKind::group || ki->kind == virt::NodeKind::folder || ki->kind == virt::NodeKind::songProject || ki->kind == virt::NodeKind::packProject)
                    walk (k, depth + 1);
            }
        };
        walk (std::nullopt, 0);
        move.enabled = ! targets.empty();
        move.action = [v, &model, id, targets]
        {
            auto* owner2 = v.owner();
            if (owner2 == nullptr) return;
            std::vector<OrgMenu::Item> sub;
            for (auto& [target, label] : targets)
            {
                OrgMenu::Item it; it.text = juce::String::fromUTF8 (label.c_str());
                it.action = [v, &model, id, target]
                {
                    std::optional<virt::NodeId> to; if (target) to = virt::NodeId { *target };
                    model.organise ("Could not move it", [&] { return model.organisation().move (id, to, std::nullopt); });
                    // The parent menu closes with its submenu.
                    if (auto* main = v.owner()) for (auto* c : main->getChildren()) if (auto* m = dynamic_cast<OrgMenu*> (c)) m->close();
                };
                sub.push_back (it);
            }
            OrgMenu* parentMenu = nullptr;
            for (auto* c : owner2->getChildren()) if (auto* m = dynamic_cast<OrgMenu*> (c)) parentMenu = m;
            const auto anchor = parentMenu != nullptr ? juce::Point<int> (parentMenu->panel().getRight() - 4, parentMenu->getMouseXYRelative().y - 10) : juce::Point<int> (400, 300);
            OrgMenu::show (*owner2, sub, anchor, 280);
        };
        items.push_back (move);
    }
    // Stream F hook (D-51). A divider or a folder goes out as a pack, with everything in it (D-62).
    const bool asPack = kind == virt::NodeKind::group || kind == virt::NodeKind::folder;
    if (v.exportNode)
        action ("ui.pack-project", juce::String::fromUTF8 (asPack ? "Export as sample pack\xE2\x80\xA6" : "Export\xE2\x80\xA6"), {}, [v, &model, node, name] { v.exportNode (node, name); });
    action ({}, "Duplicate " + juce::String (word), juce::String::fromUTF8 ("\xE2\x8C\x98" "D"), [v, &model, id]
    {
        model.organise ("Could not duplicate it", [&]() -> sv::Result<void> { auto r = model.organisation().duplicate (id); if (! r) return r.error(); return {}; });
    });
    if (v.groups && kind != virt::NodeKind::collection && kind != virt::NodeKind::smartFolder)
        action ({}, "Expand everything inside", {}, [v, &model, id]
        {
            if (auto r = model.organisation().setCollapsedRecursive (id, false); ! r) { model.organise ("Could not expand it", [&] { return r; }); }
            model.rebuildTree();
            v.repaint();
        });
    if (kind != virt::NodeKind::collection && kind != virt::NodeKind::smartFolder)
        action ({}, "Collapse everything inside", juce::String::fromUTF8 ("\xE2\x8C\xA5\xE2\x86\x90"), [v, &model, id]
        {
            // Outside the undo history (D-39), like any collapse.
            if (auto r = model.organisation().setCollapsedRecursive (id, true); ! r) { model.organise ("Could not collapse it", [&] { return r; }); }
            model.rebuildTree();
            v.repaint();
        });
    separator();
    action ({}, juce::String::fromUTF8 (("Delete " + word + "\xE2\x80\xA6").c_str()), {}, [v, &model, id, word, name]
    {
        OrgDialog::Setup s;
        s.title = juce::String::fromUTF8 (("Delete \xE2\x80\x9C" + name + "\xE2\x80\x9D?").c_str());
        s.message = "Removes the " + juce::String (word) + " and its references. Audio files are never deleted. Edit > Undo brings it back.";
        s.confirm = "Delete " + juce::String (word);
        s.danger = true;
        s.icon = "ui.not-allowed";
        s.onConfirm = [v, &model, id] (const juce::String&) { model.organise ("Could not delete it", [&] { return model.organisation().remove (id); }); };
        if (auto* owner2 = v.owner()) OrgDialog::show (*owner2, s);
    });
    {
        Item note; note.kind = Item::Kind::note;
        note.text = "Removes the " + juce::String (word) + " and its references.\nAudio files are never deleted.";
        items.push_back (note);
    }
    return items;
}

} // namespace sv::gui
