#include "SaveAndAddSection.h"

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
    if (shown.place && shown.place->icon) shown.place->icon (g, icon);
    else drawFolderOutline (g, icon, shown.place ? C.sel : C.ink2);
    const float x = 42, tw = r.getWidth() - x - 26;
    const std::string name = shown.place ? shown.place->name : "Choose a folder", path = shown.place ? shown.place->isNew ? "New folder" + (shown.place->path.empty() ? "" : " in " + shown.place->path) : shown.place->path
                                                                                                     : "Or leave it empty";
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

// ------------------------------------------------------------------------------------------------ the list of places
DestinationPicker::DestinationPicker()
{
    keys.owner = this;
    outside.owner = this;
    juce::Desktop::getInstance().addGlobalMouseListener (&outside);
    styleField (search, 16);
    search.setTitle ("Search folders, collections and packs");
    search.addKeyListener (&keys);
    search.onTextChange = [this] { read(); };
    for (auto* f : { &folderName, &dividerName })
    {
        styleField (*f, 16);
        f->addKeyListener (&keys);
        f->onTextChange = [this] { checkNames(); };
    }
    folderName.setTitle ("Folder name");
    dividerName.setTitle ("Divider name");
    create.onClick = [this] { finishName(); };
    cancel.onClick = [this] { asking.reset(); resized(); repaint(); search.grabKeyboardFocus(); };
    addAndMakeVisible (search);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &folderName, &dividerName, &create, &cancel }) addChildComponent (c);
    setWantsKeyboardFocus (true);
}

DestinationPicker::~DestinationPicker() { juce::Desktop::getInstance().removeGlobalMouseListener (&outside); }

void DestinationPicker::open()
{
    asking.reset();
    search.setText ({}, false);
    read();
    resized();
    setVisible (true);
    toFront (false);
    search.grabKeyboardFocus();
}

void DestinationPicker::read()
{
    list = rowsFor ? rowsFor (search.getText().trim().toStdString()) : std::vector<Row>();
    tops.clear();
    int y = 0;
    for (const auto& r : list) { tops.push_back (y); y += heightOf (r); }
    scroll = 0;
    hot = -1;
    for (int i = 0; i < (int) list.size() && hot < 0; ++i) if (selectable (list[(std::size_t) i])) hot = i;
    repaint();
}

int DestinationPicker::contentHeight() const { return list.empty() ? 0 : tops.back() + heightOf (list.back()); }
juce::Rectangle<int> DestinationPicker::rowBounds (int i) const
{
    return i < 0 || i >= (int) list.size() ? juce::Rectangle<int>() : juce::Rectangle<int> (6, listTop() + tops[(std::size_t) i] - scroll, getWidth() - 12, heightOf (list[(std::size_t) i]));
}

void DestinationPicker::scrollTo (int i)
{
    if (i < 0 || i >= (int) list.size()) return;
    const int h = getHeight() - listTop() - 6, top = tops[(std::size_t) i], bottom = top + heightOf (list[(std::size_t) i]);
    if (top < scroll) scroll = top;
    if (bottom > scroll + h) scroll = bottom - h;
    repaint();
}

int DestinationPicker::rowAt (juce::Point<int> p) const
{
    if (asking || p.y < listTop() || p.y >= getHeight() - 6) return -1;
    const auto it = std::upper_bound (tops.begin(), tops.end(), p.y - listTop() + scroll);
    const int i = (int) (it - tops.begin()) - 1;
    return rowBounds (i).contains (p) ? i : -1;
}

void DestinationPicker::step (int by)
{
    for (int i = hot + by; i >= 0 && i < (int) list.size(); i += by)
        if (selectable (list[(std::size_t) i])) { hot = i; scrollTo (i); repaint(); return; }
}

void DestinationPicker::choose (int i)
{
    if (i < 0 || i >= (int) list.size() || ! selectable (list[(std::size_t) i])) return;
    const Row row = list[(std::size_t) i];
    const auto typed = search.getText().trim().toStdString();
    if (row.kind == Row::Kind::place) { if (onPlace) onPlace (row.node, row.text, row.detail); close(); }
    else if (row.kind == Row::Kind::create && ! typed.empty()) { if (onCreate) onCreate (row.node, { typed }); close(); }
    else ask (row);
}

void DestinationPicker::ask (const Row& row)
{
    asking = std::make_unique<Row> (row);
    dividerName.setText ({}, false);
    folderName.setText (row.kind == Row::Kind::createDivider ? search.getText().trim() : juce::String(), false);
    create.setUnavailable ("Type a name first.");
    resized();
    repaint();
    (row.kind == Row::Kind::createDivider ? dividerName : folderName).grabKeyboardFocus();
}

void DestinationPicker::checkNames()
{
    const bool missing = folderName.getText().trim().isEmpty() || (dividerName.isVisible() && dividerName.getText().trim().isEmpty());
    create.setUnavailable (missing ? "Type a name first." : "");
}

void DestinationPicker::finishName()
{
    checkNames();      // the fields tell of a change a moment later than the key that ends the typing
    if (! asking || ! create.isAvailable()) return;
    std::vector<std::string> names;
    if (asking->kind == Row::Kind::createDivider) names.push_back (dividerName.getText().trim().toStdString());
    names.push_back (folderName.getText().trim().toStdString());
    if (onCreate) onCreate (asking->kind == Row::Kind::createDivider ? 0 : asking->node, std::move (names));
    close();
}

void DestinationPicker::close()
{
    if (! isVisible()) return;
    setVisible (false);
    if (onClosed) onClosed();
}

