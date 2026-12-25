#include "SaveAndAddSection.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace sv::editor::gui {

namespace {
juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

void styleField (juce::TextEditor& t, float px)
{
    const auto& C = Theme::colours();
    t.setFont (Theme::font (px, Weight::semibold));
    t.setIndents (10, 0);
    t.setJustification (juce::Justification::centredLeft);
    t.setColour (juce::TextEditor::backgroundColourId, C.well);
    t.setColour (juce::TextEditor::outlineColourId, C.line);
    t.setColour (juce::TextEditor::focusedOutlineColourId, C.sel);
    t.setColour (juce::TextEditor::textColourId, C.ink);
    t.setColour (juce::CaretComponent::caretColourId, C.sel);
    t.setColour (juce::TextEditor::highlightColourId, C.sel.withAlpha (0.4f));
}

void line (juce::Graphics& g, const std::string& s, juce::Rectangle<float> r, float px, Weight w, juce::Colour c)
{
    g.setColour (c);
    g.setFont (Theme::font (px, w));
    g.drawText (u8 (s), r, juce::Justification::centredLeft, true);     // an ellipsis where it does not fit
}

/** The end of a path is what tells one folder from another: what does not fit is left out at the front. */
std::string shortened (const std::string& path, float px, Weight w, float width)
{
    std::string s = path;
    while (measureText (s, px, w) > width)
    {
        const auto at = s.find ("\u203a", s.rfind ("\u2026", 0) == 0 ? 7 : 0);      // after the "… › " that is there already
        if (at == std::string::npos) break;
        s = "\u2026 \u203a" + s.substr (at + 3);
    }
    return s;
}
} // namespace

void drawFolderOutline (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    const auto b = r.withSizeKeepingCentre (18.f, 14.f);
    juce::Path p;
    p.startNewSubPath (b.getX(), b.getBottom());
    p.lineTo (b.getX(), b.getY());
    p.lineTo (b.getX() + 6, b.getY());
    p.lineTo (b.getX() + 8.5f, b.getY() + 3);
    p.lineTo (b.getRight(), b.getY() + 3);
    p.lineTo (b.getRight(), b.getBottom());
    p.closeSubPath();
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
}

// ------------------------------------------------------------------------------------------------ the section
SaveAndAddSection::Field::Field()
{
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

bool SaveAndAddSection::Field::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress (juce::KeyPress::returnKey) && k != juce::KeyPress (juce::KeyPress::downKey)) return false;
    if (onClick) onClick();
    return true;
}

SaveAndAddSection::SaveAndAddSection (WavTile& t) : tile (t)
{
    styleField (nameField, 16);
    nameField.setTitle ("Name of the new edited sample");
    nameField.onTextChange = [this] { if (onName) onName (name()); };
    nameField.onReturnKey = [this] { if (save.isAvailable() && onSave) onSave(); };
    nameField.onEscapeKey = [this] { if (auto* p = getParentComponent()) p->grabKeyboardFocus(); };
    field.setTitle ("Add to");
    field.onClick = [this] { if (onChoose) onChoose(); };
    field.draw = [this] (juce::Graphics& g) { paintField (g); };
    save.onClick = [this] { if (onSave) onSave(); };
    clear.onClick = [this] { if (onClear) onClear(); };
    clear.setTooltip ("Clear the destination: the edit is then saved without a folder.");
    show.onClick = [this] { if (onShow) onShow(); };
    undo.onClick = [this] { if (onUndo) onUndo(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &nameField, &field, &save, &clear, &show, &undo, &tile }) addAndMakeVisible (c);
    setInterceptsMouseClicks (false, true);
    setState ({});
}

void SaveAndAddSection::setName (const std::string& n) { if (name() != n) nameField.setText (u8 (n), false); }

void SaveAndAddSection::setState (State s)
{
    shown = std::move (s);
    save.setText (shown.place ? "Save & Add" : "Save as new sample");
    save.setUnavailable (shown.unavailable);
    clear.setVisible (shown.place.has_value());
    show.setVisible (shown.done && shown.done->show);
    undo.setVisible (shown.done && shown.done->undo);
    field.setTooltip (shown.place ? u8 (shown.place->path.empty() ? shown.place->name : shown.place->path + " \u203a " + shown.place->name) : juce::String());
    resized();
    repaint();
}

juce::Rectangle<float> SaveAndAddSection::noteArea() const
{
    return { 14.f, 222.f, (float) getWidth() - 28, (float) tile.getY() - 222.f - 8 };
}

void SaveAndAddSection::resized()
{
    const int w = getWidth() - 28;
    nameField.setBounds (14, 62, w, 34);
    const int cw = clear.preferredWidth();
    clear.setBounds (14 + w - cw, 100, cw, 24);
    field.setBounds (14, 126, w, 50);
    save.setBounds (14, 182, w, 36);
    tile.setBounds (14, juce::jmax (300, getHeight() - 12 - 68), w, 68);
    const auto n = noteArea().toNearestInt();
    int x = n.getX();
    for (auto* b : { &show, &undo })
        if (b->isVisible())
        {
            b->setBounds (x, n.getBottom() - 30, b->preferredWidth(), 30);
            x += b->preferredWidth() + 8;
        }
}

