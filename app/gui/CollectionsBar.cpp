#include "CollectionsBar.h"
#include "MainComponent.h"
#include "StallMonitor.h"
#include "Widgets.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <set>

namespace sv::gui {
namespace {
constexpr int tileW = 216, tileH = 46, gap = 8, pad = 12, barW = 12;
const char* iconFor (virt::NodeKind k)
{
    return k == virt::NodeKind::collection ? "ui.collection" : k == virt::NodeKind::smartFolder ? "ui.smart" : k == virt::NodeKind::songProject ? "ui.song-project"
         : k == virt::NodeKind::packProject ? "ui.pack-project" : k == virt::NodeKind::group ? "ui.group" : "ui.folder";
}
} // namespace

struct CollectionsBar::Impl
{
    Impl (CollectionsBar& b, AppModel& m) : self (b), model (m) {}
    CollectionsBar& self;
    AppModel& model;
    struct Tile { std::int64_t id; virt::NodeKind kind; juce::String name, where; std::string icon, custom; std::optional<juce::Colour> colour; bool hasChildren; };
    std::vector<Tile> tiles;
    std::uint64_t built = 0;
    std::int64_t chosen = 0, menuNode = 0, pressed = 0, renaming = 0;
    int hover = -1;                                  // 0: "New", then the tiles
    float scroll = 0;
    juce::ScrollBar bar { true };
    std::unique_ptr<juce::TextEditor> rename;
    enum class What { nothing, node, files, items, tile, picture } what = What::nothing;
    DraggedItems items;
    juce::StringArray files;
    juce::var tileDrag;
    juce::Point<float> at;
    bool copying = false;
    DropPlan plan;
    DragView view;
    std::unique_ptr<DragOverlay> overlay;

