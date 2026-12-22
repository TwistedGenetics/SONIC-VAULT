#include "SearchCombo.h"
#include "Widgets.h"
#include <algorithm>

namespace sv::gui {

struct SearchMenuPanel::Rows final : public juce::Component
{
    explicit Rows (SearchMenuPanel& p) : panel (p) {}
    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const auto clip = g.getClipBounds();
        const int current = panel.combo != nullptr ? panel.combo->getSelectedId() : 0;
        for (int i = std::max (0, clip.getY() / rowH); i < (int) panel.result.rows.size() && i * rowH < clip.getBottom(); ++i)
        {
            const auto& row = panel.result.rows[(std::size_t) i];
            const auto& e = panel.all[row.index];
            auto r = juce::Rectangle<int> (0, i * rowH, getWidth(), rowH);
            const bool lit = i == panel.result.highlighted;
            if (lit) { g.setColour (t.colour (C::sel)); g.fillRoundedRectangle (r.reduced (4, 1).toFloat(), 6.0f); }
            else if (e.separatorBefore && i > 0) { g.setColour (t.colour (C::line)); g.fillRect (r.getX() + 10, r.getY(), r.getWidth() - 20, 1); }
            const auto ink = lit ? t.colour (C::selInk) : t.colour (row.match ? C::ink : C::ink3);
            g.setColour (ink);
            if (e.id == current)
            {
                juce::Path tick;
                const float x = 14.0f, y = (float) r.getCentreY();
                tick.startNewSubPath (x, y); tick.lineTo (x + 4, y + 4); tick.lineTo (x + 11, y - 5);
                g.strokePath (tick, juce::PathStrokeType (2.0f));
            }
            g.setFont (t.font (F::body, e.id == current ? Weight::semibold : Weight::regular));
            r.removeFromLeft (32 + e.depth * 18);
            const bool isRecent = row.index < panel.recentCount;
            g.drawText (juce::String::fromUTF8 (e.text.c_str()), r.withTrimmedRight (isRecent ? 70 : 10), juce::Justification::centredLeft, true);
            if (isRecent)
            {
                g.setColour (lit ? ink : t.colour (C::ink2));
                g.setFont (t.font (F::label));
                g.drawText ("recent", r.withTrimmedRight (12), juce::Justification::centredRight);
            }
        }
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        const int i = e.y / rowH;
        if (i != panel.result.highlighted && i >= 0 && i < (int) panel.result.rows.size()) { panel.result.highlighted = i; repaint(); }
    }
    void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition())) panel.choose (e.y / rowH); }
    SearchMenuPanel& panel;
};

SearchMenuPanel::SearchMenuPanel (SearchCombo& owner, const juce::String& typed) : combo (&owner)
{
    const auto& t = theme();
    for (int id : owner.recent)
        for (const auto& e : owner.entries)
            if (e.id == id) { auto copy = e; copy.depth = 0; copy.separatorBefore = false; all.push_back (copy); }
    recentCount = all.size();
    for (std::size_t i = 0; i < owner.entries.size(); ++i) { all.push_back (owner.entries[i]); if (i == 0 && recentCount > 0) all.back().separatorBefore = true; }
    search.setFont (t.font (F::body));
    search.setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
    search.setColour (juce::TextEditor::outlineColourId, t.colour (C::line));
    search.setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
    search.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
    search.setColour (juce::CaretComponent::caretColourId, t.colour (C::sel));
    search.setTextToShowWhenEmpty ("Type to search", t.colour (C::ink3));
    search.setIndents (8, 6);
    search.setText (typed, false);
    search.addListener (this);
    search.onReturnKey = [this] { choose (result.highlighted); };
    search.onEscapeKey = [this] { close(); };
    addAndMakeVisible (search);
    rows = std::make_unique<Rows> (*this);
    view.setViewedComponent (rows.get(), false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (8);
    addAndMakeVisible (view);
    refilter();
    // The arrow and page keys work while the field has the focus.
    struct Keys final : public juce::KeyListener
    {
        explicit Keys (SearchMenuPanel& p) : panel (p) {}
        bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return panel.keyPressed (k); }
        SearchMenuPanel& panel;
    };
    keys = std::make_unique<Keys> (*this);
    search.addKeyListener (keys.get());
}

SearchMenuPanel::~SearchMenuPanel() { search.removeKeyListener (keys.get()); }

juce::StringArray SearchMenuPanel::shownTexts() const { juce::StringArray a; for (const auto& r : result.rows) a.add (juce::String::fromUTF8 (all[r.index].text.c_str())); return a; }
juce::String SearchMenuPanel::highlightedText() const
{
    const int i = result.highlighted;
    return i >= 0 && i < (int) result.rows.size() ? juce::String::fromUTF8 (all[result.rows[(std::size_t) i].index].text.c_str()) : juce::String();
}

void SearchMenuPanel::textEditorTextChanged (juce::TextEditor&) { refilter(); }

void SearchMenuPanel::refilter()
{
    const auto typed = search.getText().trim();
    result = menusearch::filter (all, typed.toStdString(), combo != nullptr ? combo->getSelectedId() : 0);
    if (typed.isNotEmpty())
    {
        // The recent copies are for the untouched list; while searching, each entry is shown once, in its place.
        const auto lit = result.highlighted >= 0 ? all[result.rows[(std::size_t) result.highlighted].index].id : 0;
        std::erase_if (result.rows, [this] (const menusearch::Shown& s) { return s.index < recentCount; });
        result.highlighted = -1;
        for (std::size_t i = 0; i < result.rows.size(); ++i) if (all[result.rows[i].index].id == lit) { result.highlighted = (int) i; break; }
    }
    resized();
    move (0);
    repaint();
}