void SaveAndAddSection::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const float w = (float) getWidth() - 28;
    drawText (g, "Name", { 14, 42, w, 18 }, 14, Weight::semibold, C.ink2);
    drawText (g, "Add to", { 14, 104, w, 18 }, 14, Weight::semibold, C.ink2);
    auto n = noteArea();
    if (shown.done)
    {
        const auto& d = *shown.done;
        const auto text = n.withTrimmedBottom (d.show || d.undo ? 34.f : 0.f);
        g.setColour (d.error ? C.warnBg : C.chipCategoryBg);
        g.fillRoundedRectangle (text, 7.f);
        g.setColour (d.error ? C.warnInk : C.chipCategoryInk);
        g.setFont (Theme::font (14.f, Weight::semibold));
        g.drawFittedText (u8 (d.text), text.reduced (9, 2).toNearestInt(), juce::Justification::centredLeft, juce::jmax (1, (int) (text.getHeight() / 18)), 1.0f);
        return;
    }
    const auto& t = shown.unavailable.empty() ? shown.note : shown.unavailable;
    g.setColour (C.ink2);
    g.setFont (Theme::font (14.f));
    g.drawFittedText (u8 (t), n.toNearestInt(), juce::Justification::topLeft, juce::jmax (1, (int) (n.getHeight() / 18)), 1.0f);
}

void SaveAndAddSection::paintField (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = field.getLocalBounds().toFloat();
    g.setColour (C.well);
    g.fillRoundedRectangle (r, 7.f);
    g.setColour (field.hasKeyboardFocus (false) ? C.sel : C.line);
    g.drawRoundedRectangle (r.reduced (0.5f), 7.f, field.hasKeyboardFocus (false) ? 2.f : 1.f);
    const juce::Rectangle<float> icon (10, r.getCentreY() - 12, 24, 24);
    if (shown.place && shown.place->icon) shown.place->icon (g, icon.reduced (2));
    else drawFolderOutline (g, icon, shown.place ? C.sel : C.ink2);
    const float x = 42, tw = r.getWidth() - x - 26;
    const std::string name = shown.place ? shown.place->name : "Choose a folder", in = shown.place && shown.place->isNew ? shown.place->path.empty() ? "New folder" : "New folder in " : "";
    const std::string path = shown.place ? in + shortened (shown.place->path, 14, Weight::regular, tw - measureText (in, 14, Weight::regular)) : "Or leave it empty";      // in full in the tooltip
    if (path.empty()) line (g, name, { x, 0, tw, r.getHeight() }, 16, Weight::bold, C.ink);
    else
    {
        line (g, name, { x, 6, tw, 20 }, 16, Weight::bold, C.ink);
        line (g, path, { x, 26, tw, 18 }, 14, Weight::regular, C.ink2);
    }
    juce::Path chev;
    chev.startNewSubPath (r.getRight() - 21, r.getCentreY() - 3); chev.lineTo (r.getRight() - 15.5f, r.getCentreY() + 3); chev.lineTo (r.getRight() - 10, r.getCentreY() - 3);
    g.setColour (C.ink2);
    g.strokePath (chev, juce::PathStrokeType (2.f));
}

// ------------------------------------------------------------------------------------------------ the chooser of a place
namespace {
constexpr float rowPad = 8.0f, rowStep = 18.0f, chevronWidth = 16.0f;      // the step and the order of the parts are those of Groups

void chevron (juce::Graphics& g, juce::Rectangle<float> r, bool open)
{
    const auto c = r.getCentre();
    juce::Path p;
    if (open) { p.startNewSubPath (c.x - 4, c.y - 2); p.lineTo (c.x, c.y + 2.5f); p.lineTo (c.x + 4, c.y - 2); }
    else { p.startNewSubPath (c.x - 2, c.y - 4); p.lineTo (c.x + 2.5f, c.y); p.lineTo (c.x - 2, c.y + 4); }
    g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
void plus (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.fillRect (r.withSizeKeepingCentre (14.f, 2.f));
    g.fillRect (r.withSizeKeepingCentre (2.f, 14.f));
}
} // namespace

DestinationPicker::DestinationPicker()
{
    keys.owner = this;
    outside.owner = this;
    juce::Desktop::getInstance().addGlobalMouseListener (&outside);
    styleField (search, 16);
    search.setTitle ("Search folders, collections and packs");
    search.addKeyListener (&keys);
    search.onTextChange = [this] { typed(); };
    for (auto* f : { &folderName, &dividerName })
    {
        styleField (*f, 16);
        f->addKeyListener (&keys);
        f->onTextChange = [this] { problem.clear(); checkNames(); repaint(); };
    }
    folderName.setTitle ("Folder name");
    dividerName.setTitle ("Divider name");
    create.onClick = [this] { finishName(); };
    cancel.onClick = [this] { back(); };
    select.onClick = [this] { accept(); };
    leave.onClick = [this] { close(); };
    addAndMakeVisible (search);
    addAndMakeVisible (select);
    addAndMakeVisible (leave);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &folderName, &dividerName, &create, &cancel, &bar }) addChildComponent (c);
    bar.setAutoHide (false);
    bar.addListener (this);
    bar.setColour (juce::ScrollBar::thumbColourId, Theme::colours().ink3.withAlpha (0.6f));
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);        // it stays in the search field: what is typed after a click is searched for
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
}

