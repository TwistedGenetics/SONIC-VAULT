#include "GroupsPanel.h"
#include "MainComponent.h"
#include "StallMonitor.h"
#include "Widgets.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <set>
#include <utility>

namespace sv::gui {
namespace {
constexpr float rowPad = 6.0f, rowStep = 18.0f, slot = 14.0f, gapX = 7.0f, moreWidth = 24.0f, plusWidth = 24.0f, dividerGap = 6.0f;
constexpr int findHeight = 42, barWidth = 12, edge = 22;
constexpr juce::uint32 springAfter = 740, springShown = 90, panelAfter = 350, leaveAfter = 450;   // the approved mock-up's times, in ms

void drawChevron (juce::Graphics& g, juce::Rectangle<float> box, bool open, float stroke)
{
    const float s = box.getWidth() / 24.0f;
    juce::Path p;
    if (open) { p.startNewSubPath (box.getX() + 6 * s, box.getY() + 9 * s); p.lineTo (box.getX() + 12 * s, box.getY() + 15 * s); p.lineTo (box.getX() + 18 * s, box.getY() + 9 * s); }
    else { p.startNewSubPath (box.getX() + 9 * s, box.getY() + 6 * s); p.lineTo (box.getX() + 15 * s, box.getY() + 12 * s); p.lineTo (box.getX() + 9 * s, box.getY() + 18 * s); }
    g.strokePath (p, juce::PathStrokeType (stroke * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
/** The picture ui.plus filling the box, drawn as lines: one on every row, and an icon is copied out of the store each time it is drawn (D-63). */
void drawPlus (juce::Graphics& g, juce::Rectangle<float> box)
{
    const float s = box.getWidth() / 16.0f, arm = 7.0f * s;     // the icon is 14 long with round ends of a line 2 wide
    const auto c = box.getCentre();
    juce::Path p;
    p.startNewSubPath (c.x, c.y - arm); p.lineTo (c.x, c.y + arm);
    p.startNewSubPath (c.x - arm, c.y); p.lineTo (c.x + arm, c.y);
    g.strokePath (p, juce::PathStrokeType (2.0f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
void drawDots (juce::Graphics& g, juce::Rectangle<float> r)
{
    for (int i = -1; i <= 1; ++i) g.fillEllipse (juce::Rectangle<float> (3.4f, 3.4f).withCentre ({ r.getCentreX() + (float) i * 6.0f, r.getCentreY() }));
}
juce::String withThousands (std::int64_t n)
{
    auto s = juce::String (n);
    for (int k = s.length() - 3; k > 0; k -= 3) s = s.substring (0, k) + "," + s.substring (k);
    return s;
}
std::string defaultIcon (virt::NodeKind k)
{
    switch (k)
    {
        case virt::NodeKind::group: return "ui.group";
        case virt::NodeKind::collection: return "ui.collection";
        case virt::NodeKind::smartFolder: return "ui.smart";
        case virt::NodeKind::songProject: return "ui.song-project";
        case virt::NodeKind::packProject: return "ui.pack-project";
        default: return "ui.folder";
    }
}

/** "Move to..." and "Copy to...": the places in Groups that can hold the node, with a search field. */
class PlacePicker final : public juce::Component, private juce::ListBoxModel, private juce::KeyListener
{
public:
    struct Place { std::optional<std::int64_t> node; juce::String name, where; std::string icon, custom; std::optional<juce::Colour> colour; int row = -1; };
    PlacePicker (juce::String heading, std::vector<virt::AreaRow> all, std::vector<Place> from, std::function<void (std::optional<std::int64_t>)> f)
        : title (std::move (heading)), rows (std::move (all)), places (std::move (from)), chosen (std::move (f))
    {
        const auto& t = theme();
        field.setFont (t.fontPx (16));
        field.setTextToShowWhenEmpty ("Find a folder", t.colour (C::ink3));
        field.onTextChange = [this] { filter(); };
        field.onReturnKey = [this] { pick (list.getSelectedRow()); };
        field.onEscapeKey = [this] { close(); };
        field.addKeyListener (this);
        list.setModel (this);
        list.setRowHeight (44);
        list.setColour (juce::ListBox::backgroundColourId, t.colour (C::panel));
        addAndMakeVisible (field);
        addAndMakeVisible (list);
        filter();
    }
    static void show (juce::Component& owner, PlacePicker* p)
    {
        p->setBounds (owner.getLocalBounds());
        owner.addAndMakeVisible (p);
        p->field.grabKeyboardFocus();
    }
    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const auto b = box().toFloat();
        juce::DropShadow (t.colour (C::scrim).withAlpha (0.55f), 40, { 0, 14 }).drawForRectangle (g, box());
        g.setColour (t.colour (C::panel));
        g.fillRoundedRectangle (b, 10);
        g.setColour (t.colour (C::line));
        g.drawRoundedRectangle (b.reduced (0.5f), 10, 1);
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (17, Weight::semibold));
        g.drawText (title, b.withHeight (46).reduced (16, 0), juce::Justification::centredLeft, true);
        if (shown.empty())
        {
            g.setColour (t.colour (C::ink2));
            g.setFont (t.fontPx (15));
            g.drawText (places.empty() ? "There is no other place for it in Groups." : "Nothing has that name.", b.withTrimmedTop (100).withHeight (40).reduced (16, 0), juce::Justification::centredLeft);
        }
    }
    void resized() override
    {
        auto b = box().reduced (12);
        b.removeFromTop (34);
        field.setBounds (b.removeFromTop (36));
        b.removeFromTop (8);
        list.setBounds (b);
        list.setVisible (! shown.empty());
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! box().contains (e.getPosition())) close(); }
    bool keyPressed (const juce::KeyPress& k) override { if (k == juce::KeyPress::escapeKey) close(); return true; }
private:
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre (std::min (460, getWidth() - 40), std::min (520, getHeight() - 40)); }
    void close()
    {
        setVisible (false);
        juce::MessageManager::callAsync ([self = juce::Component::SafePointer<PlacePicker> (this)] { if (self != nullptr) delete self.getComponent(); });
    }
    void filter()
    {
        shown.clear();
        const auto text = field.getText().trim().toStdString();
        const auto hits = virt::findRows (rows, text);
        const std::set<std::size_t> found (hits.begin(), hits.end());
        for (std::size_t i = 0; i < places.size(); ++i)
            if (text.empty() || (places[i].row >= 0 && found.count ((std::size_t) places[i].row))) shown.push_back (i);
        list.updateContent();
        list.selectRow (0);
        list.setVisible (! shown.empty());
        repaint();
    }
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override
    {
        const int by = k == juce::KeyPress::downKey ? 1 : k == juce::KeyPress::upKey ? -1 : 0;
        if (by == 0) return false;
        list.selectRow (juce::jlimit (0, std::max (0, (int) shown.size() - 1), list.getSelectedRow() + by));
        return true;
    }
    void pick (int i)
    {
        if (i < 0 || i >= (int) shown.size()) return;
        const auto node = places[shown[(std::size_t) i]].node;
        const auto f = chosen;
        close();
        if (f) f (node);
    }
    int getNumRows() override { return (int) shown.size(); }
    void listBoxItemClicked (int i, const juce::MouseEvent&) override { pick (i); }
    void paintListBoxItem (int i, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (i < 0 || i >= (int) shown.size()) return;
        const auto& t = theme();
        const auto& p = places[shown[(std::size_t) i]];
        if (selected) { g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (0, 0, (float) w, (float) h, 6); }
        const juce::Rectangle<float> ic (10, (float) h / 2 - 10, 20, 20);
        const auto image = p.custom.empty() ? juce::Image() : juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 (p.custom.c_str())));
        if (image.isValid()) g.drawImage (image, ic, juce::RectanglePlacement::centred);
        else t.drawIcon (g, p.icon, ic, p.colour.value_or (t.colour (C::ink2)));
        const bool two = p.where.isNotEmpty();
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (16, Weight::semibold));
        g.drawText (p.name, 40, two ? 3 : 0, w - 50, two ? 22 : h, juce::Justification::centredLeft, true);
        if (! two) return;
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (14));
        g.drawText (p.where, 40, 23, w - 50, 18, juce::Justification::centredLeft, true);
    }
    juce::String title;
    std::vector<virt::AreaRow> rows;
    std::vector<Place> places;
    std::vector<std::size_t> shown;
    std::function<void (std::optional<std::int64_t>)> chosen;
    juce::TextEditor field;
    juce::ListBox list;
};
} // namespace