    void sync()
    {
        const auto version = model.organisationVersion();
        if (version == built) return;
        built = version;
        tiles.clear();
        std::set<std::int64_t> have;
        auto add = [&] (const std::vector<virt::AreaRow>& rows, bool insideDividers)
        {
            juce::StringArray path;
            for (const auto& r : rows)
            {
                while (path.size() >= r.depth) path.remove (path.size() - 1);
                const auto above = r.depth == 1 ? juce::String::fromUTF8 (r.pathText.c_str()) : path.joinIntoString (juce::String::fromUTF8 (" \xE2\x80\xBA "));
                path.add ((r.depth == 1 && r.pathText.size() > 0 ? above + juce::String::fromUTF8 (" \xE2\x80\xBA ") : juce::String()) + juce::String::fromUTF8 (r.name.c_str()));
                // From Groups only what the Collections tab offers as well: its folders and dividers are below.
                if (insideDividers && r.kind != virt::NodeKind::smartFolder && r.kind != virt::NodeKind::songProject) continue;
                if (! have.insert (r.id.value).second) continue;
                Tile t { r.id.value, r.kind, juce::String::fromUTF8 (r.name.c_str()), above, iconFor (r.kind), {}, {}, r.hasChildren };
                if (r.icon && r.icon->kind == virt::IconRef::Kind::builtin) t.icon = r.icon->key;
                if (r.icon && r.icon->kind == virt::IconRef::Kind::custom && ! model.iconFolder().empty()) t.custom = pathToUtf8 (model.iconFolder() / (r.icon->key + ".png"));
                if (r.colour) t.colour = juce::Colour::fromString ("ff" + juce::String (r.colour->substr (1)));
                tiles.push_back (std::move (t));
            }
        };
        add (model.areaRows (virt::Area::collections), false);
        add (model.areaRows (virt::Area::groups), true);
        // Pack projects, last; the ones inside a divider are in Groups.
        std::vector<virt::AreaRow> packs;
        bool loose = false;
        for (const auto& r : model.areaRows (virt::Area::packBuilder)) { if (r.depth == 1) loose = r.pathText.empty(); if (loose) packs.push_back (r); }
        add (packs, false);
        hover = -1;
        updateBar();
    }
    int columns (int width) const { return std::max (1, (width - 2 * pad - barW + gap) / (tileW + gap)); }
    int contentHeight (int width) const { const int n = (int) tiles.size() + 1, c = columns (width); return 2 * pad + (n + c - 1) / c * (tileH + gap) - gap; }
    void updateBar()
    {
        const int h = self.getHeight(), total = contentHeight (self.getWidth());
        scroll = juce::jlimit (0.0f, (float) std::max (0, total - h), scroll);
        bar.setVisible (total > h);
        bar.setRangeLimits (0, std::max (total, h), juce::dontSendNotification);
        bar.setCurrentRange (scroll, h, juce::dontSendNotification);
    }
    /** 0 is "New"; the tiles follow. */
    juce::Rectangle<float> place (int i) const
    {
        const int c = columns (self.getWidth());
        const float w = (float) (self.getWidth() - 2 * pad - barW - (c - 1) * gap) / (float) c;
        return { (float) pad + (float) (i % c) * (w + gap), (float) (pad + i / c * (tileH + gap)) - scroll, std::min (w, (float) tileW * 1.4f), (float) tileH };
    }
    int hit (juce::Point<float> p)
    {
        sync();
        const int c = columns (self.getWidth()), row = (int) std::floor ((p.y + scroll - pad) / (tileH + gap));
        for (int i = std::max (0, row * c); i < std::min ((int) tiles.size() + 1, (row + 1) * c); ++i) if (place (i).contains (p)) return i;
        return -1;
    }
    int indexOf (std::int64_t node) { sync(); for (std::size_t i = 0; i < tiles.size(); ++i) if (tiles[i].id == node) return (int) i + 1; return -1; }
    juce::Component* owner()
    {
        juce::Component* o = self.findParentComponentOfClass<MainComponent>();
        return o != nullptr ? o : self.getTopLevelComponent();
    }
    NodeView nodeView()
    {
        juce::Component::SafePointer<CollectionsBar> safe (&self);
        NodeView v;
        v.owner = [safe] { return safe != nullptr ? safe->impl->owner() : nullptr; };
        v.rename = [safe] (std::int64_t n) { if (safe != nullptr) safe->startRename (n); };
        v.colourIcon = [safe] (std::int64_t n) { if (safe != nullptr) safe->showColourIcon (n); };
        v.smartFolder = [safe] (SmartFolderEditor::Setup s) { if (safe != nullptr) if (auto* o = safe->impl->owner()) SmartFolderEditor::show (*o, safe->impl->model, std::move (s)); };
        v.repaint = [safe] { if (safe != nullptr) safe->repaint(); };
        if (self.onExportNode) v.exportNode = [safe] (std::int64_t n, std::string name) { if (safe != nullptr && safe->onExportNode) safe->onExportNode (n, name); };
        return v;
    }
    void choose (std::int64_t node) { chosen = node; self.repaint(); if (self.onChoose) self.onChoose (node); }
    void finishRename (bool keep)
    {
        if (rename == nullptr) return;
        const auto node = renaming;
        const auto text = trim (rename->getText().toStdString());
        renaming = 0;
        auto gone = std::move (rename);
        gone->setVisible (false);
        juce::MessageManager::callAsync ([e = std::shared_ptr<juce::TextEditor> (gone.release())] {});
        if (keep && ! text.empty())
            if (const auto info = model.organisation().node (virt::NodeId { node }); info && info->name != text)
                model.organise ("Could not rename it", [&] { return model.organisation().rename (virt::NodeId { node }, text); });
        self.repaint();
    }
    void placeRename()
    {
        if (rename == nullptr) return;
        const int i = indexOf (renaming);
        rename->setVisible (i > 0);
        if (i > 0) rename->setBounds (place (i).withTrimmedLeft (36).withTrimmedRight (6).withSizeKeepingCentre (place (i).getWidth() - 42, 30).toNearestInt());
    }
    void scrollTo (float y) { const float was = scroll; scroll = y; updateBar(); if (was != scroll) { placeRename(); self.repaint(); } }