DestinationPicker::~DestinationPicker() { juce::Desktop::getInstance().removeGlobalMouseListener (&outside); }

void DestinationPicker::visibilityChanged()
{
    auto* window = getParentComponent();
    if (window != nullptr && shade.getParentComponent() != window) window->addChildComponent (shade);
    if (window != nullptr) shade.setBounds (window->getLocalBounds());
    shade.setVisible (isVisible());
    if (isVisible() && window != nullptr) shade.toBehind (this);
}

void DestinationPicker::parentSizeChanged() { if (auto* window = getParentComponent(); window != nullptr && shade.getParentComponent() == window) shade.setBounds (window->getLocalBounds()); }

std::optional<juce::Rectangle<int>> DestinationPicker::displayForSelfTest;

void DestinationPicker::openBelow (juce::Rectangle<int> field)
{
    if (auto* window = getParentComponent())
    {
        auto room = window->getLocalBounds().reduced (12);
        const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (window->getScreenBounds());
        if (const auto display = displayForSelfTest ? displayForSelfTest : d != nullptr ? std::optional (d->userBounds.toNearestInt()) : std::nullopt)
            if (const auto seen = room.getIntersection (window->getLocalArea (nullptr, *display).reduced (6)); seen.getWidth() >= 380 && seen.getHeight() >= 400) room = seen;
        setBounds (juce::Rectangle<int> (field.getX(), field.getBottom() + 4, juce::jmin (preferredWidth, room.getWidth()), juce::jmin (preferredHeight, room.getHeight())).constrainedWithin (room));
    }
    open();
}

void DestinationPicker::open()
{
    asking.reset();
    search.setText ({}, false);
    opened = sectionsOpened();                      // the folders as Groups has them; the sections closed, or as the person left them
    chosen = before = {};
    wasSearching = picked = false;
    planNames.clear();
    planParent = 0;
    hot = -1;
    scroll = 0;
    over = pressed = { -1, Part::none };
    const auto now = current ? current() : Choice();
    if (! now.names.empty()) { planParent = now.parent; planNames = now.names; chosen.planned = (int) planNames.size(); }
    else chosen.node = now.node;
    read();
    int at = -1;
    if (! now.none()) for (int i = 0; i < (int) all.size() && at < 0; ++i) if (isChosen (all[(std::size_t) i])) at = i;
    chosen = {};
    if (at >= 0) { mark (all[(std::size_t) at]); reveal (at); }
    picked = false;
    resized();
    setVisible (true);
    toFront (false);
    if (shade.isVisible()) { shade.toFront (false); shade.toBehind (this); }
    if (at >= 0) scrollTo (hot);
    search.grabKeyboardFocus();
}

void DestinationPicker::askIn (std::int64_t node)
{
    open();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& r = all[(std::size_t) i];
        if (r.kind != Row::Kind::place || r.node != node || ! r.canAdd) continue;
        Asking a;
        a.atOnce = true;
        a.parent = node;
        a.where = r.path;
        ask (std::move (a), {});
        return;
    }
}

// ---- the rows --------------------------------------------------------------------------------------------------------------
void DestinationPicker::typed()
{
    const bool now = searching();
    if (now && ! wasSearching) { before = chosen; picked = false; }
    read();
    if (now)
    {
        // the best of what was found is where Return goes; what is chosen already stays so when nothing can be
        int best = -1;
        for (int i = 0; i < (int) list.size(); ++i)
            if (holds (list[(std::size_t) i]) && list[(std::size_t) i].match > (best < 0 ? 0 : list[(std::size_t) best].match)) best = i;
        chosen = before;
        hot = best;
        if (best >= 0) mark (list[(std::size_t) best]);
        else for (int i = 0; i < (int) list.size() && hot < 0; ++i) if (selectable (list[(std::size_t) i])) hot = i;
        picked = false;
        scroll = 0;
    }
    else if (wasSearching)
    {
        if (! picked) chosen = before;                                       // only looked for
        hot = -1;
        scroll = 0;
        for (int i = 0; i < (int) all.size(); ++i) if (isChosen (all[(std::size_t) i])) { reveal (i); break; }
    }
    wasSearching = now;
    resized();
    scrollTo (hot);
    repaint();
}