struct GroupsPanel::Impl
{
    Impl (GroupsPanel& p, AppModel& m) : self (p), model (m) {}
    GroupsPanel& self;
    AppModel& model;
    bool open = true;
    std::int64_t chosen = 0, menuNode = 0;
    // ---- the list as it is open now: indices into AppModel::areaRows, which stay right until the version changes
    struct Line { int index; float y, h; };
    std::vector<Line> lines;
    std::uint64_t built = 0;
    juce::String builtText;                    // what was searched for when the lines were made
    bool stale = true;
    float total = 0;
    juce::String found;
    juce::TextEditor find;
    juce::ScrollBar bar { true };
    float scroll = 0;
    int hover = -1;
    // ---- renaming in place
    std::unique_ptr<juce::TextEditor> rename;
    std::int64_t renaming = 0;
    std::int64_t fresh = 0;                    // just made: the name typed now belongs to making it, one undo step
    // ---- a drag over the tree, whatever is dragged
    enum class What { nothing, node, files, items, tile, picture };
    What what = What::nothing;
    std::int64_t pressed = 0;                  // the row the button went down on
    DraggedItems items;                        // files and items
    juce::StringArray files;
    juce::var tile;
    juce::Point<float> at;
    DropPlan plan;
    DragView view;
    std::unique_ptr<DragOverlay> overlay;
    std::set<std::int64_t> sprung;             // opened only for this drag: not stored
    bool panelSprung = false, holdSpring = false, copying = false;
    std::int64_t waitNode = 0;
    /** What just opened: it stays the target while the pointer rests where it was, also when the rows moved to show what is in it (D-62). */
    std::int64_t justOpened = 0;
    juce::Point<float> openedAt;
    juce::uint32 waitSince = 0, headSince = 0, leftSince = 0;

    const std::vector<virt::AreaRow>& rows() { return model.areaRows (virt::Area::groups); }
    bool isOpenRow (const virt::AreaRow& r) const { return ! r.collapsed || sprung.count (r.id.value) > 0; }
    static bool divider (const virt::AreaRow& r) { return r.depth == 1; }
    float heightOf (const virt::AreaRow& r) const { return theme().size (S::treeRowHeight) + (divider (r) ? 10.0f : 0.0f); }