    std::optional<NodeRow> nodeRow()
    {
        const int i = hit (at);
        if (i < 1) return std::nullopt;
        const auto& t = tiles[(std::size_t) i - 1];
        NodeRow n;
        n.id = t.id; n.hasChildren = t.hasChildren;
        n.top = place (i).getX(); n.height = place (i).getWidth();          // tiles stand beside each other: before and after are left and right
        return n;
    }
    void dragTo (What w, juce::Point<float> p, bool copy)
    {
        what = w; at = p; copying = copy;
        plan = {};
        const auto row = nodeRow();
        juce::String chip = items.firstName;
        std::string icon = "category.loop";
        auto colour = theme().colour (C::sel);
        int badge = (int) items.refs.size();
        if (w == What::node)
        {
            badge = 0;
            if (row) plan = planNodeOn (model, view.dragged, *row, at.x, copy);
            if (const int i = indexOf (view.dragged); i > 0) { const auto& t = tiles[(std::size_t) i - 1]; chip = t.name; icon = t.icon; colour = t.colour.value_or (theme().colour (C::ink2)); }
        }
        else if (w == What::tile) { badge = 1; chip = tileDrag.getProperty ("name", "").toString(); if (row) plan = planTileOn (model, tileDrag, *row); }
        else if (w == What::picture)
        {
            badge = 0; icon = "ui.image";
            if (row) { plan.mode = DragView::Mode::into; plan.target = row->id; plan.parent = row->id; plan.title = "Use as the picture of " + tiles[(std::size_t) hit (at) - 1].name; plan.hint = "You see it before it is used. Your file is not changed."; }
        }
        else if (row && w == What::items) plan = planItemsOn (model, items, *row, copy, false);
        else if (row)
        {
            std::vector<std::int64_t> ids;
            for (const auto& ref : items.refs) ids.push_back (ref.id);
            plan = planSamplesOn (model, ids, *row);
        }
        if (auto* o = owner())
        {
            if (overlay == nullptr) overlay = std::make_unique<DragOverlay>();
            if (overlay->getParentComponent() != o) o->addAndMakeVisible (*overlay);
            overlay->setBounds (o->getLocalBounds());
            overlay->toFront (false);
            view.mode = plan.mode; view.target = plan.target; view.insertX = plan.lineY;
            view.insertY = plan.mode == DragView::Mode::insert ? place (hit (at)).getY() : 0;
            view.pointer = o->getLocalPoint (&self, at);
            view.chip = chip; view.chipIcon = icon; view.chipColour = colour; view.badge = badge;
            view.tipTitle = plan.mode == DragView::Mode::insert ? juce::String() : plan.title;
            view.tipText = plan.mode == DragView::Mode::insert ? juce::String() : plan.hint;
            auto shown = view;
            if (shown.mode == DragView::Mode::none) shown.mode = DragView::Mode::insert;
            overlay->setView (shown);
        }
        if (! self.isTimerRunning()) self.startTimer (30);
        self.repaint();
    }
    void endPreview()
    {
        self.stopTimer();
        what = What::nothing; plan = {}; view = {};
        if (overlay != nullptr) { overlay->setView ({}); if (auto* p = overlay->getParentComponent()) p->removeChildComponent (overlay.get()); }
        self.repaint();
    }
    void drop()
    {
        const auto w = what;
        const auto p = plan;
        const auto node = view.dragged;
        endPreview();
        if (w == What::node) { dropNode (model, node, p, copying); return; }
        if (p.mode != DragView::Mode::into || ! p.parent) return;
        if (w == What::picture) { if (auto* o = owner()) IconImportDialog::show (*o, model, *p.parent, std::filesystem::path (utf8ToPath (files[0].toStdString()))); }
        else if (w == What::tile) { if (self.onEditorTileDropped) self.onEditorTileDropped ((std::int64_t) (juce::int64) tileDrag.getProperty ("sonicVaultEditorTile", 0), *p.parent); }
        else dropItems (model, items, p);
        self.repaint();
    }
};

CollectionsBar::CollectionsBar (AppModel& m) : impl (std::make_unique<Impl> (*this, m))
{
    setWantsKeyboardFocus (true);
    impl->bar.setAutoHide (false);
    impl->bar.setColour (juce::ScrollBar::thumbColourId, theme().colour (C::scrollThumb));
    impl->bar.addListener (this);
    addChildComponent (impl->bar);
}
CollectionsBar::~CollectionsBar()
{
    stopTimer();
    if (impl->overlay != nullptr) if (auto* p = impl->overlay->getParentComponent()) p->removeChildComponent (impl->overlay.get());
}
void CollectionsBar::setChosen (std::int64_t n) { if (impl->chosen != n) { impl->chosen = n; repaint(); } }
std::int64_t CollectionsBar::chosen() const { return impl->chosen; }
void CollectionsBar::refresh() { repaint(); }
int CollectionsBar::idealHeight (int width) { impl->sync(); return impl->contentHeight (width); }
int CollectionsBar::rowCount() { impl->sync(); return (int) impl->tiles.size(); }
juce::TextEditor* CollectionsBar::renameField() const { return impl->rename.get(); }

void CollectionsBar::paint (juce::Graphics& g)
{
    StallScope s ("draw the Collections bar");
    impl->sync();
    const auto& t = theme();
    g.fillAll (t.colour (C::base));
    const auto clip = g.getClipBounds().toFloat();
    for (int i = 0; i <= (int) impl->tiles.size(); ++i)
    {
        const auto r = impl->place (i);
        if (r.getBottom() < clip.getY()) continue;
        if (r.getY() > clip.getBottom()) break;
        const bool hovered = i == impl->hover;
        if (i == 0)
        {
            g.setColour (t.colour (hovered ? C::raised : C::panel));
            g.fillRoundedRectangle (r, 8);
            g.setColour (t.colour (C::line));
            g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
            t.drawIcon (g, "ui.plus", { r.getX() + 11, r.getCentreY() - 9, 18, 18 }, t.colour (C::ink2));
            g.setColour (t.colour (C::ink));
            g.setFont (t.font (F::body, Weight::semibold));
            g.drawText (juce::String::fromUTF8 ("New\xE2\x80\xA6"), r.withTrimmedLeft (38), juce::Justification::centredLeft);
            continue;
        }
        const auto& tile = impl->tiles[(std::size_t) i - 1];
        const bool chosen = tile.id == impl->chosen, target = impl->what != Impl::What::nothing && impl->view.target == tile.id,
                   into = target && impl->view.mode == DragView::Mode::into, deny = target && impl->view.mode == DragView::Mode::deny;
        g.setColour (t.colour (into ? C::dropFill : deny ? C::denyFill : chosen || hovered ? C::raised : C::panel));
        g.fillRoundedRectangle (r, 8);
        g.setColour (t.colour (into || chosen ? C::sel : deny ? C::coral : impl->menuNode == tile.id ? C::focus : C::line));
        g.drawRoundedRectangle (r.reduced (into || deny || chosen ? 1.0f : 0.5f), 8, into || deny || chosen ? 2.0f : 1.0f);
        const juce::Rectangle<float> box (r.getX() + 9, r.getCentreY() - 10, 20, 20);
        const auto own = tile.custom.empty() ? juce::Image() : juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 (tile.custom.c_str())));
        if (own.isValid()) { g.setImageResamplingQuality (juce::Graphics::highResamplingQuality); g.drawImage (own, box, juce::RectanglePlacement::centred); }
        else t.drawIcon (g, tile.icon, box, tile.colour.value_or (t.colour (C::ink2)));
        const auto n = impl->model.nodeCount (tile.id);
        const auto count = n >= 0 ? juce::String (n) : juce::String();
        const float cw = count.isEmpty() ? 0.0f : textWidth (t.font (F::secondary), count) + 8;
        g.setColour (t.colour (C::ink));
        g.setFont (t.font (F::body, Weight::semibold));
        g.drawText (tile.name, juce::Rectangle<float> (r.getX() + 38, r.getY() + 4, r.getWidth() - 46 - cw, 20), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink3));
        g.setFont (t.font (F::secondary));
        g.drawText (count, juce::Rectangle<float> (r.getRight() - 8 - cw, r.getY() + 4, cw, 20), juce::Justification::centredRight);
        // What it is, so that a pack project is not taken for a collection, and where.
        auto word = juce::String (kindWordOf (tile.kind));
        word = word.substring (0, 1).toUpperCase() + word.substring (1);
        g.setColour (t.colour (tile.kind == virt::NodeKind::packProject ? C::amber : C::ink2));
        const float ww = textWidth (t.font (F::secondary), word) + 4;
        g.drawText (word, juce::Rectangle<float> (r.getX() + 38, r.getY() + 23, ww, 19), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink2));
        if (tile.where.isNotEmpty())
            g.drawText (juce::String::fromUTF8 ("\xC2\xB7 ") + tile.where, juce::Rectangle<float> (r.getX() + 38 + ww, r.getY() + 23, r.getWidth() - 46 - ww, 19), juce::Justification::centredLeft, true);
        if (impl->what == Impl::What::node && impl->view.dragged == tile.id) { g.setColour (t.colour (C::base).withAlpha (0.6f)); g.fillRect (r); }
    }
    if (impl->what == Impl::What::node && impl->view.mode == DragView::Mode::insert)
    {
        g.setColour (t.colour (C::sel));
        g.fillRoundedRectangle (juce::Rectangle<float> (impl->view.insertX - 1.5f, impl->view.insertY, 3, (float) tileH), 1.5f);
    }
}
void CollectionsBar::resized() { impl->bar.setBounds (getLocalBounds().removeFromRight (barW)); impl->updateBar(); impl->placeRename(); }
void CollectionsBar::scrollBarMoved (juce::ScrollBar*, double y) { if ((float) y != impl->scroll) { impl->scroll = (float) y; impl->placeRename(); repaint(); } }
void CollectionsBar::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { impl->sync(); impl->scrollTo (impl->scroll - w.deltaY * 220.0f); }
void CollectionsBar::mouseMove (const juce::MouseEvent& e) { if (const int i = impl->hit (e.position); i != impl->hover) { impl->hover = i; repaint(); } }
void CollectionsBar::mouseExit (const juce::MouseEvent&) { if (impl->hover != -1) { impl->hover = -1; repaint(); } }
void CollectionsBar::mouseDown (const juce::MouseEvent& e)
{
    impl->pressed = 0;
    grabKeyboardFocus();
    const int i = impl->hit (e.position);
    if (i < 1) return;
    const auto id = impl->tiles[(std::size_t) i - 1].id;
    if (e.mods.isPopupMenu())
    {
        auto* o = impl->owner();
        showNodeMenu (id, o != nullptr ? std::optional<juce::Point<int>> (o->getLocalPoint (this, e.getPosition())) : std::nullopt);
        return;
    }
    impl->pressed = id;
}
void CollectionsBar::mouseDrag (const juce::MouseEvent& e)
{
    if (impl->pressed == 0 || (impl->what == Impl::What::nothing && e.getDistanceFromDragStart() < 6)) return;
    impl->view.dragged = impl->pressed;
    impl->dragTo (Impl::What::node, e.position, e.mods.isAltDown());
}
void CollectionsBar::mouseUp (const juce::MouseEvent& e)
{
    const auto node = impl->pressed;
    impl->pressed = 0;
    if (impl->what != Impl::What::nothing) { impl->dragTo (Impl::What::node, e.position, e.mods.isAltDown()); impl->drop(); return; }
    if (e.mods.isPopupMenu() || e.mouseWasDraggedSinceMouseDown()) return;
    const int i = impl->hit (e.position);
    if (i == 0) newMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (impl->place (0).toNearestInt())));
    else if (i > 0 && impl->tiles[(std::size_t) i - 1].id == node) impl->choose (node);
}
bool CollectionsBar::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && impl->what != Impl::What::nothing) { impl->pressed = 0; impl->endPreview(); return true; }
    impl->sync();
    const int count = (int) impl->tiles.size(), now = impl->indexOf (impl->chosen), c = impl->columns (getWidth());
    const int by = k == juce::KeyPress::rightKey ? 1 : k == juce::KeyPress::leftKey ? -1 : k == juce::KeyPress::downKey ? c : k == juce::KeyPress::upKey ? -c : 0;
    if (by != 0 && count > 0)
    {
        const auto id = impl->tiles[(std::size_t) juce::jlimit (1, count, now < 1 ? 1 : now + by) - 1].id;
        if (id != impl->chosen) impl->choose (id);
        scrollToRow (id);
        return true;
    }
    if (now > 0 && k == juce::KeyPress::returnKey) { startRename (impl->chosen); return true; }
    return false;
}
juce::String CollectionsBar::getTooltip()
{
    const int i = impl->hit (getMouseXYRelative().toFloat());
    if (i == 0) return "New collection, smart folder, folder or project";
    if (i < 1) return {};
    const auto& t = impl->tiles[(std::size_t) i - 1];
    return (t.where.isEmpty() ? juce::String() : t.where + juce::String::fromUTF8 (" \xE2\x80\xBA ")) + t.name;
}
void CollectionsBar::timerCallback()
{
    const float by = impl->at.y > (float) getHeight() - 20 ? 7.0f : impl->at.y < 14 ? -7.0f : 0.0f, was = impl->scroll;
    if (by == 0 || impl->what == Impl::What::nothing) return;
    impl->scrollTo (was + by);
    if (was != impl->scroll) impl->dragTo (impl->what, impl->at, impl->copying);
}