void DestinationPicker::read()
{
    readFor = search.getText();
    all = rowsFor ? rowsFor (readFor.trim().toStdString()) : std::vector<Row>();
    if (! searching()) insertPlanned();
    for (std::size_t i = 0; i < all.size(); ++i)
        all[i].hasChildren = (all[i].kind == Row::Kind::place && all[i].depth > 0) && i + 1 < all.size() && all[i + 1].depth > all[i].depth;
    show();
}

void DestinationPicker::insertPlanned()
{
    if (planNames.empty()) return;
    const auto put = [&] (std::size_t at, int depth, std::string path)
    {
        for (std::size_t k = 0; k < planNames.size(); ++k)
        {
            Row r;
            r.text = planNames[k];
            path += (path.empty() ? "" : " \u203a ") + planNames[k];
            r.path = path;
            r.depth = depth + (int) k;
            r.divider = planParent == 0 && k == 0;
            r.canAdd = true;
            r.planned = (int) k + 1;
            r.icon = r.divider ? dividerIcon : folderIcon;
            all.insert (all.begin() + (std::ptrdiff_t) (at + k), std::move (r));
        }
    };
    if (planParent == 0)
    {
        std::size_t at = 0;
        while (at < all.size() && all[at].kind != Row::Kind::createDivider) ++at;
        put (at, 1, {});
        return;
    }
    for (std::size_t i = all.size(); i-- > 0;)                               // from the end: a pack can be in two sections
    {
        if (all[i].kind != Row::Kind::place || all[i].node != planParent || all[i].depth == 0) continue;
        std::size_t end = i + 1;
        while (end < all.size() && all[end].depth > all[i].depth) ++end;
        put (end, all[i].depth + 1, all[i].path);
    }
}

std::map<std::int64_t, bool>& DestinationPicker::sectionsOpened() { static std::map<std::int64_t, bool> all; return all; }

bool DestinationPicker::isOpen (const Row& r) const
{
    if (searching() || r.planned > 0) return true;
    const auto it = opened.find (r.node);
    return it != opened.end() ? it->second : r.open;
}

void DestinationPicker::show()
{
    list.clear();
    from.clear();
    tops.clear();
    int y = 0, closedAt = std::numeric_limits<int>::max();
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const auto& r = all[i];
        if (r.depth > closedAt) continue;
        closedAt = (r.kind == Row::Kind::section || r.hasChildren) && ! isOpen (r) ? r.depth : std::numeric_limits<int>::max();
        list.push_back (r);
        from.push_back ((int) i);
        tops.push_back (y);
        y += heightOf (r);
    }
    over = { -1, Part::none };
    keepInView (scroll);
    repaint();
}

/** Opens what a row is in and puts the keyboard's row there. */
void DestinationPicker::reveal (int at)
{
    int depth = all[(std::size_t) at].depth;
    for (int i = at; --i >= 0 && depth > 0;)
    {
        const auto& r = all[(std::size_t) i];
        if (r.depth >= depth) continue;
        depth = r.depth;
        if (r.planned == 0 && (r.kind == Row::Kind::section || r.kind == Row::Kind::place)) opened[r.node] = true;
    }
    show();
    for (int i = 0; i < (int) from.size(); ++i) if (from[(std::size_t) i] == at) hot = i;
}

int DestinationPicker::heightOf (const Row& r)
{
    if (! selectable (r)) return 30;
    if (r.kind == Row::Kind::section || (r.divider && r.depth == 1) || r.kind == Row::Kind::createDivider) return 38;
    return r.detail.empty() ? 32 : 46;
}
int DestinationPicker::contentHeight() const { return list.empty() ? 0 : tops.back() + heightOf (list.back()); }
juce::Rectangle<int> DestinationPicker::listArea() const { return getLocalBounds().withTrimmedTop (listTop).withTrimmedBottom (footerHeight); }
juce::Rectangle<int> DestinationPicker::rowBounds (int i) const
{
    if (i < 0 || i >= (int) list.size()) return {};
    const int w = getWidth() - 12 - (bar.isVisible() ? barWidth : 0);
    return { 6, listTop + tops[(std::size_t) i] - (int) std::lround (scroll), w, heightOf (list[(std::size_t) i]) };
}
juce::Rectangle<int> DestinationPicker::plusBounds (int i) const
{
    if (i < 0 || i >= (int) list.size() || ! list[(std::size_t) i].canAdd) return {};
    const auto b = rowBounds (i);
    return { b.getRight() - 34, b.getCentreY() - 14, 30, 28 };
}
float DestinationPicker::indentOf (const Row& r) const
{
    return rowPad + juce::jmin ((float) juce::jmax (0, r.depth - 1) * rowStep, juce::jmax (0.f, (float) getWidth() - 260));     // a name keeps its room however deep it is
}
juce::Rectangle<int> DestinationPicker::chevronBounds (int i) const
{
    if (i < 0 || i >= (int) list.size()) return {};
    const auto& r = list[(std::size_t) i];
    if (r.planned > 0 || searching() || ! (r.hasChildren || r.kind == Row::Kind::section)) return {};
    const auto b = rowBounds (i);
    return { b.getX() + (int) indentOf (r) - 4, b.getY(), (int) chevronWidth + 8, b.getHeight() };
}