    void sync()
    {
        const auto version = model.organisationVersion();
        const auto typed = find.getText().trim();
        if (! stale && version == built && typed == builtText) return;
        stale = false;
        built = version;
        builtText = typed;
        const auto& all = rows();
        lines.clear();
        lines.reserve (all.size());
        const auto text = typed.toStdString();
        std::vector<char> way;
        found.clear();
        if (! text.empty())
        {
            // Only what has the words, and the way to it, all open.
            const auto hits = virt::findRows (all, text);
            way.assign (all.size(), 0);
            for (const auto i : hits) way[i] = 1;
            std::vector<std::size_t> path;
            for (std::size_t i = 0; i < all.size(); ++i)
            {
                path.resize (std::min (path.size(), (std::size_t) all[i].depth - 1));
                path.push_back (i);
                if (way[i] == 1) for (const auto p : path) if (way[p] == 0) way[p] = 2;
            }
            found = juce::String ((int) hits.size()) + " found";
        }
        float y = 0;
        int closedAt = 1 << 30;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const auto& r = all[i];
            if (way.empty())
            {
                if (r.depth > closedAt) continue;
                closedAt = r.hasChildren && ! isOpenRow (r) ? r.depth : 1 << 30;
            }
            else if (way[i] == 0) continue;
            if (divider (r) && ! lines.empty()) y += dividerGap;
            const float h = heightOf (r);
            lines.push_back ({ (int) i, y, h });
            y += h;
        }
        total = y + 24;
        hover = -1;
        updateBar();
    }
    juce::Rectangle<int> area() const
    {
        if (! open) return {};
        return self.getLocalBounds().withTrimmedTop (self.headingHeight() + findHeight).withTrimmedRight (needsBar ? barWidth : 0);
    }
    bool needsBar = false;
    void updateBar()
    {
        needsBar = open && total - 24 > (float) (self.getHeight() - self.headingHeight() - findHeight);
        const auto a = area();
        bar.setVisible (needsBar);
        bar.setBounds (a.getRight(), a.getY(), barWidth, std::max (0, a.getHeight()));
        if (! needsBar) scroll = 0;
        scroll = juce::jlimit (0.0f, std::max (0.0f, total - (float) a.getHeight()), scroll);
        bar.setRangeLimits (0.0, std::max (1.0, (double) std::max (total, (float) a.getHeight())), juce::dontSendNotification);
        bar.setCurrentRange (scroll, std::max (1, a.getHeight()), juce::dontSendNotification);
    }
    void scrollTo (float y)
    {
        const float before = scroll;
        scroll = y;
        updateBar();
        if (scroll != before) { placeRename(); self.repaint(); }
    }
    int lineAtContent (float y) const
    {
        const auto it = std::upper_bound (lines.begin(), lines.end(), y, [] (float v, const Line& l) { return v < l.y; });
        if (it == lines.begin()) return -1;
        const auto i = (int) (it - lines.begin()) - 1;
        return y < lines[(std::size_t) i].y + lines[(std::size_t) i].h ? i : -1;
    }
    int lineOf (std::int64_t node)
    {
        const auto& all = rows();
        for (std::size_t i = 0; i < lines.size(); ++i) if (all[(std::size_t) lines[i].index].id.value == node) return (int) i;
        return -1;
    }
    /** The divider that stays at the top, and where it is drawn (pushed up by the next one). */
    std::optional<std::pair<int, float>> stuck()
    {
        const auto& all = rows();
        const auto it = std::upper_bound (lines.begin(), lines.end(), scroll, [] (float v, const Line& l) { return v < l.y; });
        if (it == lines.begin()) return std::nullopt;
        int i = (int) (it - lines.begin()) - 1;
        while (i > 0 && ! divider (all[(std::size_t) lines[(std::size_t) i].index])) --i;
        const auto& l = lines[(std::size_t) i];
        if (l.y >= scroll) return std::nullopt;                          // in its own place
        float top = 0;
        for (std::size_t k = (std::size_t) (it - lines.begin()); k < lines.size() && lines[k].y < scroll + l.h + dividerGap; ++k)
            if (divider (all[(std::size_t) lines[k].index])) { top = std::min (0.0f, lines[k].y - scroll - l.h); break; }
        return std::pair { i, top };
    }
    /** The line under a point of the panel and where that line is drawn. */
    std::optional<std::pair<int, juce::Rectangle<float>>> hit (juce::Point<float> p)
    {
        sync();
        const auto a = area().toFloat();
        if (! a.contains (p)) return std::nullopt;
        if (const auto s = stuck())
        {
            const auto r = juce::Rectangle<float> (0, a.getY() + s->second, a.getWidth(), lines[(std::size_t) s->first].h);
            if (r.contains (p)) return std::pair { s->first, r };
        }
        const int i = lineAtContent (p.y - a.getY() + scroll);
        if (i < 0) return std::nullopt;
        return std::pair { i, boundsOf (i) };
    }
    juce::Rectangle<float> boundsOf (int line) const
    {
        const auto a = area().toFloat();
        const auto& l = lines[(std::size_t) line];
        return { 0, a.getY() + l.y - scroll, a.getWidth(), l.h };
    }
    const virt::AreaRow& rowOf (int line) { return rows()[(std::size_t) lines[(std::size_t) line].index]; }
    float padOf (const virt::AreaRow& r) const { return rowPad + std::min ((float) (r.depth - 1) * rowStep, std::max (0.0f, (float) area().getWidth() - 144.0f)); }
    float lineEnd (int line)
    {
        // Where the row and everything shown inside it end.
        const int depth = rowOf (line).depth;
        std::size_t k = (std::size_t) line + 1;
        while (k < lines.size() && rowOf ((int) k).depth > depth) ++k;
        const auto r = boundsOf ((int) k - 1);
        return r.getBottom();
    }
    std::optional<NodeRow> nodeRow (juce::Point<float> p)
    {
        const auto h = hit (p);
        return h ? std::optional<NodeRow> (nodeRowAt (h->first, h->second)) : std::nullopt;
    }
    NodeRow nodeRowAt (int line, juce::Rectangle<float> bounds)
    {
        const auto& r = rowOf (line);
        NodeRow n;
        n.id = r.id.value; n.groups = true; n.heading = divider (r); n.collapsed = ! isOpenRow (r) && builtText.isEmpty(); n.hasChildren = r.hasChildren;
        n.top = bounds.getY(); n.height = bounds.getHeight(); n.lineX = padOf (r) + (divider (r) ? 8.0f : 0.0f);
        return n;
    }

    // ---- choosing --------------------------------------------------------------------------------------------
    void choose (std::int64_t node)
    {
        chosen = node;
        self.repaint();
        if (node > 0)
            if (const auto info = model.organisation().node (virt::NodeId { node }))
            {
                Source s;
                s.kind = SourceKind::collection;
                s.nodeId = node;
                s.label = info->name;
                if (info->kind == virt::NodeKind::smartFolder)
                {
                    s.kind = SourceKind::smart;
                    if (const auto q = model.organisation().smartQuery (virt::NodeId { node })) s.smartText = q->text;
                }
                AppModel::ListScope scope (model, ListId::groups);
                model.setSource (s);
            }
        if (self.onChoose) self.onChoose (node);
    }
    void toggle (const virt::AreaRow& r)
    {
        if (! r.hasChildren || find.getText().trim().isNotEmpty()) return;
        TreeItem item;
        item.kind = TreeItem::Kind::collection;
        item.id = r.id.value;
        model.toggleCollapsed (item);
        self.repaint();
    }
    void openWay (std::int64_t node)
    {
        // The folders the node is in, opened and kept open.
        const auto& all = rows();
        std::vector<std::int64_t> closed;
        std::optional<virt::NodeId> up;
        for (const auto& r : all) if (r.id.value == node) up = r.parent;
        for (std::size_t i = all.size(); up && i-- > 0;)
            if (all[i].id == *up) { if (all[i].collapsed) closed.push_back (all[i].id.value); up = all[i].parent; }
        for (auto id : closed) (void) model.organisation().setCollapsed (virt::NodeId { id }, false);      // not an undo step (D-39)
        if (! closed.empty()) model.rebuildTree();
    }
    bool bringIntoView (std::int64_t node, float below = 0)
    {
        sync();
        const int i = lineOf (node);
        if (i < 0) return false;
        const auto& l = lines[(std::size_t) i];
        const float h = (float) area().getHeight(), head = divider (rowOf (i)) ? 0.0f : theme().size (S::treeRowHeight) + 10.0f;   // not behind the divider at the top
        if (l.y - head < scroll) scrollTo (l.y - head);
        else if (l.y + l.h + below > scroll + h) scrollTo (std::min (l.y + l.h + below - h, l.y - head));
        return true;
    }

    // ---- menus and names ---------------------------------------------------------------------------------------
    juce::Component* owner()
    {
        juce::Component* o = self.findParentComponentOfClass<MainComponent>();
        return o != nullptr ? o : self.getTopLevelComponent();
    }
    NodeView nodeView()
    {
        juce::Component::SafePointer<GroupsPanel> safe (&self);
        NodeView v;
        v.groups = true;
        v.owner = [safe] { return safe != nullptr ? safe->impl->owner() : nullptr; };
        v.rename = [safe] (std::int64_t n) { if (safe != nullptr) safe->startRename (n); };
        v.colourIcon = [safe] (std::int64_t n) { if (safe != nullptr) safe->showColourIcon (n); };
        v.smartFolder = [safe] (SmartFolderEditor::Setup s) { if (safe != nullptr) if (auto* o = safe->impl->owner()) SmartFolderEditor::show (*o, safe->impl->model, std::move (s)); };
        v.repaint = [safe] { if (safe != nullptr) safe->repaint(); };
        v.create = [safe] (std::optional<std::int64_t> parent, virt::NodeKind kind) { if (safe != nullptr) safe->create (parent, kind); };
        v.choosePlace = [safe] (std::int64_t n, bool copy) { if (safe != nullptr) safe->impl->choosePlace (n, copy); };
        if (self.onExportNode) v.exportNode = [safe] (std::int64_t n, std::string name) { if (safe != nullptr && safe->onExportNode) safe->onExportNode (n, name); };
        return v;
    }
    PlacePicker::Place placeOf (const virt::AreaRow& r, int index, const juce::String& where) const
    {
        PlacePicker::Place p;
        p.node = r.id.value; p.row = index; p.where = where;
        p.name = juce::String::fromUTF8 (r.name.c_str());
        p.icon = r.icon && r.icon->kind == virt::IconRef::Kind::builtin ? r.icon->key : defaultIcon (r.kind);
        if (r.icon && r.icon->kind == virt::IconRef::Kind::custom && ! model.iconFolder().empty()) p.custom = pathToUtf8 (model.iconFolder() / (r.icon->key + ".png"));
        if (r.colour) p.colour = juce::Colour::fromString ("ff" + juce::String (r.colour->substr (1)));
        return p;
    }
    void choosePlace (std::int64_t node, bool copy)
    {
        auto* o = owner();
        const auto info = model.organisation().node (virt::NodeId { node });
        if (o == nullptr || ! info) return;
        const auto& all = rows();
        std::vector<PlacePicker::Place> places;
        if (virt::childAllowed (std::nullopt, info->kind) && (copy || info->parent))
        {
            PlacePicker::Place top;
            top.name = info->kind == virt::NodeKind::group ? "The top level, as a divider" : "The Collections tab";
            top.where = info->kind == virt::NodeKind::group ? juce::String() : juce::String ("Out of Groups");
            top.icon = info->kind == virt::NodeKind::group ? "ui.group" : "ui.collections";
            places.push_back (top);
        }
        juce::StringArray path;
        int inside = 0;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const auto& r = all[i];
            while (path.size() >= r.depth) path.remove (path.size() - 1);
            const auto where = path.joinIntoString (juce::String::fromUTF8 (" \xE2\x80\xBA "));
            path.add (juce::String::fromUTF8 (r.name.c_str()));
            if (inside > 0 && r.depth <= inside) inside = 0;
            if (r.id.value == node) inside = r.depth;                         // not into itself or what is in it
            if (inside > 0 || ! virt::childAllowed (r.kind, info->kind) || (! copy && info->parent && *info->parent == r.id)) continue;
            places.push_back (placeOf (r, (int) i, where));
        }
        juce::Component::SafePointer<GroupsPanel> safe (&self);
        const auto name = juce::String::fromUTF8 (("\xE2\x80\x9C" + info->name + "\xE2\x80\x9D").c_str());
        PlacePicker::show (*o, new PlacePicker ((copy ? "Copy " : "Move ") + name + " to", all, std::move (places), [safe, node, copy] (std::optional<std::int64_t> to)
        {
            if (safe == nullptr) return;
            DropPlan p;
            p.mode = DragView::Mode::into;
            p.parent = to;
            if (dropNode (safe->impl->model, node, p, copy) && to) safe->impl->showArrived (*to);
        }));
    }
    void showArrived (std::int64_t node)
    {
        (void) model.organisation().setCollapsed (virt::NodeId { node }, false);
        model.rebuildTree();
        openWay (node);
        bringIntoView (node, 60);
        self.repaint();
    }
    void placeRename()
    {
        if (rename == nullptr) return;
        const int i = lineOf (renaming);
        if (i < 0) { rename->setVisible (false); return; }
        const auto r = boundsOf (i).toNearestInt();
        const auto& row = rowOf (i);
        const int x = (int) (padOf (row) + slot + gapX + (divider (row) ? 24 : 18) + 3);
        rename->setBounds (x, r.getY() + 2, area().getWidth() - x - 6, r.getHeight() - 4);
        rename->setVisible (r.getY() >= area().getY() - 2 && r.getBottom() <= area().getBottom() + 2);
    }
    void finishRename (bool keep)
    {
        if (rename == nullptr) return;
        const auto node = renaming;
        const auto text = trim (rename->getText().toStdString());
        const bool justMade = std::exchange (fresh, 0) == node;
        renaming = 0;
        const bool hadFocus = rename->hasKeyboardFocus (true);
        auto gone = std::move (rename);                                      // deleted after this call, never inside its own callback
        gone->setVisible (false);
        juce::MessageManager::callAsync ([e = std::shared_ptr<juce::TextEditor> (gone.release())] {});
        if (keep && ! text.empty())
            if (const auto info = model.organisation().node (virt::NodeId { node }); info && info->name != text)
            {
                if (justMade) model.nameNewNode (virt::NodeId { node }, text);                          // D-63 (stream I)
                else model.organise ("Could not rename it", [&] { return model.organisation().rename (virt::NodeId { node }, text); });
            }
        if (hadFocus && self.isShowing()) self.grabKeyboardFocus();
        self.repaint();
    }

    // ---- drags -------------------------------------------------------------------------------------------------
    bool dragging() const { return what != What::nothing; }
    void dragTo (What w, juce::Point<float> p, bool copy)
    {
        if (what == What::nothing) { sprung.clear(); holdSpring = false; justOpened = 0; }
        // Counted from where it opened, not from the last event: moved slowly, each of them is one point or less.
        if (holdSpring && p.getDistanceFrom (openedAt) > 3.0f) { holdSpring = false; justOpened = 0; }
        what = w; at = p; copying = copy; leftSince = 0;
        replan();
        if (! self.isTimerRunning()) self.startTimer (30);
    }
    std::optional<NodeRow> targetRow()
    {
        sync();
        if (justOpened != 0) if (const int i = lineOf (justOpened); i >= 0) return nodeRowAt (i, boundsOf (i));
        return nodeRow (at);
    }
    void replan()
    {
        plan = {};
        const auto row = targetRow();
        const auto now = juce::Time::getMillisecondCounter();
        const bool onHeading = ! open && self.getLocalBounds().toFloat().contains (at);
        headSince = onHeading ? (headSince == 0 ? now : headSince) : 0;
        juce::String chip;
        std::string icon = "category.loop";
        auto colour = theme().colour (C::sel);
        int badge = 0;
        switch (what)
        {
            case What::nothing: return;
            case What::node:
            {
                if (row)
                {
                    plan = planNodeOn (model, view.dragged, *row, justOpened != 0 ? row->top + row->height / 2 : at.y, copying);
                    if (plan.mode == DragView::Mode::insert && plan.after)
                        if (const auto h = hit (at)) plan.lineY = std::min (lineEnd (h->first), (float) area().getBottom());
                }
                const auto& all = rows();
                for (const auto& r : all)
                    if (r.id.value == view.dragged)
                    {
                        const auto p = placeOf (r, 0, {});
                        chip = p.name; icon = p.icon; colour = p.colour.value_or (theme().colour (C::ink2));
                        break;
                    }
                break;
            }
            case What::files:
            {
                std::vector<std::int64_t> ids;
                for (const auto& ref : items.refs) ids.push_back (ref.id);
                if (row) plan = planSamplesOn (model, ids, *row, true);
                chip = items.firstName; badge = (int) items.refs.size();
                break;
            }
            case What::items: if (row) plan = planItemsOn (model, items, *row, copying); chip = items.firstName; badge = (int) items.refs.size(); break;
            case What::tile:  if (row) plan = planTileOn (model, tile, *row, true); chip = tile.getProperty ("name", "").toString(); badge = 1; break;
            case What::picture:
                chip = items.firstName; icon = "ui.image";
                if (row)
                {
                    plan.mode = DragView::Mode::into; plan.target = row->id; plan.parent = row->id;
                    if (const auto info = model.organisation().node (virt::NodeId { row->id })) plan.title = "Use as the picture of " + juce::String::fromUTF8 (info->name.c_str());
                    plan.hint = "You see it before it is used. Your file is not changed.";
                }
                break;
        }
        if (onHeading) { plan.title = juce::String::fromUTF8 ("Groups opens\xE2\x80\xA6"); plan.hint = "Keep holding here."; }
        // What a closed folder does while the pointer rests on it.
        const bool springs = row && row->collapsed && row->hasChildren && ! holdSpring && what != What::picture && plan.mode != DragView::Mode::insert && row->id != view.dragged
                             && ! (what == What::node && plan.mode == DragView::Mode::deny);
        const auto wanted = springs ? row->id : 0;
        if (wanted != waitNode) { waitNode = wanted; waitSince = now; }
        // The chip and the words at the pointer, over the whole window.
        if (auto* o = owner())
        {
            if (overlay == nullptr) overlay = std::make_unique<DragOverlay>();
            if (overlay->getParentComponent() != o) o->addAndMakeVisible (*overlay);
            overlay->setBounds (o->getLocalBounds());
            overlay->toFront (false);
            view.mode = plan.mode; view.target = plan.target; view.insertY = plan.lineY; view.insertX = plan.lineX;
            view.pointer = o->getLocalPoint (&self, at);
            view.chip = chip; view.chipIcon = icon; view.chipColour = colour; view.badge = badge;
            view.tipTitle = plan.mode == DragView::Mode::insert ? juce::String() : plan.title;
            view.tipText = plan.mode == DragView::Mode::insert ? juce::String() : plan.hint;
            auto shown = view;
            if (shown.mode == DragView::Mode::none) shown.mode = DragView::Mode::insert;             // the chip still follows
            overlay->setView (shown);
        }
        self.repaint();
    }
    void tick()
    {
        const auto now = juce::Time::getMillisecondCounter();
        if (what == What::nothing)
        {
            // Left with the button still down: what opened on the way closes again, unless the drag comes back.
            if (leftSince == 0) { self.stopTimer(); return; }
            if (now - leftSince >= leaveAfter) settle (0);
            return;
        }
        if (headSince != 0 && now - headSince >= panelAfter) { headSince = 0; self.springOpenForDrag(); replan(); return; }
        if (waitNode != 0 && now - waitSince >= springShown + springAfter)
        {
            const auto node = waitNode;
            waitNode = 0;
            sprung.insert (node);
            stale = true;
            holdSpring = true;                                              // nothing more opens, and nothing scrolls, until the pointer moves
            justOpened = node;
            openedAt = at;
            sync();
            int kids = 0;
            for (int i = lineOf (node) + 1; i > 0 && i < (int) lines.size() && rowOf (i).depth > rowOf (lineOf (node)).depth && kids < 5; ++i) ++kids;
            bringIntoView (node, (float) kids * theme().size (S::treeRowHeight) + 34);
            replan();
            return;
        }
        if (waitNode != 0 && now - waitSince >= springShown) self.repaint();
        const auto a = area().toFloat();
        if (justOpened == 0 && a.withTrimmedTop (-8).expanded (0, 8).contains (at))
        {
            const float by = at.y > a.getBottom() - edge ? 7.0f : at.y < a.getY() + 18 ? -7.0f : 0.0f;
            if (by != 0) { const float before = scroll; scrollTo (scroll + by); if (scroll != before) replan(); }
        }
    }
    void endPreview()
    {
        what = What::nothing;
        justOpened = 0;
        plan = {}; view = {};
        waitNode = 0; headSince = 0;
        if (overlay != nullptr) { overlay->setView ({}); if (auto* p = overlay->getParentComponent()) p->removeChildComponent (overlay.get()); }
        self.repaint();
    }
    void left()                                                             // the drag went elsewhere
    {
        endPreview();
        leftSince = juce::Time::getMillisecondCounter();
        if (! self.isTimerRunning()) self.startTimer (30);
    }
    /** After a drag: what opened only on the way closes again; the way to `target` stays open. */
    void settle (std::int64_t target)
    {
        leftSince = 0;
        self.stopTimer();
        std::vector<std::int64_t> keep;
        if (target > 0)
        {
            const auto& all = rows();
            std::optional<virt::NodeId> up = virt::NodeId { target };
            for (std::size_t i = all.size(); up && i-- > 0;) if (all[i].id == *up) { keep.push_back (up->value); up = all[i].parent; }
        }
        bool changed = false;
        for (auto id : keep) if (sprung.count (id)) { (void) model.organisation().setCollapsed (virt::NodeId { id }, false); changed = true; }
        if (changed) model.rebuildTree();
        if (! sprung.empty()) { sprung.clear(); stale = true; }
        if (panelSprung)
        {
            panelSprung = false;
            if (target > 0) { if (self.onOpenChanged) self.onOpenChanged (true, true); }       // something is in Groups now: it stays open
            else { open = false; self.resized(); if (self.onOpenChanged) self.onOpenChanged (false, false); }
        }
        self.repaint();
    }
    void askFolder (std::int64_t divider, const juce::String& confirm, std::function<void (const std::string&)> done, std::function<void()> no, std::function<void()> cancelled = {})
    {
        auto* o = owner();
        const auto info = model.organisation().node (virt::NodeId { divider });
        if (o == nullptr || ! info) { no(); return; }
        OrgDialog::Setup s;
        s.title = juce::String::fromUTF8 (("New folder in \xE2\x80\x9C" + info->name + "\xE2\x80\x9D").c_str());
        s.message = "A divider holds folders, so the samples go into a new one. Give it a name.";
        s.confirm = confirm;
        s.textField = true;
        s.text = "New folder";
        s.onConfirm = [done] (const juce::String& t) { const auto name = trim (t.toStdString()); done (name.empty() ? std::string ("New folder") : name); };
        s.onCancel = std::move (cancelled);
        OrgDialog::show (*o, s);
        no();
    }
    void drop()
    {
        const auto w = what;
        const auto p = plan;
        const auto dragged = items;
        const auto pictures = files;
        const auto theTile = tile;
        const auto node = view.dragged;
        const bool copy = copying;
        endPreview();
        juce::Component::SafePointer<GroupsPanel> safe (&self);
        if (w == What::node)
        {
            const bool done = dropNode (model, node, p, copy);
            settle (done ? p.parent.value_or (0) : 0);
            if (done) bringIntoView (node);
            return;
        }
        if (p.mode != DragView::Mode::into || ! p.parent) { settle (0); return; }
        const auto to = *p.parent;
        if (w == What::picture)
        {
            settle (to);
            if (auto* o = owner()) IconImportDialog::show (*o, model, to, std::filesystem::path (utf8ToPath (pictures[0].toStdString())));
            return;
        }
        if (w == What::tile)
        {
            const auto token = (std::int64_t) (juce::int64) theTile.getProperty ("sonicVaultEditorTile", 0);
            auto give = [safe, token, to, ask = p.askFolder] (const std::string& name)
            {
                if (safe == nullptr) return;
                auto& me = *safe->impl;
                virt::Destination d;
                if (ask) d.create = virt::NewFolder { virt::NodeId { to }, { name } }; else d.node = virt::NodeId { to };
                me.settle (to);
                if (safe->onEditorTileTo) { safe->onEditorTileTo (token, d); return; }
                std::int64_t where = to;
                if (ask && ! me.model.organise ("Could not make the folder", [&]() -> sv::Result<void> { auto r = virt::openDestination (me.model.organisation(), d); if (! r) return r.error(); where = r->value; return {}; })) return;
                if (safe != nullptr && safe->onEditorTileDropped) safe->onEditorTileDropped (token, where);
            };
            if (! p.askFolder) { give ({}); return; }
            // SV-ENG-023: an editor in a window of its own may lie over this one. This window comes forward to ask, and gets the keyboard;
            // answered, the editor does, before anything that it may ask in turn.
            auto back = [safe, token] { if (safe != nullptr && safe->onEditorTileAnswered) safe->onEditorTileAnswered (token); };
            if (auto* top = self.getTopLevelComponent()) top->toFront (true);
            askFolder (to, "Create and add", [give, back] (const std::string& name) { back(); give (name); }, [&] { settle (to); }, back);
            return;
        }
        auto put = [safe, dragged, p, to] (const std::string& name)
        {
            if (safe == nullptr) return;
            auto& me = *safe->impl;
            const auto where = dropItems (me.model, dragged, p, name);
            me.settle (where ? to : 0);
            if (! where || safe == nullptr) return;
            const bool fromGroups = dragged.fromNode > 0 && ! dragged.itemIds.empty();
            if (! fromGroups) { me.openWay (*where); me.choose (*where); }                       // seen where it went; a move leaves the list as it is
            me.bringIntoView (*where);
        };
        if (p.askFolder) askFolder (to, p.move ? "Create and move" : "Create and add", put, [&] { settle (to); }); else put ({});
    }

    // ---- drawing -----------------------------------------------------------------------------------------------
    juce::Rectangle<int> plusButton() const { const int h = self.headingHeight(); return { self.getWidth() - 66, (h - 30) / 2, 28, 30 }; }
    juce::Rectangle<int> moreButton() const { const int h = self.headingHeight(); return { self.getWidth() - 36, (h - 30) / 2, 28, 30 }; }
    int hoverButton = 0;                                                     // 1: plus, 2: more
    std::int64_t hoverPlus = 0, pressedPlus = 0, madeByPlus = 0;            // the row whose own plus is under the pointer, pressed, and what it made
    /** A row has a plus where a folder may go into it. */
    static bool holdsFolders (const virt::AreaRow& r) { return r.depth < virt::maxDepth && virt::childAllowed (r.kind, virt::NodeKind::folder); }
    /** Where the name, the count, the plus and the dots of a row are: beside each other, never touching. A name with little
        room left takes the count's place. No plus: its place is empty, so that the counts stay under each other. */
    struct Parts { juce::Rectangle<float> icon, name, count, plus, dots; juce::String countText; };
    Parts partsOf (const virt::AreaRow& row, juce::Rectangle<float> r) const
    {
        Parts p;
        const float size = divider (row) ? 24.0f : 18.0f;
        p.icon = { padOf (row) + slot + gapX, r.getCentreY() - size / 2, size, size };
        p.dots = r.withLeft (r.getRight() - moreWidth - 2);
        if (holdsFolders (row)) p.plus = r.withLeft (p.dots.getX() - plusWidth).withRight (p.dots.getX());
        const float x = p.icon.getRight() + gapX, right = p.dots.getX() - plusWidth - 3;
        const auto n = model.nodeCount (row.id.value);
        if (n >= 0) p.countText = withThousands (n);
        float cw = p.countText.isEmpty() ? 0.0f : textWidth (theme().font (F::secondary), p.countText) + 2;
        if (right - x - cw - 6 < 56) { p.countText.clear(); cw = 0; }
        p.count = { right - cw, r.getY(), cw, r.getHeight() };
        p.name = { x, r.getY(), std::max (0.0f, right - (cw > 0 ? cw + 6 : 0) - x), r.getHeight() };
        return p;
    }
    void paintRow (juce::Graphics& g, int line, juce::Rectangle<float> r)
    {
        const auto& t = theme();
        const auto& row = rowOf (line);
        const auto id = row.id.value;
        const bool top = divider (row), isChosen = id == chosen;
        const auto tint = row.colour ? juce::Colour::fromString ("ff" + juce::String (row.colour->substr (1))) : t.colour (C::ink2);
        if (top) { g.setColour (t.colour (C::well)); g.fillRect (r); }
        if (isChosen || line == hover) { g.setColour (t.colour (C::raised).withMultipliedAlpha (isChosen ? 1.0f : 0.5f)); g.fillRect (r); }
        if (top) { g.setColour (row.colour ? tint : t.colour (C::line)); g.fillRect (r.withHeight (2)); }
        if (isChosen) { g.setColour (t.colour (C::sel)); g.fillRect (r.withWidth (3)); }
        if (dragging() && view.target == id && (view.mode == DragView::Mode::into || view.mode == DragView::Mode::deny))
        {
            const bool deny = view.mode == DragView::Mode::deny;
            g.setColour (t.colour (deny ? C::denyFill : C::dropFill));
            g.fillRoundedRectangle (r.reduced (1), 6);
            const auto now = juce::Time::getMillisecondCounter();
            if (waitNode == id && now - waitSince >= springShown)            // how long until it opens
            {
                g.setColour (t.colour (C::sel).withAlpha (0.35f));
                g.fillRoundedRectangle (r.reduced (1).withWidth ((r.getWidth() - 2) * std::min (1.0f, (float) (now - waitSince - springShown) / (float) springAfter)), 6);
            }
            g.setColour (t.colour (deny ? C::coral : C::sel));
            g.drawRoundedRectangle (r.reduced (2), 6, 2);
        }
        if (menuNode == id) { g.setColour (t.colour (C::focus)); g.drawRoundedRectangle (r.reduced (1), 6, 2); }
        const float x = padOf (row);
        const bool openNow = find.getText().trim().isNotEmpty() || isOpenRow (row);
        if (row.hasChildren) { g.setColour (t.colour (C::ink3)); drawChevron (g, { x, r.getCentreY() - slot / 2, slot, slot }, openNow, 2.4f); }
        const auto parts = partsOf (row, r);
        const auto box = parts.icon;
        juce::Image own;
        if (row.icon && row.icon->kind == virt::IconRef::Kind::custom && ! model.iconFolder().empty())
            own = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 (pathToUtf8 (model.iconFolder() / (row.icon->key + ".png")).c_str())));
        if (own.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            g.drawImage (own, box, juce::RectanglePlacement::centred);
        }
        else t.drawIcon (g, row.icon && row.icon->kind == virt::IconRef::Kind::builtin ? row.icon->key : defaultIcon (row.kind), box, tint);
        g.setColour (t.colour (C::ink));
        g.setFont (t.font (F::body, top ? Weight::bold : row.kind == virt::NodeKind::group ? Weight::semibold : Weight::regular));
        g.drawText (juce::String::fromUTF8 (row.name.c_str()), parts.name, juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink3));
        g.setFont (t.font (F::secondary));
        g.drawText (parts.countText, parts.count, juce::Justification::centredRight, false);
        const auto marks = t.colour (line == hover || isChosen ? C::ink : C::ink2);
        if (! parts.plus.isEmpty())
        {
            if (hoverPlus == id || pressedPlus == id) { g.setColour (t.colour (pressedPlus == id ? C::line : C::raised).brighter (hoverPlus == id && isChosen ? 0.12f : 0.0f)); g.fillRoundedRectangle (parts.plus.withSizeKeepingCentre (plusWidth - 1, 26), 6); }
            g.setColour (marks);
            drawPlus (g, parts.plus.withSizeKeepingCentre (17, 17));
        }
        g.setColour (marks);
        drawDots (g, parts.dots);
        if (what == What::node && id == view.dragged) { g.setColour (t.colour (C::panel).withAlpha (0.6f)); g.fillRect (r); }
    }
    void paint (juce::Graphics& g)
    {
        const auto& t = theme();
        g.fillAll (t.colour (C::panel));
        auto head = self.getLocalBounds().removeFromTop (self.headingHeight()).toFloat();
        if (what != What::nothing && ! open) { g.setColour (t.colour (C::dropFill)); g.fillRect (head); g.setColour (t.colour (C::sel)); g.drawRect (head, 2.0f); }
        g.setColour (t.colour (C::ink3));
        drawChevron (g, { 10, head.getCentreY() - 8, 16, 16 }, open, 2.4f);
        g.setColour (t.colour (C::ink));
        g.setFont (t.font (F::heading, Weight::semibold));
        g.drawText ("Groups", head.withTrimmedLeft (32).withTrimmedRight (67), juce::Justification::centredLeft);
        for (const auto& [r, i] : { std::pair { plusButton(), 1 }, { moreButton(), 2 } })
            if (hoverButton == i) { g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (r.toFloat(), 6); }
        t.drawIcon (g, "ui.plus", plusButton().toFloat().withSizeKeepingCentre (18, 18), t.colour (C::ink2));
        g.setColour (t.colour (C::ink2));
        drawDots (g, moreButton().toFloat());
        g.setColour (t.colour (C::line));
        g.fillRect (head.removeFromBottom (1));
        if (! open) return;
        sync();
        if (found.isNotEmpty())
        {
            g.setColour (t.colour (C::ink2));
            g.setFont (t.font (F::secondary));
            g.drawText (found, find.getBounds().withX (find.getRight() + 4).withRight (self.getWidth() - 8), juce::Justification::centredRight);
        }
        const auto a = area();
        if (lines.empty())
        {
            g.setColour (t.colour (C::ink2));
            g.setFont (t.font (F::body));
            g.drawFittedText (rows().empty() ? "No dividers yet. The plus makes your first one, for example a genre or a track, with folders in it." : "Nothing in Groups has that name.",
                              a.reduced (14, 10), juce::Justification::topLeft, 5, 1.0f);
            return;
        }
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (a);
        const auto clip = g.getClipBounds().toFloat();
        const auto from = std::upper_bound (lines.begin(), lines.end(), clip.getY() - (float) a.getY() + scroll, [] (float v, const Line& l) { return v < l.y + l.h; });
        drawn = 0;
        for (auto it = from; it != lines.end(); ++it)
        {
            const int i = (int) (it - lines.begin());
            const auto r = boundsOf (i);
            if (r.getY() > clip.getBottom()) break;
            paintRow (g, i, r);
            ++drawn;
        }
        if (const auto s = stuck())
        {
            const auto r = juce::Rectangle<float> (0, (float) a.getY() + s->second, (float) a.getWidth(), lines[(std::size_t) s->first].h);
            paintRow (g, s->first, r);
            g.setColour (t.colour (C::line));
            g.fillRect (r.withTop (r.getBottom() - 1));
        }
        if (what == What::node && view.mode == DragView::Mode::insert)
        {
            const float w = (float) a.getWidth(), y = juce::jlimit ((float) a.getY() + 2, (float) a.getBottom() - 2, view.insertY);
            g.setColour (t.colour (C::sel));
            g.fillRoundedRectangle (view.insertX, y - 1.5f, w - 8 - view.insertX, 3.0f, 1.5f);
            const juce::Rectangle<float> ring (view.insertX - 5, y - 5, 9, 9);
            g.setColour (t.colour (C::panel));
            g.fillEllipse (ring);
            g.setColour (t.colour (C::sel));
            g.drawEllipse (ring.reduced (1), 2);
        }
    }
    int drawn = 0;
    /** The row whose plus is at a point of it; 0: none. */
    std::int64_t plusAt (const std::pair<int, juce::Rectangle<float>>& h, juce::Point<float> p)
    {
        const auto& row = rowOf (h.first);
        return partsOf (row, h.second).plus.contains (p) ? row.id.value : 0;
    }
    juce::PopupMenu newMenu()
    {
        juce::PopupMenu m;
        juce::Component::SafePointer<GroupsPanel> safe (&self);
        m.addItem ("New divider", [safe] { if (safe != nullptr) safe->create (std::nullopt, virt::NodeKind::group); });
        const auto info = chosen > 0 ? model.organisation().node (virt::NodeId { chosen }) : sv::Result<virt::NodeInfo> (sv::Error { "none", {} });
        if (info && virt::childAllowed (info->kind, virt::NodeKind::folder))
            m.addItem (juce::String::fromUTF8 (("New folder in \xE2\x80\x9C" + info->name + "\xE2\x80\x9D").c_str()), [safe, id = chosen] { if (safe != nullptr) safe->create (id, virt::NodeKind::folder); });
        return m;
    }
    void foldAll (bool closed)
    {
        std::vector<std::int64_t> tops;
        for (const auto& r : rows()) if (divider (r)) tops.push_back (r.id.value);
        for (auto id : tops) (void) model.organisation().setCollapsedRecursive (virt::NodeId { id }, closed);     // not an undo step (D-39)
        model.rebuildTree();
        self.repaint();
    }
    void moreMenu()
    {
        juce::PopupMenu m;
        juce::Component::SafePointer<GroupsPanel> safe (&self);
        const bool any = ! rows().empty();
        m.addItem ("Open all dividers and folders", any, false, [safe] { if (safe != nullptr) safe->impl->foldAll (false); });
        m.addItem ("Close all dividers and folders", any, false, [safe] { if (safe != nullptr) safe->impl->foldAll (true); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&self).withTargetScreenArea (self.localAreaToGlobal (moreButton())));
    }
};