bool DestinationPicker::keyPressed (const juce::KeyPress& k)
{
    const int code = k.getKeyCode();
    if (code == juce::KeyPress::escapeKey) { if (asking) cancel.onClick(); else close(); return true; }
    if (code == juce::KeyPress::returnKey) { if (asking) finishName(); else choose (hot); return true; }
    if (! asking && (code == juce::KeyPress::downKey || code == juce::KeyPress::upKey)) { step (code == juce::KeyPress::downKey ? 1 : -1); return true; }
    return false;
}

void DestinationPicker::resized()
{
    const int w = getWidth() - 24;
    search.setBounds (12, 14, w, 38);
    search.setVisible (asking == nullptr);
    const bool divider = asking && asking->kind == Row::Kind::createDivider;
    dividerName.setVisible (divider);
    folderName.setVisible (asking != nullptr);
    create.setVisible (asking != nullptr);
    cancel.setVisible (asking != nullptr);
    if (! asking) return;
    int y = 76;
    if (divider) { dividerName.setBounds (12, y, w, 38); y += 76; }
    folderName.setBounds (12, y, w, 38);
    const int cw = create.preferredWidth(), bw = cancel.preferredWidth();
    create.setBounds (12 + w - cw, y + 54, cw, 38);
    cancel.setBounds (12 + w - cw - 10 - bw, y + 54, bw, 38);
}

void DestinationPicker::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat();
    g.setColour (C.raised);
    g.fillRoundedRectangle (r, 9.f);
    g.setColour (C.sel);
    g.drawRoundedRectangle (r.reduced (0.5f), 9.f, 1.f);
    if (asking)
    {
        const bool divider = asking->kind == Row::Kind::createDivider;
        line (g, divider ? std::string ("New divider with a folder") : "New folder " + asking->detail, { 12, 14, r.getWidth() - 24, 24 }, 17, Weight::bold, C.ink);
        if (divider) drawText (g, "Divider name", { 12, 54, 200, 18 }, 14, Weight::semibold, C.ink2);
        drawText (g, "Folder name", { 12, (float) folderName.getY() - 22, 200, 18 }, 14, Weight::semibold, C.ink2);
        return;
    }
    g.reduceClipRegion (juce::Rectangle<int> (0, listTop(), getWidth(), getHeight() - listTop() - 6));
    const auto first = std::upper_bound (tops.begin(), tops.end(), scroll);
    for (int i = juce::jmax (0, (int) (first - tops.begin()) - 1); i < (int) list.size(); ++i)      // only the rows in view
    {
        const auto b = rowBounds (i).toFloat();
        if (b.getY() > r.getBottom()) break;
        const auto& row = list[(std::size_t) i];
        if (row.kind == Row::Kind::heading) { line (g, row.text, { 14, b.getY() + 4, b.getWidth() - 20, 24 }, 14, Weight::bold, C.ink3); continue; }
        if (row.kind == Row::Kind::message) { line (g, row.text, { 14, b.getY(), b.getWidth() - 20, 30 }, 15, Weight::regular, C.ink2); continue; }
        if (i == hot) { g.setColour (C.sel); g.fillRoundedRectangle (b, 6.f); }
        const auto ink = i == hot ? C.selInk : C.ink, dim = i == hot ? C.selInk : C.ink2;
        const juce::Rectangle<float> icon (b.getX() + 8, b.getCentreY() - 12, 24, 24);
        if (row.kind == Row::Kind::place && row.icon) row.icon (g, icon);
        else if (row.kind == Row::Kind::place) drawFolderOutline (g, icon, ink);
        else
        {
            g.setColour (ink);
            g.fillRect (icon.withSizeKeepingCentre (14.f, 2.f));
            g.fillRect (icon.withSizeKeepingCentre (2.f, 14.f));
        }
        const float x = b.getX() + 40, tw = b.getRight() - 8 - x;
        if (row.detail.empty()) line (g, row.text, { x, b.getY(), tw, b.getHeight() }, 16, Weight::semibold, ink);
        else
        {
            line (g, row.text, { x, b.getY() + 4, tw, 20 }, 16, Weight::semibold, ink);
            line (g, row.detail, { x, b.getY() + 23, tw, 18 }, 14, Weight::regular, dim);
        }
    }
    if (const int h = getHeight() - listTop() - 6, all = contentHeight(); all > h)
    {
        const float len = juce::jmax (28.f, (float) h * h / all), y = listTop() + (h - len) * (float) scroll / (float) (all - h);
        g.setColour (C.ink3.withAlpha (0.6f));
        g.fillRoundedRectangle (r.getRight() - 7, y, 4, len, 2.f);
    }
}

// JUCE drops a field's hint as soon as it has the keyboard, which this one always has
void DestinationPicker::paintOverChildren (juce::Graphics& g)
{
    if (! asking && search.isEmpty())
        line (g, "Search folders, collections, packs", search.getBounds().toFloat().withTrimmedLeft (14), 16, Weight::regular, Theme::colours().ink3);
}

void DestinationPicker::mouseMove (const juce::MouseEvent& e)
{
    const int i = rowAt (e.getPosition());
    if (i >= 0 && i != hot && selectable (list[(std::size_t) i])) { hot = i; repaint(); }
}
void DestinationPicker::mouseUp (const juce::MouseEvent& e) { if (const int i = rowAt (e.getPosition()); i >= 0) choose (i); }
void DestinationPicker::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& d)
{
    scroll = juce::jlimit (0, juce::jmax (0, contentHeight() - (getHeight() - listTop() - 6)), scroll - (int) std::lround (d.deltaY * 200));
    repaint();
}

} // namespace sv::editor::gui