bool CollectionsBar::isInterestedInFileDrag (const juce::StringArray&) { return true; }
void CollectionsBar::fileDragMove (const juce::StringArray& files, int x, int y)
{
    if (impl->what == Impl::What::nothing || files != impl->files)
    {
        impl->files = files;
        impl->items = {};
        for (const auto& f : files) if (const auto id = impl->model.sampleIdForPath (utf8ToPath (f.toStdString()))) impl->items.refs.push_back ({ virt::ItemRef::Kind::sample, *id });
        impl->items.firstName = files.isEmpty() ? juce::String() : juce::File (files[0]).getFileNameWithoutExtension();
    }
    impl->dragTo (files.size() == 1 && files[0].endsWithIgnoreCase (".png") ? Impl::What::picture : Impl::What::files, { (float) x, (float) y }, false);
}
void CollectionsBar::fileDragExit (const juce::StringArray&) { impl->endPreview(); }
void CollectionsBar::filesDropped (const juce::StringArray& files, int x, int y) { fileDragMove (files, x, y); impl->drop(); }
bool CollectionsBar::isInterestedInDragSource (const SourceDetails& d) { return isEditorTile (d.description) || DraggedItems::fromVar (d.description).has_value(); }
void CollectionsBar::itemDragMove (const SourceDetails& d)
{
    if (isEditorTile (d.description)) { impl->tileDrag = d.description; impl->dragTo (Impl::What::tile, d.localPosition.toFloat(), false); return; }
    if (auto items = DraggedItems::fromVar (d.description)) { impl->items = std::move (*items); impl->dragTo (Impl::What::items, d.localPosition.toFloat(), juce::ModifierKeys::currentModifiers.isAltDown()); }
}
void CollectionsBar::itemDragExit (const SourceDetails&) { impl->endPreview(); }
void CollectionsBar::itemDropped (const SourceDetails& d) { itemDragMove (d); impl->drop(); }