GroupsPanel::GroupsPanel (AppModel& m) : impl (std::make_unique<Impl> (*this, m))
{
    setWantsKeyboardFocus (true);
    const auto& t = theme();
    auto& f = impl->find;
    f.setFont (t.font (F::body));
    f.setTextToShowWhenEmpty ("Find in Groups", t.colour (C::ink3));
    f.setTitle ("Find in Groups");
    f.setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
    f.setColour (juce::TextEditor::outlineColourId, t.colour (C::line));
    f.setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
    f.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
    f.setIndents (8, 0);
    f.setJustification (juce::Justification::centredLeft);
    f.onTextChange = [this] { impl->stale = true; impl->scroll = 0; impl->sync(); resized(); repaint(); };
    f.onEscapeKey = [this] { impl->find.setText ({}, true); grabKeyboardFocus(); };
    f.onReturnKey = [this]
    {
        // The first row that was found, chosen.
        const auto hits = virt::findRows (impl->rows(), impl->find.getText().trim().toStdString());
        if (! hits.empty()) { impl->choose (impl->rows()[hits.front()].id.value); grabKeyboardFocus(); impl->bringIntoView (impl->chosen); }
    };
    addAndMakeVisible (f);
    impl->bar.setAutoHide (false);
    impl->bar.setColour (juce::ScrollBar::thumbColourId, t.colour (C::scrollThumb));
    impl->bar.addListener (this);
    addChildComponent (impl->bar);
}