void DestinationPicker::keepInView (float wanted)
{
    const int h = juce::jmax (1, listArea().getHeight()), total = contentHeight();
    scroll = juce::jlimit (0.f, (float) juce::jmax (0, total - h), wanted);
    bar.setVisible (asking == nullptr && total > h);
    bar.setRangeLimits (0.0, (double) juce::jmax (total, h), juce::dontSendNotification);
    bar.setCurrentRange (scroll, h, juce::dontSendNotification);
}

void DestinationPicker::scrollTo (int i)
{
    if (i < 0 || i >= (int) list.size()) return;
    const int h = listArea().getHeight(), top = tops[(std::size_t) i], bottom = top + heightOf (list[(std::size_t) i]);
    float to = scroll;
    if ((float) bottom > to + (float) h) to = (float) (bottom - h);
    if ((float) top < to) to = (float) top;
    keepInView (to);
    repaint();
}

int DestinationPicker::rowAt (juce::Point<int> p) const
{
    if (asking || ! listArea().contains (p)) return -1;
    const auto it = std::upper_bound (tops.begin(), tops.end(), p.y - listTop + (int) std::lround (scroll));
    const int i = (int) (it - tops.begin()) - 1;
    return rowBounds (i).contains (p) ? i : -1;
}

std::pair<int, DestinationPicker::Part> DestinationPicker::partAt (juce::Point<int> p) const
{
    if (crossBounds().contains (p)) return { -1, Part::cross };
    const int i = rowAt (p);
    if (i < 0 || ! selectable (list[(std::size_t) i])) return { -1, Part::none };
    return { i, plusBounds (i).contains (p) ? Part::plus : chevronBounds (i).contains (p) ? Part::chevron : Part::row };
}

// ---- choosing ----------------------------------------------------------------------------------------------------------------
bool DestinationPicker::isChosen (const Row& r) const
{
    if (! holds (r)) return false;
    return chosen.planned > 0 ? r.planned == chosen.planned : r.planned == 0 && chosen.node != 0 && r.node == chosen.node;
}

void DestinationPicker::mark (const Row& r)
{
    if (! holds (r)) return;
    chosen = { r.planned > 0 ? 0 : r.node, r.planned, r.text, r.path.empty() ? r.text : r.path };
    picked = true;
    select.setUnavailable ({});
    repaint();
}

void DestinationPicker::step (int by)
{
    for (int i = hot < 0 && by < 0 ? (int) list.size() - 1 : hot + by; i >= 0 && i < (int) list.size(); i += by)
        if (selectable (list[(std::size_t) i])) { hot = i; mark (list[(std::size_t) i]); scrollTo (i); repaint(); return; }
}

void DestinationPicker::toggle (int i)
{
    if (chevronBounds (i).isEmpty()) return;
    const int at = from[(std::size_t) i];
    const auto& r = all[(std::size_t) at];
    const bool open = opened[r.node] = ! isOpen (r);
    if (r.kind == Row::Kind::section) sectionsOpened()[r.node] = open;
    show();
    hot = i;                                        // the rows before it are as they were
    scrollTo (i);
}

void DestinationPicker::choose (int i)
{
    if (i < 0 || i >= (int) list.size() || ! selectable (list[(std::size_t) i])) return;
    const Row row = list[(std::size_t) i];
    const auto text = search.getText().trim().toStdString();
    hot = i;
    switch (row.kind)
    {
        case Row::Kind::place: if (row.divider) toggle (i); else mark (row); break;
        case Row::Kind::section: toggle (i); break;
        case Row::Kind::create:
        {
            if (! text.empty() && plan (row.node, { text }, false)) break;
            Asking a;
            a.parent = row.node;
            a.where = row.path;
            ask (std::move (a), text);
            break;
        }
        case Row::Kind::createDivider:
        {
            Asking a;
            a.divider = true;
            ask (std::move (a), text);
            break;
        }
        default: break;
    }
    repaint();
}

void DestinationPicker::addIn (int i)
{
    if (i < 0 || i >= (int) list.size() || ! list[(std::size_t) i].canAdd) return;
    const Row row = list[(std::size_t) i];
    hot = i;
    Asking a;
    a.parent = row.planned > 0 ? planParent : row.node;
    a.before.assign (planNames.begin(), planNames.begin() + row.planned);
    a.where = row.path;
    ask (std::move (a), {});
}

void DestinationPicker::accept()
{
    if (asking) { finishName(); return; }
    if (chosen.planned > 0)
    {
        if (onCreate) onCreate (planParent, { planNames.begin(), planNames.begin() + chosen.planned });
    }
    else if (chosen.node != 0) { if (onPlace) onPlace (chosen.node, chosen.name, chosen.path); }
    else return;
    close();
}