juce::Rectangle<int> CollectionsBar::rowBounds (std::int64_t node)
{
    const int i = impl->indexOf (node);
    const auto r = i > 0 ? impl->place (i).toNearestInt() : juce::Rectangle<int>();
    return getLocalBounds().contains (r.getCentre()) ? r : juce::Rectangle<int>();
}
bool CollectionsBar::scrollToRow (std::int64_t node)
{
    const int i = impl->indexOf (node);
    if (i < 1) return false;
    const auto r = impl->place (i);
    if (r.getY() < pad) impl->scrollTo (impl->scroll + r.getY() - pad);
    else if (r.getBottom() > (float) getHeight() - pad) impl->scrollTo (impl->scroll + r.getBottom() - (float) getHeight() + pad);
    return true;
}
OrgMenu* CollectionsBar::showNodeMenu (std::int64_t node, std::optional<juce::Point<int>> at)
{
    auto* o = impl->owner();
    auto items = o != nullptr ? nodeMenuItems (impl->model, node, impl->nodeView()) : std::vector<OrgMenu::Item>();
    if (items.empty()) return nullptr;
    impl->menuNode = node;
    repaint();
    const auto r = rowBounds (node);
    auto* menu = OrgMenu::show (*o, std::move (items), at ? *at : o->getLocalPoint (this, r.getBottomLeft().translated (30, 2)));
    menu->onDismiss = [safe = juce::Component::SafePointer<CollectionsBar> (this)] { if (safe != nullptr) { safe->impl->menuNode = 0; safe->repaint(); } };
    return menu;
}
ColourIconPopover* CollectionsBar::showColourIcon (std::int64_t node)
{
    auto* o = impl->owner();
    return o != nullptr ? ColourIconPopover::show (*o, impl->model, node, o->getLocalArea (this, rowBounds (node))) : nullptr;
}
void CollectionsBar::startRename (std::int64_t node)
{
    impl->finishRename (true);
    const auto info = impl->model.organisation().node (virt::NodeId { node });
    if (! info || ! scrollToRow (node)) return;
    const auto& t = theme();
    impl->renaming = node;
    impl->rename = std::make_unique<juce::TextEditor>();
    auto& e = *impl->rename;
    e.setFont (t.fontPx (15));
    e.setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
    e.setColour (juce::TextEditor::outlineColourId, t.colour (C::focus));
    e.setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
    e.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
    e.setColour (juce::TextEditor::highlightColourId, t.colour (C::sel).withAlpha (0.4f));
    e.setIndents (6, 0);
    e.setJustification (juce::Justification::centredLeft);
    e.setText (juce::String::fromUTF8 (info->name.c_str()), false);
    e.onReturnKey = [this] { impl->finishRename (true); };
    e.onEscapeKey = [this] { impl->finishRename (false); };
    e.onFocusLost = [this] { impl->finishRename (true); };
    addAndMakeVisible (e);
    impl->placeRename();
    e.grabKeyboardFocus();
    e.selectAll();
}
std::optional<std::int64_t> CollectionsBar::create (std::optional<std::int64_t> parent, virt::NodeKind kind)
{
    const auto made = impl->model.createNode (parent, kind);
    if (! made) return made;
    impl->choose (*made);
    startRename (*made);
    return made;
}
juce::PopupMenu CollectionsBar::newMenu()
{
    juce::PopupMenu m;
    juce::Component::SafePointer<CollectionsBar> safe (this);
    auto item = [&] (const char* name, virt::NodeKind kind, bool enabled = true) { m.addItem (name, enabled, false, [safe, kind] { if (safe != nullptr) safe->create (std::nullopt, kind); }); };
    m.addSectionHeader ("New");
    item ("Collection", virt::NodeKind::collection, impl->model.organisation().capabilities().collectionKind);
    item ("Folder", virt::NodeKind::folder);
    item ("Song project", virt::NodeKind::songProject);
    item ("Sample pack project", virt::NodeKind::packProject);
    m.addItem (juce::String::fromUTF8 ("Smart folder\xE2\x80\xA6"), [safe] { if (safe != nullptr) if (auto* o = safe->impl->owner()) SmartFolderEditor::show (*o, safe->impl->model, SmartFolderEditor::forNew (safe->impl->model, std::nullopt)); });
    return m;
}

} // namespace sv::gui