GroupsPanel::~GroupsPanel()
{
    stopTimer();
    if (impl->overlay != nullptr) if (auto* p = impl->overlay->getParentComponent()) p->removeChildComponent (impl->overlay.get());
}

std::int64_t GroupsPanel::chosen() const { return impl->chosen; }
void GroupsPanel::setChosen (std::int64_t node) { if (impl->chosen != node) { impl->chosen = node; repaint(); } }
void GroupsPanel::reveal (std::int64_t node)
{
    setOpen (true);
    if (impl->find.getText().isNotEmpty()) impl->find.setText ({}, true);
    impl->openWay (node);
    setChosen (node);
    impl->bringIntoView (node, 40);
}
void GroupsPanel::setOpen (bool o)
{
    impl->panelSprung = false;
    if (impl->open == o) return;
    impl->finishRename (true);
    impl->open = o;
    resized();
    repaint();
    if (onOpenChanged) onOpenChanged (o, true);
}
bool GroupsPanel::isOpen() const { return impl->open; }
int GroupsPanel::headingHeight() const { return 42; }
void GroupsPanel::springOpenForDrag()
{
    if (impl->open) return;
    impl->open = true;
    impl->panelSprung = true;
    const auto screen = localPointToGlobal (impl->at);
    resized();
    if (onOpenChanged) onOpenChanged (true, false);
    impl->at = getLocalPoint (nullptr, screen);                              // the panel grew upwards: the pointer is where it was
    repaint();
}
void GroupsPanel::dragEnded (bool droppedHere) { if (! droppedHere) { impl->endPreview(); impl->settle (0); } }
void GroupsPanel::refresh() { repaint(); }
void GroupsPanel::focusTree() { grabKeyboardFocus(); }
void GroupsPanel::paint (juce::Graphics& g) { StallScope s ("draw the Groups tree"); impl->paint (g); }