// ---- a new folder: a name until the edit is saved ----------------------------------------------------------------------------
void DestinationPicker::ask (Asking a, const std::string& name)
{
    asking = std::make_unique<Asking> (std::move (a));
    problem.clear();
    dividerName.setText ({}, false);
    folderName.setText (u8 (name), false);
    checkNames();
    resized();
    repaint();
    (asking->divider ? dividerName : folderName).grabKeyboardFocus();
}

void DestinationPicker::checkNames()
{
    const bool missing = folderName.getText().trim().isEmpty() || (dividerName.isVisible() && dividerName.getText().trim().isEmpty());
    create.setUnavailable (missing ? "Type a name first." : "");
}

bool DestinationPicker::plan (std::int64_t parent, std::vector<std::string> names, bool atOnce)
{
    problem = refuse ? refuse (parent, names) : std::string();
    if (! problem.empty()) return false;
    planParent = parent;
    planNames = std::move (names);
    asking.reset();
    search.setText ({}, false);
    wasSearching = false;
    read();
    for (int i = 0; i < (int) all.size(); ++i)
        if (all[(std::size_t) i].planned == (int) planNames.size()) { mark (all[(std::size_t) i]); reveal (i); break; }
    if (atOnce) { chosen.planned = (int) planNames.size(); accept(); return true; }
    resized();
    scrollTo (hot);
    search.grabKeyboardFocus();
    repaint();
    return true;
}

void DestinationPicker::finishName()
{
    checkNames();      // the fields tell of a change a moment later than the key that ends the typing
    if (! asking || ! create.isAvailable()) return;
    const Asking a = *asking;
    auto names = a.before;
    if (a.divider) names.push_back (dividerName.getText().trim().toStdString());
    names.push_back (folderName.getText().trim().toStdString());
    if (! plan (a.parent, std::move (names), a.atOnce)) repaint();
}

void DestinationPicker::back()
{
    if (asking && asking->atOnce) { dismiss(); return; }
    asking.reset();
    resized();
    repaint();
    search.grabKeyboardFocus();
}

void DestinationPicker::close()
{
    if (! isVisible()) return;
    setVisible (false);
    if (onClosed) onClosed();
}

// ---- keys and mouse -------------------------------------------------------------------------------------------------------------
bool DestinationPicker::keyPressed (const juce::KeyPress& k)
{
    const int code = k.getKeyCode();
    const auto mods = k.getModifiers();
    if (! asking && search.getText() != readFor) typed();                     // the field tells of a change a moment later than the key
    if (code == juce::KeyPress::escapeKey) { if (asking) back(); else close(); return true; }
    if (code == juce::KeyPress::returnKey)
    {
        if (asking) finishName();
        else if (hot >= 0 && hot < (int) list.size() && ! holds (list[(std::size_t) hot])) choose (hot);
        else accept();
        return true;
    }
    if (asking) return false;
    if (code == juce::KeyPress::downKey || code == juce::KeyPress::upKey) { step (code == juce::KeyPress::downKey ? 1 : -1); return true; }
    if (code == juce::KeyPress::pageDownKey || code == juce::KeyPress::pageUpKey)
    {
        for (int n = juce::jmax (1, listArea().getHeight() / 34 - 1); --n >= 0;) step (code == juce::KeyPress::pageDownKey ? 1 : -1);
        return true;
    }
    // with something typed these two move in the text, and everything found is open
    if (! searching() && mods == juce::ModifierKeys() && (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey))
    {
        if (hot < 0 || hot >= (int) list.size()) return true;
        const bool open = isOpen (list[(std::size_t) hot]), closes = code == juce::KeyPress::leftKey;
        if (! chevronBounds (hot).isEmpty() && open == closes) toggle (hot);
        else if (! closes) { if (! chevronBounds (hot).isEmpty()) step (1); }
        else for (int i = hot; --i >= 0;)                                    // to what it is in
            if (list[(std::size_t) i].depth < list[(std::size_t) hot].depth) { if (selectable (list[(std::size_t) i])) { hot = i; mark (list[(std::size_t) i]); scrollTo (i); } break; }
        return true;
    }
    if ((code == 'N' || code == 'n') && mods.isCommandDown() && mods.isShiftDown()) { addIn (hot); return true; }      // as in Groups
    return false;
}

void DestinationPicker::mouseMove (const juce::MouseEvent& e)
{
    if (const auto now = partAt (e.getPosition()); now != over) { over = now; repaint(); }
}
void DestinationPicker::mouseExit (const juce::MouseEvent&) { over = { -1, Part::none }; repaint(); }
void DestinationPicker::mouseDown (const juce::MouseEvent& e) { pressed = partAt (e.getPosition()); }
void DestinationPicker::mouseUp (const juce::MouseEvent& e)
{
    const auto at = std::exchange (pressed, { -1, Part::none });
    if (at != partAt (e.getPosition())) return;
    switch (at.second)
    {
        case Part::cross: dismiss(); break;
        case Part::plus: addIn (at.first); break;
        case Part::chevron: toggle (at.first); break;
        case Part::row: choose (at.first); break;
        case Part::none: break;
    }
}
void DestinationPicker::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto at = partAt (e.getPosition());
    if (at.second == Part::row && isChosen (list[(std::size_t) at.first])) accept();
}
void DestinationPicker::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& d)
{
    if (asking) return;
    keepInView (scroll - d.deltaY * 200.0f);
    repaint();
}