void SearchMenuPanel::move (int by)
{
    const int n = (int) result.rows.size();
    if (n == 0) { result.highlighted = -1; rows->repaint(); return; }
    result.highlighted = juce::jlimit (0, n - 1, result.highlighted + by);
    const int y = result.highlighted * rowH;
    if (y < view.getViewPositionY()) view.setViewPosition (0, y);
    else if (y + rowH > view.getViewPositionY() + view.getHeight()) view.setViewPosition (0, y + rowH - view.getHeight());
    rows->repaint();
}

void SearchMenuPanel::choose (int row)
{
    if (row < 0 || row >= (int) result.rows.size()) return;       // nothing matches: the list stays open
    const int id = all[result.rows[(std::size_t) row].index].id;
    auto target = combo;
    close();                                                      // `this` is deleted by the message loop
    if (target == nullptr) return;
    if (target->recentWanted && target->recentWanted (id))
    {
        auto& r = target->recent;
        r.erase (std::remove (r.begin(), r.end(), id), r.end());
        r.insert (r.begin(), id);
        if (r.size() > 5) r.resize (5);
    }
    target->setSelectedId (id, juce::sendNotificationSync);
}

void SearchMenuPanel::close()
{
    if (! isVisible()) return;
    setVisible (false);
    if (combo != nullptr) { combo->hidePopup(); combo->panel = nullptr; if (combo->isShowing()) combo->grabKeyboardFocus(); }
    juce::Component::SafePointer<SearchMenuPanel> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

bool SearchMenuPanel::keyPressed (const juce::KeyPress& k)
{
    const int page = std::max (1, view.getHeight() / rowH - 1);
    if (k == juce::KeyPress::downKey) { move (1); return true; }
    if (k == juce::KeyPress::upKey) { move (-1); return true; }
    if (k == juce::KeyPress::pageDownKey) { move (page); return true; }
    if (k == juce::KeyPress::pageUpKey) { move (-page); return true; }
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return false;
}

void SearchMenuPanel::mouseDown (const juce::MouseEvent& e) { if (! bounds.contains (e.getPosition())) close(); }

void SearchMenuPanel::resized()
{
    if (combo == nullptr || getParentComponent() == nullptr) return;
    const auto at = getLocalArea (combo.getComponent(), combo->getLocalBounds());
    const int w = juce::jlimit (260, std::max (260, getWidth() - 16), std::max (at.getWidth(), 300));
    const int wanted = fieldH + 18 + std::max (1, (int) result.rows.size()) * rowH;
    const int below = getHeight() - at.getBottom() - 12, above = at.getY() - 12;
    const bool under = below >= std::min (wanted, 320) || below >= above;
    const int h = std::min ({ wanted, 460, std::max (120, under ? below : above) });
    bounds = juce::Rectangle<int> (juce::jlimit (8, std::max (8, getWidth() - w - 8), at.getRight() - w), under ? at.getBottom() + 4 : at.getY() - 4 - h, w, h);
    auto in = bounds.reduced (6);
    search.setBounds (in.removeFromTop (fieldH));
    in.removeFromTop (6);
    view.setBounds (in);
    rows->setSize (view.getWidth() - (wanted > h ? 8 : 0), std::max (1, (int) result.rows.size()) * rowH);
}

void SearchMenuPanel::paint (juce::Graphics& g)
{
    const auto& t = theme();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.45f), 22, { 0, 8 }).drawForRectangle (g, bounds);
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (bounds.toFloat(), 9.0f);
    g.setColour (t.colour (C::line));
    g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f), 9.0f, 1.0f);
    if (result.rows.empty())
    {
        g.setColour (t.colour (C::ink2)); g.setFont (t.font (F::body));
        g.drawText ("Nothing matches", view.getBounds().withHeight (rowH).withTrimmedLeft (12), juce::Justification::centredLeft);
    }
}

// ---------------------------------------------------------------------------------------------- the box
SearchCombo::~SearchCombo() { delete panel.getComponent(); }

void SearchCombo::setEntries (std::vector<menusearch::Entry> list)
{
    entries = std::move (list);
    clear (juce::dontSendNotification);
    for (const auto& e : entries)
    {
        if (e.separatorBefore) addSeparator();
        addItem (juce::String::fromUTF8 (e.text.c_str()), e.id);
    }
}

SearchMenuPanel* SearchCombo::openPanel() const { return dynamic_cast<SearchMenuPanel*> (panel.getComponent()); }
void SearchCombo::showPopup() { open ({}); }

void SearchCombo::open (const juce::String& typed)
{
    auto* top = getTopLevelComponent();
    if (panel != nullptr || top == nullptr || top == this) return;
    // Inside the window's content (a document window's own area includes its title bar).
    if (auto* w = dynamic_cast<juce::ResizableWindow*> (top); w != nullptr && w->getContentComponent() != nullptr) top = w->getContentComponent();
    auto* p = new SearchMenuPanel (*this, typed);
    panel = p;
    p->setBounds (top->getLocalBounds());
    top->addAndMakeVisible (p);
    p->resized();
    p->toFront (false);
    p->field().grabKeyboardFocus();
    p->field().moveCaretToEnd();
}

bool SearchCombo::keyPressed (const juce::KeyPress& k)
{
    const auto c = k.getTextCharacter();
    if (! k.getModifiers().isCommandDown() && ! k.getModifiers().isCtrlDown() && c > 32 && juce::CharacterFunctions::isLetterOrDigit (c))
    { open (juce::String::charToString (c)); return true; }
    if (k == juce::KeyPress::returnKey || k == juce::KeyPress::downKey || k == juce::KeyPress::upKey) { open ({}); return true; }   // the arrows choose in the list, never by accident
    return juce::ComboBox::keyPressed (k);
}

} // namespace sv::gui