void GroupsPanel::resized()
{
    auto& f = impl->find;
    f.setVisible (impl->open);
    if (! impl->open) { impl->bar.setVisible (false); return; }
    const int found = impl->find.getText().trim().isEmpty() ? 0 : 92;
    f.setBounds (8, headingHeight() + 6, std::max (60, getWidth() - 16 - found), findHeight - 12);
    impl->updateBar();
    impl->placeRename();
}

void GroupsPanel::scrollBarMoved (juce::ScrollBar*, double y) { if ((float) y != impl->scroll) { impl->scroll = (float) y; impl->placeRename(); repaint(); } }
void GroupsPanel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { if (impl->open) { impl->sync(); impl->scrollTo (impl->scroll - w.deltaY * 220.0f); } }

void GroupsPanel::mouseMove (const juce::MouseEvent& e)
{
    const int button = impl->plusButton().contains (e.getPosition()) ? 1 : impl->moreButton().contains (e.getPosition()) ? 2 : 0;
    const auto h = impl->hit (e.position);
    const int row = h ? h->first : -1;
    const auto plus = h ? impl->plusAt (*h, e.position) : 0;
    if (row != impl->hover || button != impl->hoverButton || plus != impl->hoverPlus) { impl->hover = row; impl->hoverButton = button; impl->hoverPlus = plus; repaint(); }
}
void GroupsPanel::mouseExit (const juce::MouseEvent&) { if (impl->hover != -1 || impl->hoverButton != 0) { impl->hover = -1; impl->hoverButton = 0; impl->hoverPlus = 0; repaint(); } }