juce::String DestinationPicker::getTooltip()
{
    const auto p = getMouseXYRelative();
    const auto [i, part] = partAt (p);
    if (part == Part::cross) return "Close. Nothing is changed.";
    if (i >= 0)
    {
        const auto& r = list[(std::size_t) i];
        if (part == Part::plus) return u8 ("New folder in \u201c" + r.text + "\u201d (\u21e7\u2318N). It is made when the edit is saved.");
        return u8 (r.path);
    }
    return ! asking && footer().contains (p) ? u8 (chosen.path) : juce::String();
}

// ---- layout and drawing ------------------------------------------------------------------------------------------------------------
void DestinationPicker::resized()
{
    const int w = getWidth() - 24;
    const bool naming = asking != nullptr, divider = naming && asking->divider;
    search.setBounds (12, titleHeight, w, 38);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &search, &select, &leave }) c->setVisible (! naming);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &folderName, &create, &cancel }) c->setVisible (naming);
    dividerName.setVisible (divider);
    const auto f = footer();
    const int sw = select.preferredWidth(), lw = leave.preferredWidth();
    select.setBounds (12 + w - sw, f.getBottom() - 48, sw, 36);
    leave.setBounds (select.getX() - 10 - lw, select.getY(), lw, 36);
    select.setUnavailable (chosen.planned == 0 && chosen.node == 0 ? "Choose a folder first." : "");
    bar.setBounds (listArea().withTrimmedLeft (getWidth() - barWidth - 3).withWidth (barWidth));
    keepInView (scroll);
    if (! naming) return;
    int y = titleHeight + 46;
    if (divider) { dividerName.setBounds (12, y, w, 38); y += 72; }
    folderName.setBounds (12, y, w, 38);
    const int cw = create.preferredWidth(), bw = cancel.preferredWidth();
    create.setBounds (12 + w - cw, y + 94, cw, 36);
    cancel.setBounds (create.getX() - 10 - bw, y + 94, bw, 36);
}

void DestinationPicker::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat();
    g.setColour (C.panel);
    g.fillRoundedRectangle (r, 9.f);
    g.setColour (C.sel);
    g.drawRoundedRectangle (r.reduced (0.5f), 9.f, 1.f);
    const float titleWidth = (float) crossBounds().getX() - 26;
    line (g, ! asking ? std::string ("Add edited sample to\u2026") : asking->divider ? std::string ("New divider with a folder") : std::string ("New folder"), { 14, 0, titleWidth, (float) titleHeight }, 18, Weight::bold, C.ink);
    {
        const auto c = crossBounds().toFloat();
        if (over.second == Part::cross) { g.setColour (C.raised); g.fillRoundedRectangle (c, 6.f); }
        const auto x = c.withSizeKeepingCentre (11.f, 11.f);
        g.setColour (C.ink2);
        g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.8f);
        g.drawLine ({ x.getBottomLeft(), x.getTopRight() }, 1.8f);
    }
    if (asking)
    {
        const float w = r.getWidth() - 28;
        if (asking->divider) drawText (g, "Divider name", { 14, (float) dividerName.getY() - 22, w, 18 }, 14, Weight::semibold, C.ink2);
        else line (g, "in " + shortened (asking->where, 16, Weight::semibold, w - 20), { 14, 40, w, 22 }, 16, Weight::semibold, C.ink2);
        drawText (g, "Folder name", { 14, (float) folderName.getY() - 22, w, 18 }, 14, Weight::semibold, C.ink2);
        g.setColour (problem.empty() ? C.ink2 : C.warnInk);
        g.setFont (Theme::font (14.f, problem.empty() ? Weight::regular : Weight::semibold));
        g.drawFittedText (problem.empty() ? juce::String ("It is made when you press Save & Add, not before.") : u8 (problem),
                          juce::Rectangle<int> (14, folderName.getBottom() + 6, (int) w, 42), juce::Justification::topLeft, 2, 1.0f);
        return;
    }
    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (listArea());
        const auto first = std::upper_bound (tops.begin(), tops.end(), (int) std::lround (scroll));
        for (int i = juce::jmax (0, (int) (first - tops.begin()) - 1); i < (int) list.size(); ++i)      // only the rows in view
        {
            if (rowBounds (i).getY() > listArea().getBottom()) break;
            paintRow (g, i);
        }
    }
    paintFooter (g);
}

