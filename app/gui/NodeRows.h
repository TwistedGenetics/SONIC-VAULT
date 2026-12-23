#pragma once
// D-61: where the row of a divider, folder, collection, smart folder or project is shown now. Groups off: in the Sidebar, as in
// 3e40c8d6. Groups on: in GroupsPanel when the node is in a divider, else in the bar of the Collections tab, which is chosen first.
// The self-tests written for the Sidebar's rows use this, so that the same step with the same assertion runs in both arrangements.
// The File menu's New uses it too.
#include "MainComponent.h"
#include "sv/virtual/Destinations.h"
#include <optional>
#include <string>

namespace sv::gui {

struct NodeRows
{
    MainComponent& main;
    AppModel& model;

    bool inGroups (std::int64_t node) const { const auto a = virt::areaOf (model.organisation(), virt::NodeId { node }); return a && *a == virt::Area::groups; }
    CollectionsBar* bar() const { if (main.collectionsBar() == nullptr) main.selectTab (1); return main.collectionsBar(); }
    /** What shows the row; the row is scrolled into view. */
    juce::Component* shownIn (std::int64_t node) const
    {
        if (! main.groupsArea()) return &main.sidebarView();
        if (inGroups (node)) { (void) main.groupsPanel()->scrollToRow (node); return main.groupsPanel(); }
        auto* b = bar();
        if (b != nullptr) (void) b->scrollToRow (node);
        return b;
    }
    /** In the coordinates of shownIn (node); empty when it is not shown. */
    juce::Rectangle<int> rowBounds (std::int64_t node) const
    {
        auto* c = shownIn (node);
        if (auto* s = dynamic_cast<Sidebar*> (c)) return s->rowBounds (node);
        if (auto* g = dynamic_cast<GroupsPanel*> (c)) return g->rowBounds (node);
        if (auto* b = dynamic_cast<CollectionsBar*> (c)) return b->rowBounds (node);
        return {};
    }
    /** Whether the row is in view as things are, with nothing scrolled, opened or chosen for it. */
    bool visibleNow (std::int64_t node) const
    {
        if (main.groupsArea()) return ! main.groupsPanel()->rowBounds (node).isEmpty();
        for (const auto& it : model.tree()) if (it.kind == TreeItem::Kind::collection && it.id == node) return true;
        return false;
    }
    OrgMenu* showNodeMenu (std::int64_t node) const
    {
        auto* c = shownIn (node);
        if (auto* s = dynamic_cast<Sidebar*> (c)) return s->showNodeMenu (node);
        if (auto* g = dynamic_cast<GroupsPanel*> (c)) return g->showNodeMenu (node);
        if (auto* b = dynamic_cast<CollectionsBar*> (c)) return b->showNodeMenu (node);
        return nullptr;
    }
    void dropFiles (std::int64_t node, const juce::StringArray& files) const
    {
        const auto at = rowBounds (node).getCentre();
        if (auto* t = dynamic_cast<juce::FileDragAndDropTarget*> (shownIn (node))) t->filesDropped (files, at.x, at.y);
    }
    /** A drag inside the app (the editor's tile, samples) let go on the row. False when the row is not there or does not want it. */
    bool dropItem (std::int64_t node, const juce::var& description, juce::Component* from) const
    {
        const auto row = rowBounds (node);
        auto* t = dynamic_cast<juce::DragAndDropTarget*> (shownIn (node));
        const juce::DragAndDropTarget::SourceDetails d (description, from, row.getCentre());
        const bool wanted = t != nullptr && ! row.isEmpty() && t->isInterestedInDragSource (d);
        if (wanted) { t->itemDragMove (d); t->itemDropped (d); }
        return wanted;
    }
    /** Makes a node at the top level where the person would: shown, and its name asked for in place. */
    std::optional<std::int64_t> createAtRoot (virt::NodeKind kind) const
    {
        if (! main.groupsArea()) return main.sidebarView().createAtRoot (kind);
        if (kind == virt::NodeKind::group) return main.groupsPanel()->create (std::nullopt, kind);
        auto* b = bar();
        return b != nullptr ? b->create (std::nullopt, kind) : std::nullopt;
    }
    /** What can be made at the top level, as offered; empty when nothing is. */
    std::string offered() const
    {
        std::string text;
        auto add = [&text] (const juce::PopupMenu& m) { for (juce::PopupMenu::MenuItemIterator it (m); it.next();) if (it.getItem().text.isNotEmpty()) text += (text.empty() ? "" : "; ") + it.getItem().text.toStdString(); };
        if (! main.groupsArea())
        {
            for (const auto& t : model.tree()) if (t.id == newRootRowId) { add (main.sidebarView().addRootMenu()); break; }
            return text;
        }
        if (! main.groupsPanel()->isShowing()) return {};
        add (main.groupsPanel()->newMenu());
        if (auto* b = bar()) add (b->newMenu());
        return text;
    }
};

} // namespace sv::gui