void GroupsPanel::mouseDown (const juce::MouseEvent& e)
{
    impl->pressed = impl->pressedPlus = 0;
    if (e.getNumberOfClicks() < 2) impl->madeByPlus = 0;
    grabKeyboardFocus();
    const auto h = impl->hit (e.position);
    if (! h) return;
    const auto id = impl->rowOf (h->first).id.value;
    if (e.mods.isPopupMenu())
    {
        auto* o = impl->owner();
        showNodeMenu (id, o != nullptr ? std::optional<juce::Point<int>> (o->getLocalPoint (this, e.getPosition())) : std::nullopt);
        return;
    }
    if (impl->plusAt (*h, e.position) != 0) { impl->pressedPlus = id; repaint(); return; }     // a button: it is not dragged
    impl->pressed = id;
}

void GroupsPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (impl->pressed == 0 || (! impl->dragging() && e.getDistanceFromDragStart() < 6)) return;
    impl->view.dragged = impl->pressed;
    impl->dragTo (Impl::What::node, e.position, e.mods.isAltDown());
}

void GroupsPanel::mouseUp (const juce::MouseEvent& e)
{
    const auto node = impl->pressed;
    impl->pressed = 0;
    if (const auto plus = std::exchange (impl->pressedPlus, 0); plus != 0)
    {
        repaint();
        const auto h = impl->hit (e.position);
        if (! h || impl->plusAt (*h, e.position) != plus) return;           // let go somewhere else: nothing
        // The second click of a double-click makes no second folder: the name is asked for again.
        if (e.getNumberOfClicks() > 1 && impl->madeByPlus != 0) { impl->fresh = std::exchange (impl->madeByPlus, 0); startRename (impl->fresh); return; }
        impl->madeByPlus = create (plus, virt::NodeKind::folder).value_or (0);
        return;
    }
    if (impl->dragging()) { impl->dragTo (Impl::What::node, e.position, e.mods.isAltDown()); impl->drop(); return; }
    if (e.mods.isPopupMenu() || e.mouseWasDraggedSinceMouseDown()) return;
    if (impl->plusButton().contains (e.getPosition())) { newMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (impl->plusButton()))); return; }
    if (impl->moreButton().contains (e.getPosition())) { impl->moreMenu(); return; }
    if (e.y < headingHeight()) { setOpen (! impl->open); return; }
    const auto h = impl->hit (e.position);
    if (! h || node == 0 || impl->rowOf (h->first).id.value != node) return;
    const auto row = impl->rowOf (h->first);                                 // a copy: what follows makes the rows again
    const float pad = impl->padOf (row);
    if (e.position.x >= h->second.getRight() - moreWidth - 2) { showNodeMenu (node); return; }
    if (row.hasChildren && e.position.x >= pad - 6 && e.position.x < pad + slot + 4) { impl->toggle (row); return; }
    if (e.getNumberOfClicks() == 2) { impl->toggle (row); return; }
    impl->choose (node);
}

bool GroupsPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && impl->dragging()) { impl->pressed = 0; impl->endPreview(); impl->settle (0); return true; }
    if (! impl->open) return false;
    impl->sync();
    auto& lines = impl->lines;
    const int now = impl->chosen > 0 ? impl->lineOf (impl->chosen) : -1;
    const auto mods = k.getModifiers();
    auto go = [&] (int line)
    {
        if (lines.empty()) return;
        const auto id = impl->rowOf (juce::jlimit (0, (int) lines.size() - 1, line)).id.value;
        if (id != impl->chosen) impl->choose (id);
        impl->bringIntoView (id);
    };
    const bool plain = ! mods.isAnyModifierKeyDown();
    const int page = std::max (1, impl->area().getHeight() / theme().px (S::treeRowHeight) - 2);
    if (plain && k.getKeyCode() == juce::KeyPress::downKey) { go (now + 1); return true; }
    if (plain && k.getKeyCode() == juce::KeyPress::upKey) { go (now < 0 ? 0 : now - 1); return true; }
    if (plain && k.getKeyCode() == juce::KeyPress::pageDownKey) { go (now + page); return true; }
    if (plain && k.getKeyCode() == juce::KeyPress::pageUpKey) { go (now - page); return true; }
    if (plain && k.getKeyCode() == juce::KeyPress::homeKey) { go (0); return true; }
    if (plain && k.getKeyCode() == juce::KeyPress::endKey) { go ((int) lines.size() - 1); return true; }
    if ((k.getKeyCode() == 'F' || k.getKeyCode() == 'f') && mods.isCommandDown() && ! mods.isShiftDown() && ! mods.isAltDown()) { impl->find.grabKeyboardFocus(); return true; }
    if (now < 0) return false;
    const auto row = impl->rowOf (now);
    const auto id = row.id.value;
    const bool openNow = impl->isOpenRow (row);
    if (plain && k.getKeyCode() == juce::KeyPress::rightKey) { if (row.hasChildren && ! openNow) impl->toggle (row); else if (row.hasChildren) go (now + 1); return true; }
    if (plain && k.getKeyCode() == juce::KeyPress::leftKey)
    {
        if (row.hasChildren && openNow) impl->toggle (row);
        else if (row.parent) go (impl->lineOf (row.parent->value));
        return true;
    }
    if (mods.isAltDown() && ! mods.isCommandDown())
    {
        if (k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey)
        {
            nudgeNode (impl->model, id, k.getKeyCode() == juce::KeyPress::upKey ? -1 : 1);
            impl->bringIntoView (id);
            return true;
        }
        if (k.getKeyCode() == juce::KeyPress::leftKey)                       // screen 02: everything inside closed
        {
            (void) impl->model.organisation().setCollapsedRecursive (virt::NodeId { id }, true);
            impl->model.rebuildTree();
            repaint();
            return true;
        }
    }
    if (k == juce::KeyPress::returnKey) { startRename (id); return true; }
    const bool letterN = k.getKeyCode() == 'N' || k.getKeyCode() == 'n', letterD = k.getKeyCode() == 'D' || k.getKeyCode() == 'd';
    if (letterN && mods.isCommandDown() && mods.isShiftDown()) { if (virt::childAllowed (row.kind, virt::NodeKind::folder)) create (id, virt::NodeKind::folder); return true; }
    if (letterD && mods.isCommandDown() && ! mods.isShiftDown())
    {
        impl->model.organise ("Could not duplicate it", [&]() -> sv::Result<void> { auto r = impl->model.organisation().duplicate (row.id); if (! r) return r.error(); return {}; });
        repaint();
        return true;
    }
    if (k.getKeyCode() == juce::KeyPress::deleteKey || k.getKeyCode() == juce::KeyPress::backspaceKey)
    {
        for (const auto& item : nodeMenuItems (impl->model, id, impl->nodeView()))    // the same question as in the menu
            if (item.kind == OrgMenu::Item::Kind::action && item.text.startsWith ("Delete ") && item.action) { item.action(); break; }
        return true;
    }
    return false;
}