void DestinationPicker::paintRow (juce::Graphics& g, int i)
{
    using K = Row::Kind;
    const auto& C = Theme::colours();
    const auto b = rowBounds (i).toFloat();
    const auto& row = list[(std::size_t) i];
    if (row.kind == K::heading) { line (g, row.text, { b.getX() + 8, b.getY() + 4, b.getWidth() - 16, 24 }, 14, Weight::bold, C.ink3); return; }
    if (row.kind == K::message) { line (g, row.text, { b.getX() + 8, b.getY(), b.getWidth() - 16, 30 }, 15, Weight::regular, C.ink2); return; }
    const bool isTop = (row.divider && row.depth == 1) || row.kind == K::section, marked = isChosen (row);
    if (isTop) { g.setColour (C.well); g.fillRect (b); g.setColour (row.colour.value_or (C.line)); g.fillRect (b.withHeight (2)); }
    if (marked) { g.setColour (C.chipCategoryBg); g.fillRoundedRectangle (b, 5.f); g.setColour (C.sel); g.fillRect (b.withWidth (4)); }
    else if (over.first == i) { g.setColour (C.raised.withAlpha (0.6f)); g.fillRoundedRectangle (b, 5.f); }
    if (i == hot) { g.setColour (C.sel); g.drawRoundedRectangle (b.reduced (1), 5.f, 1.6f); }

    float x = b.getX() + rowPad;
    if (row.kind == K::create || row.kind == K::createDivider)
    {
        g.setColour (C.ink);
        plus (g, { x, b.getCentreY() - 12, 24, 24 });
        x += 32;
    }
    else
    {
        if (row.depth > 0 || row.kind == K::section)
        {
            x = b.getX() + indentOf (row);
            if (! searching() && row.planned == 0 && (row.hasChildren || row.kind == K::section)) { g.setColour (C.ink2); chevron (g, { x, b.getY(), chevronWidth, b.getHeight() }, isOpen (row)); }
            x += chevronWidth + 5;
        }
        if (row.kind == K::place)
        {
            const float size = isTop || row.depth == 0 ? 24.f : 20.f;
            const juce::Rectangle<float> icon (x, b.getCentreY() - size / 2, size, size);
            if (row.icon) row.icon (g, icon); else drawFolderOutline (g, icon, C.ink2);
            x += size + 8;
        }
    }
    float right = b.getRight() - 8;
    if (row.canAdd)
    {
        const auto p = plusBounds (i).toFloat();
        const bool lit = over.first == i && over.second == Part::plus;
        g.setColour (lit ? C.sel : C.raised);
        g.fillRoundedRectangle (p, 5.f);
        g.setColour (lit ? C.sel : C.line);
        g.drawRoundedRectangle (p.reduced (0.5f), 5.f, 1.f);
        g.setColour (lit ? C.selInk : C.ink);
        plus (g, p);
        right = p.getX() - 6;
    }
    if (row.planned > 0)
    {
        const float w = measureText ("new", 14, Weight::semibold) + 4;
        drawText (g, "new", { right - w, b.getY(), w, b.getHeight() }, 14, Weight::semibold, C.sel);
        right -= w + 4;
    }
    const float w = juce::jmax (0.f, right - x);
    if (row.detail.empty()) line (g, row.text, { x, b.getY(), w, b.getHeight() }, 16, isTop ? Weight::bold : Weight::semibold, C.ink);
    else
    {
        line (g, row.text, { x, b.getY() + 4, w, 20 }, 16, Weight::semibold, C.ink);
        line (g, shortened (row.detail, 14, Weight::regular, w), { x, b.getY() + 23, w, 18 }, 14, Weight::regular, C.ink2);
    }
}

void DestinationPicker::paintFooter (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto f = footer().toFloat();
    const float w = f.getWidth() - 28;
    g.setColour (C.line);
    g.fillRect (f.withHeight (1).reduced (1, 0));
    if (chosen.planned == 0 && chosen.node == 0) { line (g, "Selected destination: none yet", { 14, f.getY() + 8, w, 20 }, 14, Weight::semibold, C.ink2); return; }
    drawText (g, chosen.planned > 0 ? "Selected destination, made when you save" : "Selected destination", { 14, f.getY() + 6, w, 18 }, 14, Weight::semibold, C.ink2);
    g.setColour (C.ink);
    g.setFont (Theme::font (16.f, Weight::bold));
    g.drawFittedText (u8 (shortened (chosen.path, 16, Weight::bold, w * 1.8f)), juce::Rectangle<float> (14, f.getY() + 24, w, 42).toNearestInt(), juce::Justification::centredLeft, 2, 1.0f);
}

// JUCE drops a field's hint as soon as it has the keyboard, which this one always has
void DestinationPicker::paintOverChildren (juce::Graphics& g)
{
    if (! asking && search.isEmpty())
        line (g, "Search folders, collections, packs", search.getBounds().toFloat().withTrimmedLeft (14), 16, Weight::regular, Theme::colours().ink3);
}

} // namespace sv::editor::gui
