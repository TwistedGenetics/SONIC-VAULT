#include "ListPath.h"
#include "StallMonitor.h"
#include "Theme.h"
#include "Widgets.h"
#include "sv/db/Database.h"
#include "sv/virtual/Organiser.h"
#include <algorithm>

namespace sv::gui {

namespace {
juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

Source sourceOf (const virt::NodeInfo& n)
{
    Source s;
    s.kind = n.kind == virt::NodeKind::smartFolder ? SourceKind::smart : SourceKind::collection;
    s.nodeId = n.id.value;
    s.label = n.name;
    return s;
}
const char* iconOf (virt::NodeKind k)
{
    switch (k)
    {
        case virt::NodeKind::collection:  return "ui.collection";
        case virt::NodeKind::smartFolder: return "ui.smart";
        case virt::NodeKind::packProject: return "ui.pack-project";
        default:                          return "ui.folder";
    }
}
} // namespace

Source sourceOfNode (AppModel& model, std::int64_t node)
{
    Source s;
    s.kind = SourceKind::collection;                       // nothing chosen, or a node that is gone: no samples
    const auto n = node > 0 ? model.organisation().node (virt::NodeId { node }) : sv::Result<virt::NodeInfo> (sv::Error { "not_found", "" });
    if (! n) return s;
    s = sourceOf (*n);
    if (s.kind == SourceKind::smart)                       // as Sidebar::organisationClick
        if (const auto q = model.organisation().smartQuery (n->id); q) s.smartText = q->text;
    return s;
}

static const char* const nothingChosen = "Choose a folder in Groups to see its samples here.";

ListPath::ListPath (AppModel& m, ListId l) : model (m), which (l) {}

void ListPath::updateFromModel (bool always)
{
    const AppModel::ListScope here (model, which);
    if (! always && shown && *shown == model.source()) return;
    read();
    place();
    repaint();
}

void ListPath::read()
{
    StallScope scope ("read the path of a list");
    const auto src = model.source();
    shown = src;
    steps.clear();
    inside.clear();
    if (which == ListId::groups)
    {
        auto& org = model.organisation();
        std::vector<Step> up;
        for (std::optional<virt::NodeId> id = virt::NodeId { src.nodeId }; id && id->value > 0 && up.size() < 300;)
        {
            const auto n = org.node (*id);
            if (! n) { up.clear(); break; }                 // it is gone: nothing is chosen
            up.push_back ({ utf8 (n->name), sourceOf (*n), iconOf (n->kind) });
            id = n->parent;
        }
        steps.assign (up.rbegin(), up.rend());
        if (steps.empty()) return;
        if (const auto kids = org.children (virt::NodeId { src.nodeId }))
            for (const auto k : *kids)
                if (const auto n = org.node (k)) inside.push_back ({ utf8 (n->name), sourceOf (*n), iconOf (n->kind) });
        return;
    }
    steps.push_back ({ "All samples", Source(), "ui.libraries" });
    if (src.kind == SourceKind::all)
    {
        for (const auto& l : model.libraries())
        {
            if (! l.enabled) continue;
            Source s;
            s.kind = SourceKind::folder; s.libraryId = l.id; s.label = l.name;
            inside.push_back ({ utf8 (l.name), s, "ui.libraries" });
        }
        return;
    }
    if (src.kind != SourceKind::folder) { steps.push_back ({ utf8 (src.label), src, {} }); return; }
    std::string library = src.label;
    { auto st = model.database().prepare ("SELECT name FROM libraries WHERE id = ?1"); st.bind (1, src.libraryId); if (st.step()) library = st.text (0); }
    Source s;
    s.kind = SourceKind::folder; s.libraryId = src.libraryId; s.label = library;
    steps.push_back ({ utf8 (library), s, "ui.libraries" });
    for (std::size_t from = 0; from < src.relPath.size();)
    {
        const auto slash = std::min (src.relPath.find ('/', from), src.relPath.size());
        s.relPath = src.relPath.substr (0, slash);
        s.label = src.relPath.substr (from, slash - from);
        steps.push_back ({ utf8 (s.label), s, "ui.folder" });
        from = slash + 1;
    }
    auto st = model.database().prepare ("SELECT f.name, f.rel_path FROM folders f JOIN folders p ON p.id = f.parent_id"
                                        " WHERE p.library_id = ?1 AND p.rel_path = ?2 ORDER BY f.name COLLATE NOCASE");
    st.bind (1, src.libraryId).bind (2, src.relPath);
    while (st.step())
    {
        s.label = st.text (0); s.relPath = st.text (1);
        inside.push_back ({ utf8 (s.label), s, "ui.folder" });
    }
}

bool ListPath::goUp()
{
    updateFromModel();
    if (steps.size() < 2 || ! onGo) return false;
    const auto to = steps[steps.size() - 2].to;
    onGo (to);
    return true;
}

void ListPath::setCompact (bool on)
{
    if (compact == on) return;
    compact = on;
    place();
    repaint();
}

float ListPath::compactWidth() const
{
    const auto& t = theme();
    const auto f = t.font (F::body, Weight::semibold);
    float w = t.size (S::browserPadding) + 32;
    if (steps.empty()) return w + textWidth (f, nothingChosen) + 12;
    for (const auto& s : steps) w += textWidth (f, s.text) + 20;
    return w + (inside.empty() ? 0.0f : 14.0f);
}

void ListPath::place()
{
    const auto& t = theme();
    if (compact)
    {
        stepBoxes.assign (steps.size(), {});
        folderBoxes.assign (inside.size(), {});
        moreBox = {};
        hidden = 0;
        const float h = 28, y = ((float) getHeight() - h) / 2;
        float x = t.size (S::browserPadding);
        upBox = { x, y, 28, h };
        x += 32;
        const auto f = t.font (F::body, Weight::semibold);
        for (std::size_t i = 0; i < steps.size(); ++i)
        {
            const float w = textWidth (f, steps[i].text) + 20 + (i + 1 == steps.size() && ! inside.empty() ? 14.0f : 0.0f);
            stepBoxes[i] = { x, y, w, h };
            x += w;
        }
        return;
    }
    stepBoxes.assign (steps.size(), {});
    folderBoxes.assign (inside.size(), {});
    moreBox = {};
    hidden = 0;
    const float h = 28, y = ((float) getHeight() - h) / 2, right = (float) getWidth() - t.size (S::browserPadding);
    float x = t.size (S::browserPadding);
    upBox = { x, y, 28, h };
    x += 36;
    const auto f = t.font (F::body, Weight::semibold);
    const float roomForPath = inside.empty() ? right - x : (right - x) * 0.55f;
    // The last parts of a long path are the ones that say where one is: parts are left out from the front.
    float used = 0;
    std::size_t first = steps.size();
    while (first > 0)
    {
        const float w = textWidth (f, steps[first - 1].text) + 20;
        if (used + w > roomForPath && first < steps.size()) break;
        used += std::min (w, roomForPath);
        --first;
    }
    for (std::size_t i = first; i < steps.size(); ++i)
    {
        const float w = std::min (textWidth (f, steps[i].text) + 20, roomForPath);
        stepBoxes[i] = { x, y, w, h };
        x += w;
    }
    x += 12;
    const auto bf = t.font (F::secondary, Weight::semibold);
    constexpr float moreWidth = 70;
    for (std::size_t i = 0; i < inside.size(); ++i)
    {
        const float w = std::min (textWidth (bf, inside[i].text), 180.0f) + 42;
        const bool last = i + 1 == inside.size();
        if (x + w + (last ? 0.0f : moreWidth + 6) > right)
        {
            hidden = (int) (inside.size() - i);
            if (x + moreWidth <= right) moreBox = { x, y, moreWidth, h };
            break;
        }
        folderBoxes[i] = { x, y, w, h };
        x += w + 6;
    }
}

const ListPath::Step* ListPath::at (juce::Point<float> p) const
{
    for (std::size_t i = 0; i < stepBoxes.size(); ++i) if (stepBoxes[i].contains (p)) return &steps[i];
    for (std::size_t i = 0; i < folderBoxes.size(); ++i) if (folderBoxes[i].contains (p)) return &inside[i];
    return nullptr;
}

void ListPath::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::base));
    const bool canGoUp = steps.size() > 1;
    if (canGoUp && upBox.contains (mouse)) { g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (upBox, 6); }
    juce::Path arrow;
    const auto c = upBox.getCentre();
    arrow.startNewSubPath (c.x - 5, c.y); arrow.lineTo (c.x, c.y - 5); arrow.lineTo (c.x + 5, c.y);
    arrow.startNewSubPath (c.x, c.y - 5); arrow.lineTo (c.x, c.y + 6);
    g.setColour (t.colour (canGoUp ? C::ink : C::ink3));
    g.strokePath (arrow, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (steps.empty())
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::body));
        g.drawText (nothingChosen, getLocalBounds().toFloat().withTrimmedLeft (upBox.getRight() + 8), juce::Justification::centredLeft, true);
        return;
    }
    const auto f = t.font (F::body, Weight::semibold);
    bool cut = false;
    for (std::size_t i = 0; i < steps.size(); ++i)
    {
        if (stepBoxes[i].isEmpty()) { cut = true; continue; }
        const bool here = i + 1 == steps.size();
        g.setFont (f);
        g.setColour (t.colour (here || stepBoxes[i].contains (mouse) ? C::ink : C::ink2));
        g.drawText (steps[i].text, stepBoxes[i].withTrimmedRight (16), juce::Justification::centredLeft, true);
        if (cut) { cut = false; g.setColour (t.colour (C::ink3)); g.drawText (juce::String::fromUTF8 ("\xE2\x80\xA6"), stepBoxes[i].withX (stepBoxes[i].getX() - 12).withWidth (12), juce::Justification::centredLeft); }
        if (here && compact && ! inside.empty())
        {
            juce::Path down;
            const float x = stepBoxes[i].getRight() - 12, y = stepBoxes[i].getCentreY();
            down.startNewSubPath (x - 4, y - 2); down.lineTo (x, y + 2); down.lineTo (x + 4, y - 2);
            g.strokePath (down, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        if (! here) { g.setColour (t.colour (C::ink3)); g.drawText ("/", stepBoxes[i].withLeft (stepBoxes[i].getRight() - 12), juce::Justification::centredLeft); }
    }
    const auto bf = t.font (F::secondary, Weight::semibold);
    auto button = [&] (juce::Rectangle<float> r, const juce::String& text, const std::string& icon)
    {
        g.setColour (t.colour (r.contains (mouse) ? C::raised : C::panel)); g.fillRoundedRectangle (r, 6);
        g.setColour (t.colour (C::line)); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
        auto in = r.reduced (9, 0);
        if (! icon.empty()) { t.drawIcon (g, icon, in.removeFromLeft (15).withSizeKeepingCentre (15, 15), t.colour (which == ListId::library ? C::sky : C::ink2)); in.removeFromLeft (7); }
        g.setColour (t.colour (C::ink)); g.setFont (bf);
        g.drawText (text, in, juce::Justification::centredLeft, true);
    };
    for (std::size_t i = 0; i < inside.size(); ++i) if (! folderBoxes[i].isEmpty()) button (folderBoxes[i], inside[i].text, inside[i].icon);
    if (! moreBox.isEmpty()) button (moreBox, "+" + juce::String (hidden) + " more", {});
}

void ListPath::mouseMove (const juce::MouseEvent& e) { mouse = e.position; repaint(); }
void ListPath::mouseExit (const juce::MouseEvent&) { mouse = { -1, -1 }; repaint(); }

void ListPath::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! getLocalBounds().toFloat().contains (e.position)) return;
    if (upBox.contains (e.position)) { goUp(); return; }
    if (compact && ! inside.empty() && ! stepBoxes.empty() && stepBoxes.back().contains (e.position)) { showFolders (stepBoxes.back(), 0); return; }
    if (moreBox.contains (e.position)) { showFolders (moreBox, inside.size() - (std::size_t) hidden); return; }
    if (const auto* s = at (e.position); s && onGo)
    {
        const auto to = s->to;                              // going there makes the steps again
        onGo (to);
    }
}

void ListPath::showFolders (juce::Rectangle<float> under, std::size_t first)
{
    juce::PopupMenu m;
    std::vector<Source> to;
    for (std::size_t i = first; i < inside.size(); ++i) { to.push_back (inside[i].to); m.addItem ((int) to.size(), inside[i].text); }
    juce::Component::SafePointer<ListPath> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (under.toNearestInt())), [safe, to] (int r)
    {
        if (safe != nullptr && r > 0 && safe->onGo) safe->onGo (to[(std::size_t) (r - 1)]);
    });
}

juce::String ListPath::getTooltip()
{
    const auto p = getMouseXYRelative().toFloat();
    if (upBox.contains (p)) return steps.size() > 1 ? juce::String ("Up to ") + steps[steps.size() - 2].text : juce::String();
    if (const auto* s = at (p)) return s->text;
    return {};
}

} // namespace sv::gui