juce::String GroupsPanel::getTooltip()
{
    return tipAt (getMouseXYRelative());
}

juce::String GroupsPanel::tipAt (juce::Point<int> p)
{
    if (impl->plusButton().contains (p)) return "New divider or folder";
    if (impl->moreButton().contains (p)) return "Open or close all";
    const auto h = impl->hit (p.toFloat());
    if (! h) return {};
    if (impl->plusAt (*h, p.toFloat()) != 0)
        return "New folder in " + juce::String::fromUTF8 (("\xE2\x80\x9C" + impl->rowOf (h->first).name + "\xE2\x80\x9D").c_str())
             + (impl->rowOf (h->first).id.value == impl->chosen ? juce::String::fromUTF8 (" (\xE2\x87\xA7\xE2\x8C\x98N)") : juce::String());
    if (p.x >= h->second.getRight() - moreWidth - 2) return "More for " + juce::String::fromUTF8 (("\xE2\x80\x9C" + impl->rowOf (h->first).name + "\xE2\x80\x9D").c_str());
    juce::StringArray path;
    std::optional<virt::NodeId> up = impl->rowOf (h->first).id;
    const auto& all = impl->rows();
    for (std::size_t i = (std::size_t) impl->lines[(std::size_t) h->first].index + 1; up && i-- > 0;)
        if (all[i].id == *up) { path.insert (0, juce::String::fromUTF8 (all[i].name.c_str())); up = all[i].parent; }
    return path.joinIntoString (juce::String::fromUTF8 (" \xE2\x80\xBA "));
}

void GroupsPanel::timerCallback() { impl->tick(); }

// ---- drops from outside the tree ------------------------------------------------------------------------------------
bool GroupsPanel::isInterestedInFileDrag (const juce::StringArray&) { return true; }
void GroupsPanel::fileDragMove (const juce::StringArray& files, int x, int y)
{
    if (! impl->dragging() || files != impl->files)
    {
        impl->files = files;
        impl->items = {};
        for (const auto& f : files) if (const auto id = impl->model.sampleIdForPath (utf8ToPath (f.toStdString()))) impl->items.refs.push_back ({ virt::ItemRef::Kind::sample, *id });
        impl->items.firstName = files.isEmpty() ? juce::String() : juce::File (files[0]).getFileNameWithoutExtension();
    }
    const bool picture = files.size() == 1 && files[0].endsWithIgnoreCase (".png");
    impl->dragTo (picture ? Impl::What::picture : Impl::What::files, { (float) x, (float) y }, false);
}
void GroupsPanel::fileDragExit (const juce::StringArray&) { impl->left(); }
void GroupsPanel::filesDropped (const juce::StringArray& files, int x, int y) { fileDragMove (files, x, y); impl->drop(); }

bool GroupsPanel::isInterestedInDragSource (const SourceDetails& d) { return isEditorTile (d.description) || DraggedItems::fromVar (d.description).has_value(); }
void GroupsPanel::itemDragMove (const SourceDetails& d)
{
    const auto p = d.localPosition.toFloat();
    if (isEditorTile (d.description)) { impl->tile = d.description; impl->dragTo (Impl::What::tile, p, false); return; }
    auto items = DraggedItems::fromVar (d.description);
    if (! items) return;
    impl->items = std::move (*items);
    impl->dragTo (Impl::What::items, p, juce::ModifierKeys::currentModifiers.isAltDown());
}
void GroupsPanel::itemDragExit (const SourceDetails&) { impl->left(); }
void GroupsPanel::itemDropped (const SourceDetails& d) { itemDragMove (d); impl->drop(); }

// ---- rows by node ----------------------------------------------------------------------------------------------------
juce::Rectangle<int> GroupsPanel::rowBounds (std::int64_t node)
{
    impl->sync();
    const int i = impl->open ? impl->lineOf (node) : -1;
    if (i < 0) return {};
    if (const auto s = impl->stuck(); s && s->first == i)
        return juce::Rectangle<float> (0, (float) impl->area().getY() + s->second, (float) impl->area().getWidth(), impl->lines[(std::size_t) i].h).toNearestInt();
    const auto r = impl->boundsOf (i).toNearestInt();
    return impl->area().contains (r.getCentre()) ? r : juce::Rectangle<int>();
}
bool GroupsPanel::scrollToRow (std::int64_t node) { return impl->open && impl->bringIntoView (node); }
juce::Point<int> GroupsPanel::chevronOf (std::int64_t node)
{
    const auto r = rowBounds (node);
    const int i = impl->lineOf (node);
    return i < 0 ? juce::Point<int>() : juce::Point<int> ((int) (impl->padOf (impl->rowOf (i)) + slot / 2), r.getCentreY());
}
juce::Point<int> GroupsPanel::plusOf (std::int64_t node)
{
    const auto r = rowBounds (node);
    const int i = impl->lineOf (node);
    if (i < 0 || r.isEmpty()) return {};
    const auto plus = impl->partsOf (impl->rowOf (i), r.toFloat()).plus;
    return plus.isEmpty() ? juce::Point<int>() : plus.getCentre().roundToInt();
}
bool GroupsPanel::partsApart()
{
    impl->sync();
    for (int i = 0; i < (int) impl->lines.size(); ++i)
    {
        const auto r = impl->boundsOf (i);
        const auto p = impl->partsOf (impl->rowOf (i), r);
        const auto cf = theme().font (F::secondary);
        const float dotsLeft = p.dots.getCentreX() - 7.7f;                   // the first of the three dots
        const bool ok = p.name.getWidth() >= 24 && p.name.getRight() <= p.count.getX() && p.count.getWidth() >= (p.countText.isEmpty() ? 0.0f : textWidth (cf, p.countText)) && p.count.getRight() + 3 <= (p.plus.isEmpty() ? dotsLeft : p.plus.getX())
                        && p.plus.isEmpty() == ! Impl::holdsFolders (impl->rowOf (i)) && (p.plus.isEmpty() || (p.name.getRight() < p.plus.getX() && p.plus.getRight() <= dotsLeft && p.plus.getWidth() >= 20))
                        && p.dots.getRight() <= r.getRight() && p.icon.getRight() < p.name.getX();
        if (! ok) return false;
    }
    return true;
}
int GroupsPanel::rowCount() { impl->sync(); return (int) impl->lines.size(); }
juce::PopupMenu GroupsPanel::newMenu() { return impl->newMenu(); }
juce::String GroupsPanel::foundText() { impl->sync(); return impl->found; }
juce::String GroupsPanel::dropText() const { return impl->dragging() ? impl->view.tipTitle : juce::String(); }
juce::TextEditor* GroupsPanel::renameField() const { return impl->rename.get(); }
juce::TextEditor& GroupsPanel::findField() { return impl->find; }
juce::ScrollBar& GroupsPanel::scrollBar() { return impl->bar; }
juce::Rectangle<int> GroupsPanel::treeArea() const { return impl->area(); }

OrgMenu* GroupsPanel::showNodeMenu (std::int64_t node, std::optional<juce::Point<int>> at)
{
    auto* o = impl->owner();
    if (o == nullptr) return nullptr;
    auto items = nodeMenuItems (impl->model, node, impl->nodeView());
    if (items.empty()) return nullptr;
    impl->menuNode = node;
    repaint();
    const auto row = rowBounds (node);
    auto* menu = OrgMenu::show (*o, std::move (items), at ? *at : o->getLocalPoint (this, juce::Point<int> (getWidth() - 56, row.getBottom() + 1)));
    menu->onDismiss = [safe = juce::Component::SafePointer<GroupsPanel> (this)] { if (safe != nullptr) { safe->impl->menuNode = 0; safe->repaint(); } };
    return menu;
}

ColourIconPopover* GroupsPanel::showColourIcon (std::int64_t node)
{
    auto* o = impl->owner();
    if (o == nullptr) return nullptr;
    auto row = rowBounds (node);
    if (row.isEmpty()) row = { 0, headingHeight(), getWidth(), 28 };
    return ColourIconPopover::show (*o, impl->model, node, o->getLocalArea (this, row));
}

void GroupsPanel::startRename (std::int64_t node)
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

std::optional<std::int64_t> GroupsPanel::create (std::optional<std::int64_t> parent, virt::NodeKind kind)
{
    const auto made = impl->model.createNode (parent, kind);
    if (! made) return made;
    if (! impl->open) setOpen (true);
    if (impl->find.getText().isNotEmpty()) impl->find.setText ({}, true);
    impl->openWay (*made);
    impl->choose (*made);
    impl->bringIntoView (*made, 8);
    impl->finishRename (true);                                              // of another one still being named
    impl->fresh = *made;
    startRename (*made);
    return made;
}

} // namespace sv::gui
