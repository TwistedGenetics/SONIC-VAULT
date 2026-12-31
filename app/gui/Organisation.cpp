// Library organisation dialogues (Stream B, D-34, D-38, D-42). Screen 05, the smart folder editor, drawn
// with the approved metrics of design/organisation/05-smart-folder-editor.html and src/org.css: a
// 1180 x 800 dialogue (56 px header, 64 px footer, a 400 px preview column), 34 px fields, rule rows of
// 170 | 150 | value | 34 px with 8 px gaps, 15 px text, the search bar's chips. Colours come from the theme.
#include "Organisation.h"
#include "Widgets.h"
#include "StallMonitor.h"
#include "sv/db/Database.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include "sv/library/Library.h"
#include "sv/library/NameParser.h"
#include "sv/virtual/Organiser.h"
#include <fstream>
#include "sv/core/Hash.h"
#include "sv/virtual/Png.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Backup.h"
#include <cmath>
#include <map>
#include <set>
#include <unordered_set>

namespace sv::gui {

namespace {
constexpr int dlgW = 1180, dlgH = 800, headerH = 56, footerH = 64, rightW = 400;
constexpr int padX = 22, padTop = 18, labelW = 120, colGap = 14, fieldH = 34, ruleGap = 8, rulePitch = fieldH + ruleGap;
constexpr int fieldW1 = 170, fieldW2 = 150, removeW = 34;
const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
/** "14 Dec 2026, 05:07" (local time, as screen 08 shows it) from a stored ISO 8601 time; the text as
    stored if it does not parse. */
juce::String readableTime (const std::string& iso)
{
    const auto t = juce::Time::fromISO8601 (utf8 (iso));
    if (t.toMilliseconds() == 0) return utf8 (iso);
    return juce::String (t.getDayOfMonth()) + " " + t.getMonthName (true) + " " + juce::String (t.getYear()) + ", "
         + juce::String (t.getHours()).paddedLeft ('0', 2) + ":" + juce::String (t.getMinutes()).paddedLeft ('0', 2);
}

juce::String number (double v)
{
    return std::abs (v - std::round (v)) < 1e-9 ? juce::String ((int) std::lround (v)) : juce::String (v, 1);
}

juce::String withThousands (std::int64_t n)
{
    auto s = juce::String (n);
    for (int k = s.length() - 3; k > 0; k -= 3) s = s.substring (0, k) + "," + s.substring (k);
    return s;
}

void drawFieldBox (juce::Graphics& g, juce::Rectangle<float> r, bool focused)
{
    const auto& t = theme();
    g.setColour (t.colour (C::well));
    g.fillRoundedRectangle (r, 7);
    if (focused)
    {
        g.setColour (t.colour (C::focus).withAlpha (0.35f));
        g.drawRoundedRectangle (r.expanded (1.5f), 8.5f, 2.0f);
    }
    g.setColour (focused ? t.colour (C::focus) : t.colour (C::line));
    g.drawRoundedRectangle (r.reduced (0.5f), 7, 1);
}

void styleEditor (juce::TextEditor& e, bool semibold = false)
{
    const auto& t = theme();
    e.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    e.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    e.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    e.setColour (juce::TextEditor::textColourId, t.colour (C::ink));
    e.setColour (juce::TextEditor::highlightColourId, t.colour (C::sel).withAlpha (0.4f));
    e.setColour (juce::CaretComponent::caretColourId, t.colour (C::ink));
    e.setFont (t.fontPx (15, semibold ? Weight::semibold : Weight::regular));
    e.setIndents (10, 0);
    e.setJustification (juce::Justification::centredLeft);
    e.setBorder ({ 0, 0, 0, 0 });
}

void styleCombo (juce::ComboBox& c)
{
    const auto& t = theme();
    c.setColour (juce::ComboBox::textColourId, t.colour (C::ink));
    c.setColour (juce::ComboBox::backgroundColourId, t.colour (C::well));
    c.setColour (juce::ComboBox::outlineColourId, t.colour (C::line));
    c.setColour (juce::ComboBox::arrowColourId, t.colour (C::ink2));
}

/** Screen 05 deviation 4 (D-51): a place's icon (a custom icon from Sonic Vault's stored canonical PNG; a built-in
    one in the place's colour, or in ink3 as the approved mockup draws the group). */
template <typename Place>
void drawPlaceIcon (juce::Graphics& g, const Place& p, juce::Rectangle<float> r)
{
    if (! p.custom.empty())
    {
        const auto image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 (p.custom.c_str())));
        if (image.isValid()) { g.drawImage (image, r); return; }
    }
    if (! p.key.empty()) theme().drawIcon (g, p.key, r, p.colour.value_or (theme().colour (C::ink3)));
}

template <typename Place>
std::unique_ptr<juce::Drawable> placeIconDrawable (const Place& p)
{
    juce::Image image (juce::Image::ARGB, 36, 36, true);
    {
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (2.0f));       // drawn at 2x, shown at the menu's size
        drawPlaceIcon (g, p, { 0, 0, 18, 18 });
    }
    auto d = std::make_unique<juce::DrawableImage>();
    d->setImage (image);
    return d;
}

/** The chosen place's icon over the closed box; clicks go through to the box. */
struct PlaceIconView final : juce::Component
{
    std::function<void (juce::Graphics&)> draw;
    PlaceIconView() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override { if (draw) draw (g); }
};

/** The chips of the equivalent search: the words, then one chip per rule, as the search bar draws them. */
struct Chip { juce::String text; C bg, ink; bool words = false; };
} // namespace

// ---- OrgButton -----------------------------------------------------------------------------------------
OrgButton::OrgButton (const juce::String& text, std::string iconKey, bool primary)
    : juce::Button (text), icon (std::move (iconKey)), primaryStyle (primary)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int OrgButton::idealWidth() const
{
    if (remove) return removeW;
    const auto f = theme().fontPx (15, Weight::semibold);
    return juce::roundToInt (textWidth (f, getButtonText()) + 28 + (icon.empty() ? 0 : 24));
}

void OrgButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto& t = theme();
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = isEnabled();
    juce::Colour fill = primaryStyle ? t.colour (C::sel) : dangerStyle ? t.colour (C::dangerBg) : t.colour (C::raised);
    if (remove) fill = juce::Colours::transparentBlack;
    if (on && down) fill = primaryStyle ? fill.darker (0.15f) : t.colour (C::line);
    else if (on && over) fill = primaryStyle ? fill.brighter (0.08f) : remove ? t.colour (C::raised) : fill.brighter (0.06f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 7);
    g.setColour (primaryStyle ? t.colour (C::sel) : dangerStyle ? t.colour (C::coral) : t.colour (C::line));
    g.drawRoundedRectangle (r, 7, 1);
    if (byTab && hasKeyboardFocus (false)) { g.setColour (t.colour (C::focus)); g.drawRoundedRectangle (r.reduced (1.5f), 6, 2); }
    const auto ink = ! on ? t.colour (C::ink3) : primaryStyle ? t.colour (C::selInk) : dangerStyle ? t.colour (C::dangerInk) : t.colour (C::ink);
    if (remove)
    {
        // The mockup's "+" turned 45 degrees: a 16 px cross in ink2.
        const auto c = r.getCentre();
        juce::Path p;
        const float k = 16.0f / 24.0f * 7.0f * 0.7071f * 1.0f;
        p.startNewSubPath (c.x - k, c.y - k); p.lineTo (c.x + k, c.y + k);
        p.startNewSubPath (c.x + k, c.y - k); p.lineTo (c.x - k, c.y + k);
        g.setColour (on ? t.colour (C::ink2) : t.colour (C::ink3));
        g.strokePath (p, juce::PathStrokeType (16.0f / 24.0f * 2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }
    const auto f = t.fontPx (15, Weight::semibold);
    const float tw = textWidth (f, getButtonText());
    const float total = tw + (icon.empty() ? 0.0f : 24.0f);
    float x = r.getCentreX() - total / 2;
    if (! icon.empty())
    {
        t.drawIcon (g, icon, { x, r.getCentreY() - 8, 16, 16 }, iconTint.value_or (ink));
        x += 24;
    }
    g.setColour (ink);
    g.setFont (f);
    g.drawText (getButtonText(), juce::Rectangle<float> (x, r.getY(), tw + 2, r.getHeight()), juce::Justification::centredLeft, false);
}

// ---- OrgMenu (screen 02, screen 06) -------------------------------------------------------------------
// Metrics of `.menu` in design/organisation/src/org.css: 6 px padding, 32 px items with 10 px insets, a 16 px
// icon and 10 px gap, shortcuts in ink3 at 14 px; separators 1 px with 6 px above and below; section labels
// 14 px semibold ink3 (6 px above, 4 below); the colour row's 20 px dots 8 px apart (4 px above, 8 below);
// a note at 14 px, 36 px in, 1.3 line height.
namespace {
constexpr int menuPad = 6, menuItemH = 32, menuItemLeast = 26, menuSepH = 13, menuLabelH = 28, menuDotsH = 32, menuNoteLine = 18;
}

OrgMenu::OrgMenu (std::vector<Item> list, int w) : items (std::move (list)), width (w), actionHeight (menuItemH)
{
    setWantsKeyboardFocus (true);
    for (std::size_t i = 0; i < items.size() && highlighted < 0; ++i) {}
}

int OrgMenu::itemHeight (const Item& item) const
{
    switch (item.kind)
    {
        case Item::Kind::separator: return menuSepH;
        case Item::Kind::label: return menuLabelH;
        case Item::Kind::colours: return menuDotsH;
        case Item::Kind::note:
        {
            const int lines = juce::StringArray::fromLines (item.text).size();
            return 2 + 6 + lines * menuNoteLine;
        }
        case Item::Kind::action: break;
    }
    return actionHeight;
}

int OrgMenu::itemTop (int index) const
{
    int y = panelBounds.getY() + 1 + menuPad;
    for (int i = 0; i < index && i < (int) items.size(); ++i) y += itemHeight (items[(std::size_t) i]);
    return y;
}

OrgMenu* OrgMenu::show (juce::Component& owner, std::vector<Item> items, juce::Point<int> at, int width)
{
    auto* m = new OrgMenu (std::move (items), width);
    m->setBounds (owner.getLocalBounds());
    const auto needed = [m] { int all = 2 + 2 * menuPad; for (auto& it : m->items) all += m->itemHeight (it); return all; };
    while (needed() > owner.getHeight() - 8 && m->actionHeight > menuItemLeast) --m->actionHeight;      // a low window: the lines a little closer, so that all of them are seen (SV-ENG-031)
    const int h = needed();
    const int x = juce::jlimit (4, std::max (4, owner.getWidth() - width - 4), at.x);
    const int y = juce::jlimit (4, std::max (4, owner.getHeight() - h - 4), at.y);
    m->panelBounds = { x, y, width, h };
    owner.addAndMakeVisible (m);
    m->grabKeyboardFocus();
    return m;
}

void OrgMenu::close()
{
    if (closing) return;
    closing = true;
    setVisible (false);
    auto dismiss = onDismiss;
    juce::Component::SafePointer<OrgMenu> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
    if (dismiss) dismiss();
}

void OrgMenu::paint (juce::Graphics& g)
{
    const auto& t = theme();
    const auto r = panelBounds.toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.55f), 36, { 0, 14 }).drawForRectangle (g, panelBounds);
    g.setColour (t.colour (C::raised));
    g.fillRoundedRectangle (r, 9);
    g.setColour (t.colour (C::line));
    g.drawRoundedRectangle (r.reduced (0.5f), 9, 1);
    const float left = r.getX() + 1 + menuPad, right = r.getRight() - 1 - menuPad;
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& it = items[(std::size_t) i];
        const float y = (float) itemTop (i), h = (float) itemHeight (it);
        switch (it.kind)
        {
            case Item::Kind::separator:
                g.setColour (t.colour (C::line));
                g.fillRect (left + 4, y + 6, right - left - 8, 1.0f);
                break;
            case Item::Kind::label:
                g.setColour (t.colour (C::ink3));
                g.setFont (t.fontPx (14, Weight::semibold));
                g.drawText (it.text, juce::Rectangle<float> (left + 10, y + 6, right - left - 20, h - 10), juce::Justification::centredLeft);
                break;
            case Item::Kind::colours:
            {
                float x = left + 10;
                const float cy = y + 4 + 10;
                for (int k = 0; k < (int) it.swatches.size(); ++k)
                {
                    const auto dot = juce::Rectangle<float> (x, cy - 10, 20, 20);
                    if (k == it.current)
                    {
                        // `.cur`: a 2 px ring in the panel colour, then a 2 px ring in ink.
                        g.setColour (t.colour (C::ink));
                        g.fillEllipse (dot.expanded (4));
                        g.setColour (t.colour (C::raised));
                        g.fillEllipse (dot.expanded (2));
                    }
                    if (it.swatches[(std::size_t) k])
                    {
                        g.setColour (*it.swatches[(std::size_t) k]);
                        g.fillEllipse (dot);
                    }
                    else
                    {
                        // "No colour": a ring with a diagonal line.
                        g.setColour (t.colour (C::ink3));
                        g.drawEllipse (dot.reduced (1), 2);
                        g.drawLine (dot.getRight() - 4, dot.getY() + 4, dot.getX() + 4, dot.getBottom() - 4, 2);
                    }
                    x += 28;
                }
                if (it.custom)
                {
                    g.setColour (t.colour (C::ink2));
                    g.setFont (t.fontPx (14));
                    g.drawText (juce::String::fromUTF8 ("Custom\xE2\x80\xA6"), juce::Rectangle<float> (x - 8 + 4 + 8, cy - 10, 90, 20), juce::Justification::centredLeft);
                }
                break;
            }
            case Item::Kind::note:
            {
                g.setColour (t.colour (C::ink3));
                g.setFont (t.fontPx (14));
                float ly = y + 2;
                for (auto& line : juce::StringArray::fromLines (it.text))
                {
                    g.drawText (line, juce::Rectangle<float> (left + 36, ly, right - left - 46, (float) menuNoteLine), juce::Justification::centredLeft);
                    ly += (float) menuNoteLine;
                }
                break;
            }
            case Item::Kind::action:
            {
                const bool on = i == highlighted && it.enabled;
                const auto row = juce::Rectangle<float> (left, y, right - left, h);
                if (on)
                {
                    g.setColour (t.colour (C::sel));
                    g.fillRoundedRectangle (row, 6);
                }
                const auto ink = ! it.enabled ? t.colour (C::ink3) : on ? t.colour (C::selInk) : it.danger ? t.colour (C::coral) : t.colour (C::ink);
                if (! it.icon.empty())
                    t.drawIcon (g, it.icon, { left + 10, y + (h - 16) / 2, 16, 16 }, on ? t.colour (C::selInk) : it.enabled ? t.colour (C::ink2) : t.colour (C::ink3));
                g.setColour (ink);
                g.setFont (t.fontPx (15));
                g.drawText (it.text, juce::Rectangle<float> (left + 36, y, right - left - 46 - 60, h), juce::Justification::centredLeft, true);
                const juce::String sc = it.submenu ? juce::String::fromUTF8 ("\xE2\x96\xB8") : it.shortcut;
                if (sc.isNotEmpty())
                {
                    g.setColour (on ? t.colour (C::selInk) : t.colour (C::ink3));
                    g.setFont (t.fontPx (14));
                    g.drawText (sc, juce::Rectangle<float> (right - 10 - 70, y, 70, h), juce::Justification::centredRight);
                }
                break;
            }
        }
    }
}

int OrgMenu::indexAt (juce::Point<float> p) const
{
    if (! panelBounds.toFloat().contains (p)) return -1;
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const int y = itemTop (i);
        if (p.y >= (float) y && p.y < (float) (y + itemHeight (items[(std::size_t) i]))) return i;
    }
    return -1;
}

int OrgMenu::swatchAt (const Item& item, juce::Point<float> p, int top) const
{
    const float left = (float) panelBounds.getX() + 1 + menuPad + 10;
    const float cy = (float) top + 4 + 10;
    if (std::abs (p.y - cy) > 12) return -1;
    for (int k = 0; k < (int) item.swatches.size(); ++k)
        if (p.x >= left + (float) k * 28 - 3 && p.x <= left + (float) k * 28 + 23) return k;
    if (item.custom && p.x > left + (float) item.swatches.size() * 28 && p.x < left + (float) item.swatches.size() * 28 + 90) return (int) item.swatches.size();
    return -1;
}

void OrgMenu::mouseMove (const juce::MouseEvent& e)
{
    const int i = indexAt (e.position);
    const int h = i >= 0 && items[(std::size_t) i].kind == Item::Kind::action ? i : -1;
    if (h != highlighted) { highlighted = h; repaint(); }
}

void OrgMenu::mouseExit (const juce::MouseEvent&) { if (highlighted != -1) { highlighted = -1; repaint(); } }

void OrgMenu::activate (int i, juce::Point<float> p)
{
    if (i < 0 || i >= (int) items.size()) return;
    auto& it = items[(std::size_t) i];
    if (it.kind == Item::Kind::colours)
    {
        const int k = swatchAt (it, p, itemTop (i));
        if (k < 0) return;
        auto pick = it.pick; auto custom = it.custom;
        const bool isCustom = k == (int) it.swatches.size();
        close();
        if (isCustom) { if (custom) custom(); }
        else if (pick) pick (k);
        return;
    }
    if (it.kind != Item::Kind::action || ! it.enabled || ! it.action) return;
    auto action = it.action;
    if (it.submenu) { action(); return; }           // the submenu decides when this menu closes
    close();
    action();
}

void OrgMenu::mouseUp (const juce::MouseEvent& e)
{
    if (! panelBounds.toFloat().contains (e.position)) { close(); return; }
    activate (indexAt (e.position), e.position);
}

bool OrgMenu::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    auto step = [&] (int dir)
    {
        int i = highlighted;
        for (int n = 0; n < (int) items.size(); ++n)
        {
            i = (i + dir + (int) items.size()) % (int) items.size();
            if (items[(std::size_t) i].kind == Item::Kind::action && items[(std::size_t) i].enabled) { highlighted = i; repaint(); return; }
        }
    };
    if (k == juce::KeyPress::downKey) { step (1); return true; }
    if (k == juce::KeyPress::upKey) { step (-1); return true; }
    if (k == juce::KeyPress::returnKey && highlighted >= 0) { activate (highlighted, {}); return true; }
    return true;
}

// ---- OrgDialog -----------------------------------------------------------------------------------------
OrgDialog::OrgDialog (Setup s) : setup (std::move (s)), confirm (setup.confirm, {}, ! setup.danger)
{
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);           // D-63: Tab and Shift-Tab stay in the question
    if (setup.danger) confirm.dangerStyle = true;
    if (setup.textField)
    {
        styleEditor (field);
        field.setMultiLine (setup.multiLine, true);
        field.setReturnKeyStartsNewLine (setup.multiLine);
        if (setup.multiLine) field.setJustification (juce::Justification::topLeft);
        field.setText (setup.text, false);
        field.onReturnKey = [this] { if (! setup.multiLine && setup.onConfirm) { auto f = setup.onConfirm; auto text = field.getText(); close(); f (text); } };
        field.onFocusLost = [this] { keepKeyboard(); };
        field.onEscapeKey = [this] { cancel.onClick(); };                        // SV-ENG-023: a text field keeps Escape to itself
        addAndMakeVisible (field);
    }
    cancel.onClick = [this] { auto f = setup.onCancel; close(); if (f) f(); };
    confirm.onClick = [this] { auto f = setup.onConfirm; auto text = field.getText(); close(); if (f) f (text); };
    addAndMakeVisible (cancel);
    addAndMakeVisible (confirm);
}

OrgDialog* OrgDialog::show (juce::Component& owner, Setup setup)
{
    auto* d = new OrgDialog (std::move (setup));
    d->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (d);
    if (d->setup.textField) { d->field.grabKeyboardFocus(); d->keepKeyboard(); d->startTimer (100); } else d->grabKeyboardFocus();
    return d;
}

/** SV-ENG-023: a window that has just come to the front may be told so only now, and JUCE then gives the keyboard to the window itself,
    after the field had it. The field asks for it again, however late that is (D-62: a second was too short on a slow Mac, run 284); only while
    the question is open in the active window and the keyboard is with nothing, or with what the question lies in: no person can have put it
    there, and nothing is taken from what they have clicked. What is typed and selected stays as it is. */
void OrgDialog::keepKeyboard()
{
    juce::MessageManager::callAsync ([self = juce::Component::SafePointer<OrgDialog> (this)]
    {
        if (self == nullptr || ! self->isShowing() || ! self->inFront()) return;
        auto* peer = self->getPeer();
        if (peer == nullptr || ! peer->isFocused()) return;
        if (const auto* has = juce::Component::getCurrentlyFocusedComponent(); has != nullptr && ! has->isParentOf (self.getComponent())) return;
        const auto selected = self->field.getHighlightedRegion();
        const int caret = self->field.getCaretPosition();
        self->field.grabKeyboardFocus();
        if (selected.isEmpty()) self->field.setCaretPosition (caret); else self->field.setHighlightedRegion (selected);
    });
}

/** SV-ENG-046: another of the app's questions can come up without taking the keyboard (on a Mac), and nothing tells the field. macOS gives typed text to
    the field that has the keyboard, whatever lies over it. So the field gives it up while it is covered, and has it again afterwards. */
void OrgDialog::timerCallback()
{
    if (! isShowing()) return;
    if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
    {
        covered = true;
        if (field.hasKeyboardFocus (true)) field.giveAwayKeyboardFocus();
    }
    // D-70: only once this window has the keyboard. Before that keepKeyboard() does nothing, and the field would never have it again
    else if (auto* peer = getPeer(); covered && peer != nullptr && peer->isFocused()) { covered = false; keepKeyboard(); }
}

/** D-63: no other question lies over it, in this window or as one of the app's own. */
bool OrgDialog::inFront() const
{
    if (juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0) return false;
    const auto* in = getParentComponent();
    if (in == nullptr) return false;
    for (int i = in->getIndexOfChildComponent (this) + 1; i < in->getNumChildComponents(); ++i)
        if (const auto* over = in->getChildComponent (i); over->isVisible() && over->getBounds().intersects (box())) return false;
    return true;
}

void OrgDialog::close()
{
    setVisible (false);
    juce::Component::SafePointer<OrgDialog> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

juce::Rectangle<int> OrgDialog::box() const
{
    const int h = 56 + 64 + 18 + 44 + (setup.textField ? (setup.multiLine ? 120 : 34) + 14 : 0) + 6;
    return getLocalBounds().withSizeKeepingCentre (560, h);
}

void OrgDialog::resized()
{
    const auto b = box();
    const int fy = b.getBottom() - 64 + 15;
    confirm.setBounds (b.getRight() - 20 - confirm.idealWidth(), fy, confirm.idealWidth(), 34);
    cancel.setBounds (confirm.getX() - 10 - cancel.idealWidth(), fy, cancel.idealWidth(), 34);
    if (setup.textField) field.setBounds (b.getX() + 20, b.getY() + 56 + 18 + 44, b.getWidth() - 40, setup.multiLine ? 120 : 34);
}

void OrgDialog::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::scrim));
    const auto b = box().toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.6f), 60, { 0, 24 }).drawForRectangle (g, box());
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (b, 12);
    g.setColour (t.colour (C::line));
    g.fillRect (b.getX(), b.getY() + 55, b.getWidth(), 1.0f);
    g.fillRect (b.getX(), b.getBottom() - 64, b.getWidth(), 1.0f);
    g.drawRoundedRectangle (b.reduced (0.5f), 12, 1);
    t.drawIcon (g, setup.icon, { b.getX() + 20, b.getY() + 17, 22, 22 }, setup.danger ? t.colour (C::coral) : t.colour (C::sel));
    g.setColour (t.colour (C::ink));
    g.setFont (t.fontPx (18, Weight::bold));
    g.drawText (setup.title, juce::Rectangle<float> (b.getX() + 54, b.getY(), b.getWidth() - 74, 56), juce::Justification::centredLeft, true);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (14.5f));
    g.drawFittedText (setup.message, juce::Rectangle<float> (b.getX() + 20, b.getY() + 56 + 14, b.getWidth() - 40, 44).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    if (setup.textField) drawFieldBox (g, field.getBounds().toFloat(), field.hasKeyboardFocus (true));
}

bool OrgDialog::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { auto f = setup.onCancel; close(); if (f) f(); return true; }
    if (k.isKeyCode (juce::KeyPress::tabKey))                                       // D-63: every other key ends here, and with them Tab did
        if (auto* has = juce::Component::getCurrentlyFocusedComponent(); has != nullptr && (has == this || isParentOf (has)))
            has->moveKeyboardFocusToSibling (! k.getModifiers().isShiftDown());
    return true;
}

// ---- preview -----------------------------------------------------------------------------------------
SmartPreview computeSmartPreview (db::Database& db, const search::SmartQuery& q, std::size_t rows)
{
    SmartPreview p;
    const auto vocab = library::Vocabulary::load (db);
    search::Engine engine (db, vocab);
    const auto compiled = search::compile (q, db, vocab);
    if (! compiled.ok()) { p.problem = compiled.problems.front(); return p; }
    std::map<std::int64_t, std::string> offlineLibraries;
    for (auto& l : library::listLibraries (db, false))    // the recorded state, as the rows' (SV-R26: no disk here)
        if (l.enabled && ! l.online) offlineLibraries[l.id] = l.name;
    if (compiled.match == search::SmartQuery::Match::any && ! compiled.anyOf.empty())
    {
        auto all = search::resultRows (engine, compiled);
        p.count = (std::int64_t) all.size();
        std::set<std::string> names;
        for (auto& r : all)
            if (! r.libraryOnline) { ++p.offline; if (auto it = offlineLibraries.find (r.libraryId); it != offlineLibraries.end()) names.insert (it->second); }
        p.offlineLibraries.assign (names.begin(), names.end());
        all.resize (std::min (all.size(), rows));
        p.first = std::move (all);
        return p;
    }
    // All: the search engine counts and pages itself; offline matches are counted library by library.
    auto query = compiled.query;
    p.count = engine.count (query);
    query.expectedMatches = p.count;
    query.offset = 0;
    query.limit = (int) rows;
    if (p.count > 0) p.first = engine.run (query);
    for (auto& [id, name] : offlineLibraries)
    {
        if (compiled.query.libraryId && *compiled.query.libraryId != id) continue;
        auto inLibrary = compiled.query;
        inLibrary.libraryId = id;
        if (const auto n = engine.count (inLibrary); n > 0) { p.offline += n; p.offlineLibraries.push_back (name); }
    }
    return p;
}

// ---- the editor --------------------------------------------------------------------------------------
class SmartFolderEditor::StarField final : public juce::Component
{
public:
    std::function<void()> onChange;
    int rating = 0;
    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        // The mockup's ★★★☆☆: 15 px stars in gold, 2 px apart, starting at the field's text inset.
        for (int i = 0; i < 5; ++i)
        {
            const auto star = juce::Rectangle<float> (10.0f + (float) i * 18.0f, (float) getHeight() / 2 - 7.5f, 15, 15);
            const auto p = starPath (star);
            g.setColour (t.colour (C::gold));
            if (i < rating) g.fillPath (p);
            else g.strokePath (p, juce::PathStrokeType (1.2f));
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int star = juce::jlimit (0, 5, (int) std::floor ((e.position.x - 10.0f) / 18.0f) + 1);
        rating = star == rating ? 0 : star;
        repaint();
        if (onChange) onChange();
    }
};

struct SmartFolderEditor::Rule
{
    Field field = Field::category;
    juce::ComboBox fieldBox, opBox, valueBox;
    juce::TextEditor a, b;
    StarField stars;
    OrgButton remove { "Remove rule" };
    std::vector<std::string> valueKeys;              // what each valueBox item stands for (slug, uuid, pitch class)
};

namespace {
const char* fieldNames[] = { "Category", "Tempo", "Root note", "Genre", "Rating", "Words", "Where" };
const char* operatorNames[] = { "is", "between", "is", "is", "at least", "match", "in" };
bool repeatable (int f) { return f == 0 || f == 3; }   // categories and genres: any of several
} // namespace

SmartFolderEditor::SmartFolderEditor (AppModel& m, Setup s) : model (m), setup (std::move (s)), base (setup.query), colour (setup.colour), iconId (setup.iconId)
{
    setWantsKeyboardFocus (true);
    juce::Desktop::getInstance().addFocusChangeListener (this);
    const auto& vocab = model.vocabulary();
    // Labels as the mockup writes them: "Bass › Reese" (the browser's short category names), "Jungle".
    auto shortName = [] (const library::Term& term) { return shortCategoryName (term.name, term.slug).toStdString(); };
    auto capitalised = [] (std::string text) { if (! text.empty() && text[0] >= 'a' && text[0] <= 'z') text[0] = (char) (text[0] - 'a' + 'A'); return text; };
    std::map<std::string, std::string> topNames;
    for (auto& term : vocab.all()) if (term.kind == "category" && term.depth == 0) topNames[term.slug] = capitalised (shortName (term));
    for (auto& term : vocab.all())
    {
        if (term.kind == "category")
        {
            const auto dot = term.slug.find ('.');
            const std::string top = dot == std::string::npos ? std::string() : term.slug.substr (0, dot);
            const std::string label = dot == std::string::npos ? capitalised (shortName (term))
                                    : (topNames.count (top) ? topNames[top] : capitalised (top)) + " \xE2\x80\xBA " + capitalised (shortName (term));
            if (term.depth <= 1) categories.push_back ({ term.slug, label });
        }
        else if (term.kind == "genre") genres.push_back ({ term.slug, capitalised (term.name) });
    }
    auto bySlug = [] (const auto& x, const auto& y) { return x.first < y.first; };
    std::sort (categories.begin(), categories.end(), bySlug);
    categories.erase (std::unique (categories.begin(), categories.end()), categories.end());
    std::sort (genres.begin(), genres.end(), [] (const auto& x, const auto& y) { return x.second < y.second; });
    genres.erase (std::unique (genres.begin(), genres.end()), genres.end());
    libraries = model.libraries();      // SV-R26: no disk on the message thread

    styleEditor (name, true);
    name.setText (utf8 (setup.name), false);
    name.onTextChange = [this] { error.clear(); repaint(); };
    name.onReturnKey = [this] { commit(); };
    addAndMakeVisible (name);

    // Where it goes: the top level, or a group, folder or song project (the kinds that can hold one).
    styleCombo (parent);
    parent.addItem ("Top level", 1);
    parentIds.push_back (std::nullopt);
    placeIcons.push_back ({});
    auto& o = model.organisation();
    std::function<void (std::optional<virt::NodeId>, int)> walk = [&] (std::optional<virt::NodeId> at, int depth)
    {
        auto kids = o.children (at);
        if (! kids) return;
        for (auto id : *kids)
        {
            auto info = o.node (id);
            if (! info) continue;
            const bool holds = info->kind == virt::NodeKind::group || info->kind == virt::NodeKind::folder || info->kind == virt::NodeKind::songProject;
            if (! holds) continue;
            auto label = o.label (id);
            const std::string text = std::string ((std::size_t) depth * 4, ' ') + (label ? label->display() : info->name);
            parentIds.push_back (id.value);
            PlaceIcon pi;
            if (info->icon && info->icon->kind == virt::IconRef::Kind::custom) pi.custom = (model.iconFolder() / (info->icon->key + ".png")).string();
            else pi.key = info->icon ? info->icon->key
                                     : info->kind == virt::NodeKind::group ? std::string ("ui.group")
                                     : info->kind == virt::NodeKind::songProject ? std::string ("ui.song-project") : std::string ("ui.folder");
            if (info->colour) pi.colour = juce::Colour::fromString ("ff" + utf8 (info->colour->substr (1)));
            placeIcons.push_back (pi);
            juce::PopupMenu::Item item (utf8 (text));
            item.itemID = (int) parentIds.size();
            item.image = placeIconDrawable (pi);
            parent.getRootMenu()->addItem (std::move (item));
            walk (id, depth + 1);
        }
    };
    walk (std::nullopt, 0);
    {
        int selectedId = 1;
        for (std::size_t i = 0; i < parentIds.size(); ++i) if (parentIds[i] == setup.parent) selectedId = (int) i + 1;
        parent.setSelectedId (selectedId, juce::dontSendNotification);
    }
    addAndMakeVisible (parent);
    {
        auto view = std::make_unique<PlaceIconView>();
        view->draw = [this] (juce::Graphics& g)
        {
            const int i = parent.getSelectedId() - 1;
            if (i >= 0 && i < (int) placeIcons.size()) drawPlaceIcon (g, placeIcons[(std::size_t) i], { 0, 0, 18, 18 });
        };
        placeIcon = std::move (view);
        addAndMakeVisible (*placeIcon);          // after the box: drawn over it
    }
    parent.onChange = [this] { layoutPlaceIcon(); };

    // D-38: All or Any, inside the heading's sentence ("Samples that match all of these rules").
    styleCombo (match);
    match.addItem ("all", 1);
    match.addItem ("any", 2);
    match.setSelectedId (base.match == search::SmartQuery::Match::any ? 2 : 1, juce::dontSendNotification);
    match.onChange = [this] { rulesChanged(); };
    match.setTooltip ("All: a sample must match every rule. Any: a sample that matches at least one rule is included.");
    addAndMakeVisible (match);

    colourButton.onClick = [this] { chooseColour(); };
    addRuleButton.onClick = [this]
    {
        juce::PopupMenu menu;
        std::set<int> used;
        for (auto& r : rules) used.insert ((int) r->field);
        for (int f = 0; f < 7; ++f) menu.addItem (f + 1, fieldNames[f], repeatable (f) || ! used.count (f));
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addRuleButton), [this] (int r) { if (r > 0) addRule ((Field) (r - 1)); });
    };
    fromSearchButton.onClick = [this] { addRulesFromCurrentSearch(); };
    fromSearchButton.setEnabled (model.queryText().trim().isNotEmpty());
    fromSearchButton.setTooltip ("Adds the words and filters typed in the search field as rules.");
    openAsSearch.onClick = [this] { model.showSmartQuery (query(), name.getText().trim().isEmpty() ? std::string ("Smart folder rules") : name.getText().trim().toStdString()); close(); };
    cancel.onClick = [this] { close(); };
    create.setButtonText (setup.existing ? "Save" : "Create smart folder");
    create.onClick = [this] { commit(); };
    for (auto* b : { &colourButton, &addRuleButton, &fromSearchButton, &openAsSearch, &cancel, &create }) addAndMakeVisible (b);
    if (colour) colourButton.iconTint = juce::Colour::fromString ("ff" + colour->substr (1));

    loadRules (base);
}

SmartFolderEditor::~SmartFolderEditor()
{
    ++*generation;            // a preview still running is dropped when it ends
    stopTimer();
    juce::Desktop::getInstance().removeFocusChangeListener (this);
}

SmartFolderEditor* SmartFolderEditor::show (juce::Component& owner, AppModel& model, Setup setup)
{
    auto* editor = new SmartFolderEditor (model, std::move (setup));
    editor->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (editor);
    editor->layoutPlaceIcon();                   // the box's label is new once the editor is in the window's look
    editor->onClose = [safe = juce::Component::SafePointer<SmartFolderEditor> (editor)]   // closed twice before this runs: deleted once
    {
        juce::MessageManager::callAsync ([safe] { delete safe.getComponent(); });
    };
    editor->name.grabKeyboardFocus();
    return editor;
}

SmartFolderEditor::Setup SmartFolderEditor::forNew (AppModel& model, std::optional<std::int64_t> parent)
{
    Setup s;
    s.parent = parent;
    s.name = "New smart folder";
    // The current search as rules: its words, and the categories, genres, tempo and note it recognised.
    const auto text = model.queryText().trim().toStdString();
    if (! text.empty())
    {
        // SV-BETA-013: as the search field reads it now (its mode, and without the filters removed there).
        s.query = search::storedForm (model.vocabulary(), s.query, model.typedQuery());
    }
    return s;
}

std::optional<SmartFolderEditor::Setup> SmartFolderEditor::forExisting (AppModel& model, std::int64_t node)
{
    auto& o = model.organisation();
    auto info = o.node (virt::NodeId { node });
    auto q = o.smartQuery (virt::NodeId { node });
    if (! info || ! q) return std::nullopt;
    Setup s;
    s.existing = node;
    if (info->parent) s.parent = info->parent->value;
    s.name = info->name;
    s.query = *q;
    s.colour = info->colour;
    if (info->icon) s.iconId = info->icon->id;
    return s;
}

void SmartFolderEditor::setRuleField (Rule& r, Field f)
{
    r.field = f;
    for (auto* c : std::initializer_list<juce::Component*> { &r.valueBox, &r.a, &r.b, &r.stars }) { removeChildComponent (c); c->setVisible (false); }
    r.valueBox.clear (juce::dontSendNotification);
    r.valueKeys.clear();
    r.a.setText ({}, false);
    r.b.setText ({}, false);
    r.stars.rating = 0;
    r.opBox.clear (juce::dontSendNotification);
    r.opBox.addItem (operatorNames[(int) f], 1);
    r.opBox.setSelectedId (1, juce::dontSendNotification);
    r.fieldBox.setSelectedId ((int) f + 1, juce::dontSendNotification);
    auto addValues = [&] (const std::vector<std::pair<std::string, std::string>>& items, const juce::String& prompt)
    {
        for (std::size_t i = 0; i < items.size(); ++i) { r.valueBox.addItem (utf8 (items[i].second), (int) i + 1); r.valueKeys.push_back (items[i].first); }
        r.valueBox.setTextWhenNothingSelected (prompt);
        addAndMakeVisible (r.valueBox);
    };
    switch (f)
    {
        case Field::category: addValues (categories, "Choose a category"); break;
        case Field::genre: addValues (genres, "Choose a genre"); break;
        case Field::note:
        {
            std::vector<std::pair<std::string, std::string>> notes;
            for (int pc = 0; pc < 12; ++pc) notes.push_back ({ std::to_string (pc), std::string (noteNames[pc]) + " (any octave)" });
            addValues (notes, "Choose a note");
            break;
        }
        case Field::where:
        {
            std::vector<std::pair<std::string, std::string>> places { { "", "All libraries" } };
            for (auto& l : libraries) places.push_back ({ l.uuid, l.name + (l.online ? "" : " (offline)") });
            if (base.libraryUuid && base.folderRelPath)
                for (auto& l : libraries) if (l.uuid == *base.libraryUuid) places.push_back ({ l.uuid + "/" + *base.folderRelPath, l.name + " \xE2\x80\xBA " + *base.folderRelPath });
            addValues (places, "All libraries");
            r.valueBox.setSelectedId (1, juce::dontSendNotification);
            break;
        }
        case Field::tempo:
            addAndMakeVisible (r.a);
            addAndMakeVisible (r.b);
            r.a.setTextToShowWhenEmpty ("from", theme().colour (C::ink3));
            r.b.setTextToShowWhenEmpty ("to", theme().colour (C::ink3));
            r.a.setInputRestrictions (6, "0123456789.");
            r.b.setInputRestrictions (6, "0123456789.");
            break;
        case Field::words:
            addAndMakeVisible (r.a);
            r.a.setInputRestrictions (0);
            r.a.setTextToShowWhenEmpty ({}, theme().colour (C::ink3));
            break;
        case Field::rating: addAndMakeVisible (r.stars); break;
    }
}

void SmartFolderEditor::addRule (Field f)
{
    auto r = std::make_unique<Rule>();
    auto* rule = r.get();
    styleCombo (rule->fieldBox);
    styleCombo (rule->opBox);
    styleCombo (rule->valueBox);
    for (int i = 0; i < 7; ++i) rule->fieldBox.addItem (fieldNames[i], i + 1);
    styleEditor (rule->a);
    styleEditor (rule->b);
    rule->remove.remove = true;
    rule->remove.setTooltip ("Remove this rule");
    addAndMakeVisible (rule->fieldBox);
    addAndMakeVisible (rule->opBox);
    addAndMakeVisible (rule->remove);
    rule->fieldBox.onChange = [this, rule]
    {
        const int f2 = rule->fieldBox.getSelectedId() - 1;
        if (f2 < 0 || (Field) f2 == rule->field) return;
        // A rule that can appear once moves the earlier row instead of repeating it.
        if (! repeatable (f2))
            for (auto& other : rules)
                if (other.get() != rule && (int) other->field == f2) { rule->fieldBox.setSelectedId ((int) rule->field + 1, juce::dontSendNotification); return; }
        setRuleField (*rule, (Field) f2);
        layoutRules();
        rulesChanged();
    };
    rule->valueBox.onChange = [this] { rulesChanged(); };
    rule->a.onTextChange = [this] { rulesChanged(); };
    rule->b.onTextChange = [this] { rulesChanged(); };
    rule->stars.onChange = [this] { rulesChanged(); };
    rule->remove.onClick = [this, rule]
    {
        // The button belongs to the rule: remove it after its click has finished, never inside it.
        juce::Component::SafePointer<SmartFolderEditor> self (this);
        juce::MessageManager::callAsync ([self, rule]
        {
            if (self == nullptr) return;
            for (auto* c : std::initializer_list<juce::Component*> { &rule->fieldBox, &rule->opBox, &rule->valueBox, &rule->a, &rule->b, &rule->stars, &rule->remove })
                self->removeChildComponent (c);
            auto& list = self->rules;
            list.erase (std::remove_if (list.begin(), list.end(), [rule] (auto& x) { return x.get() == rule; }), list.end());
            self->layoutRules();
            self->rulesChanged();
        });
    };
    setRuleField (*rule, f);
    rules.push_back (std::move (r));
    layoutRules();
    rulesChanged();
}

void SmartFolderEditor::addRuleRow (const juce::String& field)
{
    for (int f = 0; f < 7; ++f) if (field == fieldNames[f]) addRule ((Field) f);
}

void SmartFolderEditor::loadRules (const search::SmartQuery& q)
{
    auto select = [] (Rule& r, const std::string& key) { for (std::size_t i = 0; i < r.valueKeys.size(); ++i) if (r.valueKeys[i] == key) r.valueBox.setSelectedId ((int) i + 1, juce::dontSendNotification); };
    for (auto& slug : q.categories) { addRule (Field::category); select (*rules.back(), slug); }
    if (q.bpmMin || q.bpmMax)
    {
        addRule (Field::tempo);
        if (q.bpmMin) rules.back()->a.setText (number (*q.bpmMin), false);
        if (q.bpmMax) rules.back()->b.setText (number (*q.bpmMax), false);
    }
    if (q.pitchClass) { addRule (Field::note); select (*rules.back(), std::to_string (*q.pitchClass)); }
    for (auto& slug : q.genres) { addRule (Field::genre); select (*rules.back(), slug); }
    if (q.minRating) { addRule (Field::rating); rules.back()->stars.rating = *q.minRating; }
    if (! trim (q.text).empty()) { addRule (Field::words); rules.back()->a.setText (utf8 (q.text), false); }
    if (q.libraryUuid) { addRule (Field::where); select (*rules.back(), *q.libraryUuid + (q.folderRelPath ? "/" + *q.folderRelPath : std::string())); }
    if (rules.empty()) addRule (Field::category);
    rulesChanged();
}

search::SmartQuery SmartFolderEditor::query() const
{
    auto q = base;
    q.text.clear();
    q.categories.clear();
    q.genres.clear();
    q.bpmMin.reset(); q.bpmMax.reset(); q.pitchClass.reset(); q.minRating.reset();
    q.libraryUuid.reset(); q.folderRelPath.reset();
    for (auto& r : rules)
    {
        const int item = r->valueBox.getSelectedId() - 1;
        const std::string key = item >= 0 && item < (int) r->valueKeys.size() ? r->valueKeys[(std::size_t) item] : std::string();
        switch (r->field)
        {
            case Field::category: if (! key.empty()) q.categories.push_back (key); break;
            case Field::genre: if (! key.empty()) q.genres.push_back (key); break;
            case Field::note: if (! key.empty()) q.pitchClass = std::stoi (key); break;
            case Field::tempo:
                if (r->a.getText().trim().isNotEmpty()) q.bpmMin = r->a.getText().getDoubleValue();
                if (r->b.getText().trim().isNotEmpty()) q.bpmMax = r->b.getText().getDoubleValue();
                break;
            case Field::rating: if (r->stars.rating > 0) q.minRating = r->stars.rating; break;
            case Field::words: q.text = trim (r->a.getText().toStdString()); break;
            case Field::where:
                if (const auto slash = key.find ('/'); slash != std::string::npos) { q.libraryUuid = key.substr (0, slash); q.folderRelPath = key.substr (slash + 1); }
                else if (! key.empty()) q.libraryUuid = key;
                break;
        }
    }
    // SV-BETA-013: new words are read as the search field reads them; the words the rules came with keep their meaning.
    if (q.text != base.text)
    {
        q.textExact = false;
        if (! search::readsTheSame (model.vocabulary(), q.text)) q = search::storedForm (model.vocabulary(), q, search::parseTyped (model.vocabulary(), q.text));
    }
    q.match = match.getSelectedId() == 2 ? search::SmartQuery::Match::any : search::SmartQuery::Match::all;
    return q;
}

void SmartFolderEditor::setMatch (search::SmartQuery::Match m)
{
    match.setSelectedId (m == search::SmartQuery::Match::any ? 2 : 1, juce::sendNotificationSync);
}

void SmartFolderEditor::addRulesFromCurrentSearch()
{
    const auto extra = forNew (model, setup.parent).query;
    auto current = query();
    // Words are joined; filters are added as rules (a tempo, note or rating already set is replaced).
    auto merged = current;
    if (! trim (extra.text).empty()) merged.text = trim (current.text + " " + extra.text);
    for (auto& c : extra.categories) if (std::find (merged.categories.begin(), merged.categories.end(), c) == merged.categories.end()) merged.categories.push_back (c);
    for (auto& g : extra.genres) if (std::find (merged.genres.begin(), merged.genres.end(), g) == merged.genres.end()) merged.genres.push_back (g);
    if (extra.bpmMin || extra.bpmMax) { merged.bpmMin = extra.bpmMin; merged.bpmMax = extra.bpmMax; }
    if (extra.pitchClass) merged.pitchClass = extra.pitchClass;
    if (extra.minRating) merged.minRating = extra.minRating;
    for (auto& r : rules)
        for (auto* c : std::initializer_list<juce::Component*> { &r->fieldBox, &r->opBox, &r->valueBox, &r->a, &r->b, &r->stars, &r->remove })
            removeChildComponent (c);
    rules.clear();
    base.libraryUuid = merged.libraryUuid;
    base.folderRelPath = merged.folderRelPath;
    loadRules (merged);
}

void SmartFolderEditor::chooseColour()
{
    // Screen 03's popover for the smart folder being made or edited (D-51; screen 05 deviation 6): the colour and
    // icon are chosen now and applied with Create (or Save), in its one undo step.
    auto* owner = getParentComponent();
    if (owner == nullptr) return;
    const auto anchor = owner->getLocalArea (this, colourButton.getBounds());
    juce::Component::SafePointer<SmartFolderEditor> self (this);
    ColourIconPopover::showForNew (*owner, model, anchor, name.getText().trim().toStdString(), "smart folder", colour, iconId,
                                   [self] (std::optional<std::string> c, std::optional<std::int64_t> icon)
    {
        if (self == nullptr) return;
        self->colour = c;
        self->iconId = icon;
        self->iconChosen = true;
        if (c) self->colourButton.iconTint = juce::Colour::fromString ("ff" + juce::String (c->substr (1))); else self->colourButton.iconTint.reset();
        self->colourButton.repaint();
    });
}

void SmartFolderEditor::rulesChanged()
{
    error.clear();
    previewPending = true;
    if (synchronous) refreshPreview();
    else startTimer (250);           // the count follows typing, a quarter of a second after it stops
    repaint();
}

void SmartFolderEditor::timerCallback()
{
    stopTimer();
    refreshPreview();
}

void SmartFolderEditor::refreshPreview()
{
    const auto q = query();
    const int mine = ++*generation;
    if (synchronous)
    {
        StallScope scope ("smart folder preview (screenshot)");
        preview = computeSmartPreview (model.database(), q);
        previewPending = false;
        repaint();
        return;
    }
    // SV-R26: counted on a worker with its own read-only connection; a newer change drops this result.
    auto gen = generation;
    juce::Component::SafePointer<SmartFolderEditor> self (this);
    // A newer change or a closed editor stops this preview at once (QueryInterrupt), so nothing waits for it.
    model.startBackgroundJob ([q, gen, mine, self] (db::Database& conn)
    {
        SmartPreview p;
        try
        {
            search::QueryInterrupt interrupt (conn, [gen, mine] { return gen->load() != mine; });
            p = computeSmartPreview (conn, q);
        }
        catch (const std::exception& e)
        {
            if (gen->load() != mine) return;
            p.problem = std::string ("the count could not be made (") + e.what() + ")";
        }
        juce::MessageManager::callAsync ([p = std::move (p), gen, mine, self]() mutable
        {
            if (self == nullptr || gen->load() != mine) return;
            self->preview = std::move (p);
            self->previewPending = false;
            self->repaint();
        });
    });
}

void SmartFolderEditor::commit()
{
    const auto n = trim (name.getText().toStdString());
    if (n.empty()) { error = "Give the smart folder a name."; name.grabKeyboardFocus(); repaint(); return; }
    const auto sel = parent.getSelectedId() - 1;
    const auto where = sel >= 0 && sel < (int) parentIds.size() ? parentIds[(std::size_t) sel] : std::nullopt;
    const auto q = query();
    std::string why;
    if (setup.existing)
    {
        if (! model.updateSmartFolder (*setup.existing, n, where, q, colour, why, iconChosen, iconId)) { error = why; repaint(); return; }
    }
    else
    {
        auto id = model.createSmartFolder (n, where, q, colour, why, iconId);
        if (! id) { error = why; repaint(); return; }
        Source s;
        s.kind = SourceKind::smart;
        s.nodeId = *id;
        s.label = n;
        s.smartText = q.text;
        model.setSource (s);
    }
    close();
}

void SmartFolderEditor::close()
{
    ++*generation;
    stopTimer();
    setVisible (false);
    if (onClose) onClose();
}

bool SmartFolderEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return true;            // a dialogue: keys do not reach the window behind it
}

void SmartFolderEditor::mouseUp (const juce::MouseEvent&) {}   // clicks on the scrim do nothing

juce::Rectangle<int> SmartFolderEditor::dialogBounds() const
{
    // As drawn at 1600 x 1000: centred across, 92 px from the top (8 px above the centre).
    const int w = std::min (dlgW, getWidth() - 24), h = std::min (dlgH, getHeight() - 24);
    return { (getWidth() - w) / 2, std::max (12, (getHeight() - h) / 2 - 8), w, h };
}

juce::Rectangle<float> SmartFolderEditor::fieldFrame (const juce::Component& c) const { return c.getBounds().toFloat(); }

void SmartFolderEditor::layoutPlaceIcon()
{
    if (! placeIcon) return;
    const int i = parent.getSelectedId() - 1;
    const bool icon = i >= 0 && i < (int) placeIcons.size() && (! placeIcons[(std::size_t) i].key.empty() || ! placeIcons[(std::size_t) i].custom.empty());
    placeIcon->setBounds (parent.getX() + 10, parent.getY() + (parent.getHeight() - 18) / 2, 18, 18);
    placeIcon->setVisible (icon);
    placeIcon->repaint();
    // The box's text starts after the icon (the label is the box's own child; JUCE makes a new one when the look
    // changes, so this runs again then).
    for (auto* c : parent.getChildren())
        if (auto* l = dynamic_cast<juce::Label*> (c))
        {
            const juce::BorderSize<int> border (1, icon ? 34 : 5, 1, 5);
            if (l->getBorderSize() != border) l->setBorderSize (border);
        }
}

bool SmartFolderEditor::placeIconShown() const
{
    if (! placeIcon || ! placeIcon->isVisible()) return false;
    for (auto* c : parent.getChildren())
        if (auto* l = dynamic_cast<juce::Label*> (c)) return l->getBorderSize().getLeft() >= 28;
    return false;
}

int SmartFolderEditor::placesWithIcons() const
{
    int n = 0;
    for (juce::PopupMenu::MenuItemIterator it (*const_cast<juce::ComboBox&> (parent).getRootMenu()); it.next();)
        if (it.getItem().image != nullptr) ++n;
    return n;
}

void SmartFolderEditor::lookAndFeelChanged()
{
    juce::Component::SafePointer<SmartFolderEditor> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) self->layoutPlaceIcon(); });
}

void SmartFolderEditor::resized()
{
    const auto d = dialogBounds();
    const int lx = d.getX() + padX, fx = lx + labelW + colGap;
    const int leftRight = d.getRight() - rightW - padX;
    const int y0 = d.getY() + headerH + padTop;
    name.setBounds (fx, y0, leftRight - fx, fieldH);
    parent.setBounds (fx, y0 + fieldH + 12, 290, fieldH);
    layoutPlaceIcon();
    colourButton.setBounds (parent.getRight() + 10, parent.getY(), colourButton.idealWidth(), fieldH);
    rulesTop = parent.getBottom() + 16 + 4 + 20 + 10;
    // The All/Any choice sits in the heading's sentence, after "Samples that match".
    const auto hf = theme().fontPx (15, Weight::bold);
    const int mx = lx + juce::roundToInt (textWidth (hf, "Samples that match")) + 6;
    match.setBounds (mx, rulesTop - 10 - 20 - 4, 70, 28);
    layoutRules();
    const int fy = d.getBottom() - footerH + (footerH - fieldH) / 2;
    openAsSearch.setBounds (d.getX() + 20, fy, openAsSearch.idealWidth(), fieldH);
    create.setBounds (d.getRight() - 20 - create.idealWidth(), fy, create.idealWidth(), fieldH);
    cancel.setBounds (create.getX() - 10 - cancel.idealWidth(), fy, cancel.idealWidth(), fieldH);
}

void SmartFolderEditor::layoutRules()
{
    const auto d = dialogBounds();
    const int lx = d.getX() + padX;
    const int width = dlgW - rightW - 2 * padX;
    int y = rulesTop;
    for (auto& r : rules)
    {
        int x = lx;
        r->fieldBox.setBounds (x, y, fieldW1, fieldH); x += fieldW1 + ruleGap;
        r->opBox.setBounds (x, y, fieldW2, fieldH); x += fieldW2 + ruleGap;
        const int valueW = width - fieldW1 - fieldW2 - removeW - 3 * ruleGap;
        switch (r->field)
        {
            case Field::tempo:
                r->a.setBounds (x, y, 80, fieldH);
                r->b.setBounds (x + 80 + 8 + juce::roundToInt (textWidth (theme().fontPx (15), "and")) + 8, y, 80, fieldH);
                break;
            case Field::words: r->a.setBounds (x, y, valueW, fieldH); break;
            case Field::rating: r->stars.setBounds (x, y, valueW, fieldH); break;
            default: r->valueBox.setBounds (x, y, valueW, fieldH); break;
        }
        r->remove.setBounds (lx + width - removeW, y, removeW, fieldH);
        y += rulePitch;
    }
    rulesBottom = y - ruleGap;
    const int by = rulesBottom + ruleGap;
    addRuleButton.setBounds (lx, by, addRuleButton.idealWidth(), fieldH);
    fromSearchButton.setBounds (addRuleButton.getRight() + 10, by, fromSearchButton.idealWidth(), fieldH);
    addRuleButton.setEnabled (true);
    repaint();
}

void SmartFolderEditor::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::scrim));
    const auto d = dialogBounds().toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.6f), 60, { 0, 24 }).drawForRectangle (g, d.toNearestInt());
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (d, 12);
    // The preview column on the base colour, its left border, the header's and the footer's lines.
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip;
        clip.addRoundedRectangle (d, 12);
        g.reduceClipRegion (clip);
        g.setColour (t.colour (C::base));
        g.fillRect (d.getRight() - (float) rightW, d.getY() + (float) headerH, (float) rightW, d.getHeight() - (float) headerH - (float) footerH);
        g.setColour (t.colour (C::line));
        g.fillRect (d.getRight() - (float) rightW - 1, d.getY() + (float) headerH, 1.0f, d.getHeight() - (float) headerH - (float) footerH);
        g.fillRect (d.getX(), d.getY() + (float) headerH - 1, d.getWidth(), 1.0f);
        g.fillRect (d.getX(), d.getBottom() - (float) footerH, d.getWidth(), 1.0f);
    }
    g.setColour (t.colour (C::line));
    g.drawRoundedRectangle (d.reduced (0.5f), 12, 1);

    // Header: icon, title, and what a smart folder is.
    {
        const float cy = d.getY() + (float) headerH / 2;
        t.drawIcon (g, "ui.smart", { d.getX() + 20, cy - 11, 22, 22 }, t.colour (C::sel));
        const auto tf = t.fontPx (18, Weight::bold);
        const juce::String title = setup.existing ? "Edit smart folder" : "New smart folder";
        g.setColour (t.colour (C::ink));
        g.setFont (tf);
        const float tx = d.getX() + 20 + 22 + 12;
        g.drawText (title, juce::Rectangle<float> (tx, d.getY(), 400, (float) headerH), juce::Justification::centredLeft);
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (15, Weight::medium));
        g.drawText (juce::String::fromUTF8 ("\xE2\x80\x94 fills itself from rules; nothing is copied or moved"),
                    juce::Rectangle<float> (tx + textWidth (tf, title) + 12, d.getY(), 600, (float) headerH), juce::Justification::centredLeft);
    }

    const float lx = d.getX() + (float) padX;
    const float width = (float) (dlgW - rightW - 2 * padX);
    // Labels and the frames of the text fields (the editors inside are transparent).
    g.setFont (t.fontPx (15, Weight::semibold));
    g.setColour (t.colour (C::ink2));
    g.drawText ("Name", juce::Rectangle<float> (lx, (float) name.getY(), (float) labelW, (float) fieldH), juce::Justification::centredLeft);
    g.drawText ("Put it in", juce::Rectangle<float> (lx, (float) parent.getY(), (float) labelW, (float) fieldH), juce::Justification::centredLeft);
    drawFieldBox (g, fieldFrame (name), name.hasKeyboardFocus (true) || nameFocusDrawn);
    for (auto& r : rules)
    {
        for (auto* e : { &r->a, &r->b }) if (e->isVisible()) drawFieldBox (g, fieldFrame (*e), e->hasKeyboardFocus (true));
        if (r->stars.isVisible()) drawFieldBox (g, fieldFrame (r->stars), false);
        if (r->field == Field::tempo)
        {
            g.setFont (t.fontPx (15));
            g.setColour (t.colour (C::ink));
            const float ay = (float) r->a.getY();
            g.drawText ("and", juce::Rectangle<float> ((float) r->a.getRight() + 8, ay, 40, (float) fieldH), juce::Justification::centredLeft);
            g.drawText ("BPM", juce::Rectangle<float> ((float) r->b.getRight() + 10, ay, 60, (float) fieldH), juce::Justification::centredLeft);
        }
        if (r->field == Field::words)
        {
            g.setFont (t.fontPx (14));
            g.setColour (t.colour (C::ink3));
            g.drawText ("names, folders, tags, notes", r->a.getBounds().toFloat().withTrimmedRight (10), juce::Justification::centredRight);
        }
    }

    // "Samples that match [all|any] of these rules"
    const auto hf = t.fontPx (15, Weight::bold);
    g.setFont (hf);
    g.setColour (t.colour (C::ink));
    const float hy = (float) rulesTop - 10 - 20;
    g.drawText ("Samples that match", juce::Rectangle<float> (lx, hy, 300, 20), juce::Justification::centredLeft);
    g.drawText ("of these rules", juce::Rectangle<float> ((float) match.getRight() + 6, hy, 300, 20), juce::Justification::centredLeft);

    // "The same as searching for": the words in bold, then the search bar's chips.
    const auto q = query();
    const float eqTitle = (float) addRuleButton.getBottom() + 18;
    g.drawText (q.match == search::SmartQuery::Match::any ? "The same as any of these searches" : "The same as searching for",
                juce::Rectangle<float> (lx, eqTitle, width, 20), juce::Justification::centredLeft);
    std::vector<Chip> chips;
    if (! trim (q.text).empty()) chips.push_back ({ utf8 (q.text), C::ink, C::ink, true });
    for (auto& slug : q.categories)
    {
        juce::String label = utf8 (slug);
        for (auto& [s, l] : categories) if (s == slug) label = utf8 (l);
        chips.push_back ({ label, C::chipCategoryBg, C::chipCategoryInk });
    }
    if (q.bpmMin || q.bpmMax)
        chips.push_back ({ q.bpmMin && q.bpmMax ? "Tempo " + number (*q.bpmMin) + juce::String::fromUTF8 ("\xE2\x80\x93") + number (*q.bpmMax)
                           : q.bpmMin ? "Tempo " + number (*q.bpmMin) + "+" : "Tempo up to " + number (*q.bpmMax), C::chipTempoBg, C::chipTempoInk });
    if (q.pitchClass) chips.push_back ({ juce::String ("Note: ") + noteNames[*q.pitchClass % 12], C::chipNoteBg, C::chipNoteInk });
    for (auto& slug : q.genres)
    {
        juce::String label = utf8 (slug);
        for (auto& [s, l] : genres) if (s == slug) label = utf8 (l);
        chips.push_back ({ "Genre: " + label, C::chipGenreBg, C::chipGenreInk });
    }
    if (q.minRating) chips.push_back ({ juce::String::fromUTF8 ("\xE2\x98\x85 ") + juce::String (*q.minRating) + "+", C::chipTempoBg, C::chipTempoInk });
    if (q.libraryUuid)
        for (auto& l : libraries)
            if (l.uuid == *q.libraryUuid) chips.push_back ({ "In: " + utf8 (l.name) + (q.folderRelPath ? juce::String::fromUTF8 (" \xE2\x80\xBA ") + utf8 (*q.folderRelPath) : juce::String()), C::chipCategoryBg, C::chipCategoryInk });
    // Laid out first, so the box takes as many 26 px lines as the chips need (one, as drawn, for All); an
    // "or" (Any) stays with the chip after it.
    const auto cf = t.fontPx (14, Weight::semibold);
    const auto qf = t.fontPx (15, Weight::semibold);
    const auto orFont = t.fontPx (14);
    const bool anyMatch = q.match == search::SmartQuery::Match::any;
    struct Placed { const Chip* chip; float x, w; int line; bool withOr; };
    std::vector<Placed> placed;
    {
        const float left = lx + 13, right = lx + width - 12;
        float x = left;
        int line = 0;
        for (std::size_t i = 0; i < chips.size(); ++i)
        {
            const auto& c = chips[i];
            const bool withOr = i > 0 && anyMatch;
            const float w = c.words ? textWidth (qf, c.text) + 4 : pillWidth (c.text, cf, 10);
            const float unit = (withOr ? 28.0f : 0.0f) + w;
            if (x + unit > right && x > left) { x = left; ++line; }
            placed.push_back ({ &c, x + (withOr ? 28.0f : 0.0f), w, line, withOr });
            x += unit + 8 + (c.words ? 4.0f : 0.0f);
        }
    }
    const int lines = placed.empty() ? 1 : placed.back().line + 1;
    const auto eq = juce::Rectangle<float> (lx, eqTitle + 20 + 10, width, 22.0f + 26.0f * (float) lines + 8.0f * (float) (lines - 1));
    g.setColour (t.colour (C::well));
    g.fillRoundedRectangle (eq, 8);
    g.setColour (t.colour (C::line));
    g.drawRoundedRectangle (eq.reduced (0.5f), 8, 1);
    for (auto& p : placed)
    {
        const float cy = eq.getY() + 11 + 13 + (float) p.line * 34.0f;
        if (p.withOr)
        {
            g.setFont (orFont);
            g.setColour (t.colour (C::ink3));
            g.drawText ("or", juce::Rectangle<float> (p.x - 28, cy - 10, 20, 20), juce::Justification::centred);
        }
        if (p.chip->words)
        {
            g.setFont (qf);
            g.setColour (t.colour (C::ink));
            g.drawText (p.chip->text, juce::Rectangle<float> (p.x, cy - 10, p.w + 2, 20), juce::Justification::centredLeft);
        }
        else drawPill (g, { p.x, cy - 13, p.w, 26 }, p.chip->text, t.colour (p.chip->bg), t.colour (p.chip->ink), cf);
    }
    if (chips.empty())
    {
        g.setFont (t.fontPx (14.5f));
        g.setColour (t.colour (C::ink3));
        g.drawText ("No rules yet: every sample matches.", eq.reduced (12, 0), juce::Justification::centredLeft);
    }
    g.setFont (t.fontPx (14.5f));
    g.setColour (t.colour (C::ink2));
    const juce::String place = model.groupsBelow() ? "Collections tab" : "sidebar";
    const juce::String note = q.match == search::SmartQuery::Match::any
        ? "A smart folder is a saved search shown in the " + place + ". With \"any\", it holds every sample that matches at least one rule, and updates as your libraries change."
        : "A smart folder is a saved search shown in the " + place + ". It always gives the same results as this search, and updates as your libraries change.";
    g.drawFittedText (note, juce::Rectangle<float> (lx, eq.getBottom() + 10, width, 44).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);

    // The preview column: the live count, offline matches, the first results.
    const float rx = d.getRight() - (float) rightW + 20;
    float y = d.getY() + (float) headerH + (float) padTop;
    g.setFont (t.fontPx (14.5f));
    g.setColour (t.colour (C::ink2));
    g.drawText ("Matches now", juce::Rectangle<float> (rx, y, 360, 20), juce::Justification::centredLeft);
    y += 20;
    g.setFont (t.fontPx (28, Weight::bold));
    g.setColour (t.colour (C::ink));
    const juce::String big = ! preview.problem.empty() ? juce::String ("No count")
                           : withThousands (preview.count) + (preview.count == 1 ? " sample" : " samples");
    g.drawText (big, juce::Rectangle<float> (rx, y, 360, 34), juce::Justification::centredLeft);
    if (previewPending)
    {
        g.setFont (t.fontPx (14));
        g.setColour (t.colour (C::ink3));
        g.drawText (juce::String::fromUTF8 ("counting\xE2\x80\xA6"), juce::Rectangle<float> (rx + textWidth (t.fontPx (28, Weight::bold), big) + 10, y, 120, 34), juce::Justification::centredLeft);
    }
    y += 34 + 4;
    g.setFont (t.fontPx (14.5f));
    float noteHeight = 20;               // one line; a longer note (several offline libraries) wraps and pushes the list down
    if (! preview.problem.empty())
    {
        g.setColour (t.colour (C::coral));
        g.drawFittedText (utf8 ("A rule cannot be used here: " + preview.problem), juce::Rectangle<float> (rx, y, 350, 44).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        noteHeight = 44;
    }
    else if (preview.offline > 0)
    {
        // "3 of them are on Archive HDD, which is offline." with the library's name in bold.
        juce::AttributedString s;
        const auto reg = t.fontPx (14.5f), bold = t.fontPx (14.5f, Weight::bold);
        s.append (withThousands (preview.offline) + (preview.offline == 1 ? " of them is on " : " of them are on "), reg, t.colour (C::ink2));
        for (std::size_t i = 0; i < preview.offlineLibraries.size(); ++i)
        {
            if (i > 0) s.append (i + 1 == preview.offlineLibraries.size() ? " and " : ", ", reg, t.colour (C::ink2));
            s.append (utf8 (preview.offlineLibraries[i]), bold, t.colour (C::ink));
        }
        s.append (preview.offlineLibraries.size() > 1 ? ", which are offline." : ", which is offline.", reg, t.colour (C::ink2));
        s.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout layout;
        layout.createLayout (s, 356);
        layout.draw (g, { rx, y, 356, layout.getHeight() });
        noteHeight = std::max (noteHeight, std::ceil (layout.getHeight()));
    }
    y += noteHeight + 14;
    const bool c4 = model.c4IsMiddleC();
    const float bpmRight = d.getRight() - 6, noteRight = bpmRight - 66;
    for (auto& row : preview.first)
    {
        const auto r = juce::Rectangle<float> (rx, y, bpmRight - rx, 32);
        g.setColour (t.colour (C::line).withAlpha (0.5f));
        g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1.0f);
        g.setFont (t.fontPx (14.5f));
        g.setColour (row.libraryOnline ? t.colour (C::ink) : t.colour (C::ink3));
        g.drawText (utf8 (row.filename), juce::Rectangle<float> (rx + 6, y, noteRight - 44 - rx - 6, 32), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink2));
        const juce::String noteText = row.rootMidi ? juce::String (midiNoteName (*row.rootMidi, c4 ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC))
                                    : row.pitchClassOnly ? juce::String (noteNames[*row.pitchClassOnly % 12]) : juce::String();
        g.drawText (noteText, juce::Rectangle<float> (noteRight - 44, y, 44, 32), juce::Justification::centredRight);
        g.drawText (row.bpm ? number (*row.bpm) + " BPM" : juce::String(), juce::Rectangle<float> (noteRight + 4, y, bpmRight - noteRight - 4, 32), juce::Justification::centredRight);
        y += 32;
    }
    if (preview.count > (std::int64_t) preview.first.size())
    {
        g.setFont (t.fontPx (14.5f));
        g.setColour (t.colour (C::ink2));
        g.drawText (juce::String::fromUTF8 ("\xE2\x80\xA6 and ") + withThousands (preview.count - (std::int64_t) preview.first.size()) + " more",
                    juce::Rectangle<float> (rx, y + 10, 360, 20), juce::Justification::centredLeft);
    }

    // A refusal from the Organiser, in words, beside the buttons.
    if (! error.empty())
    {
        g.setFont (t.fontPx (14.5f));
        g.setColour (t.colour (C::coral));
        const float ex = (float) openAsSearch.getRight() + 16;
        g.drawFittedText (utf8 (error), juce::Rectangle<float> (ex, d.getBottom() - (float) footerH, (float) cancel.getX() - ex - 16, (float) footerH).toNearestInt(),
                          juce::Justification::centredLeft, 2, 1.0f);
    }
}

} // namespace sv::gui

namespace sv::gui {

// ---- screen 03: colour and icon ------------------------------------------------------------------------
// Metrics of `.pop.pick` in design/organisation/03-colour-and-icon.html: 600 px wide, 18/20/16 px padding,
// 12 px corners, an arrow at the row; 30 px colour squares 10 px apart; a 34 px tab control; 8 columns of
// 64 px icon tiles 6 px apart; 64 px "Your icons" tiles; a 58 px preview strip; the buttons row.
namespace {
struct IconWord { const char* key; const char* word; };
const IconWord categoryIcons[] = {
    { "category.bass", "Bass" }, { "category.bass.sub", "Sub" }, { "category.drums", "Drums" }, { "category.drums.kick", "Kick" },
    { "category.drums.snare", "Snare" }, { "category.drums.hihat", "Hi-hat" }, { "category.drums.cymbal", "Cymbal" }, { "category.drums.percussion", "Perc" },
    { "category.instrument", "Keys" }, { "category.instrument.piano", "Piano" }, { "category.instrument.organ", "Organ" }, { "category.instrument.guitar", "Guitar" },
    { "category.instrument.strings", "Strings" }, { "category.instrument.brass", "Brass" }, { "category.instrument.woodwind", "Wind" }, { "category.instrument.lead", "Synth" },
    { "category.instrument.pad", "Pad" }, { "category.instrument.pluck", "Pluck" }, { "category.instrument.stab", "Stab" }, { "category.vocals", "Vocals" },
    { "category.loop", "Loops" }, { "category.fx", "FX" }, { "category.fx.riser", "Riser" }, { "category.fx.impact", "Impact" } };
const IconWord genreIcons[] = {
    { "genre.jungle", "Jungle" }, { "genre.drum-bass", "Drum & bass" }, { "genre.breakbeat", "Breakbeat" }, { "genre.hardcore", "Hardcore" },
    { "genre.uk-garage", "UK garage" }, { "genre.speed-garage", "Speed garage" }, { "genre.dubstep", "Dubstep" }, { "genre.bass-house", "Bass house" },
    { "genre.deep-house", "Deep house" }, { "genre.tech-house", "Tech house" }, { "genre.techno", "Techno" }, { "genre.ambient", "Ambient" } };
const IconWord interfaceIcons[] = {
    { "ui.folder", "Folder" }, { "ui.group", "Group" }, { "ui.collection", "Collection" }, { "ui.smart", "Smart" },
    { "ui.song-project", "Song" }, { "ui.pack-project", "Pack" }, { "ui.saved-search", "Search" }, { "ui.favourites", "Favourites" },
    { "ui.libraries", "Libraries" }, { "ui.link", "Link" }, { "ui.lock", "Lock" }, { "ui.image", "Image" },
    { "ui.colour", "Colour" }, { "ui.restore", "Restore" }, { "ui.pending", "Pending" }, { "ui.duplicates", "Duplicates" } };
const char* tabNames[] = { "Instruments", "Categories", "Genres", "Interface" };
constexpr int popW = 600, popH = 627;
// D-62: a good size, and the limits as they are (virt::png::importLimits).
constexpr const char* pngAdvice = "best: square, transparent PNG, 512 \xC3\x97 512 px \xC2\xB7 up to 8192 px, 20 MB";

juce::String hexOf (juce::Colour c) { return "#" + c.toDisplayString (false).toUpperCase(); }

void drawChevronDown (juce::Graphics& g, juce::Rectangle<float> box, juce::Colour c)
{
    const float s = box.getWidth() / 24.0f;
    juce::Path p;
    p.startNewSubPath (box.getX() + 6 * s, box.getY() + 9 * s); p.lineTo (box.getX() + 12 * s, box.getY() + 15 * s); p.lineTo (box.getX() + 18 * s, box.getY() + 9 * s);
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (2.4f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

std::string kindWordOf (virt::NodeKind k)
{
    switch (k)
    {
        case virt::NodeKind::group: return "group";
        case virt::NodeKind::folder: return "folder";
        case virt::NodeKind::collection: return "collection";
        case virt::NodeKind::smartFolder: return "smart folder";
        case virt::NodeKind::songProject: return "song project";
        case virt::NodeKind::packProject: return "sample pack project";
    }
    return "folder";
}

std::vector<std::optional<juce::Colour>> organisationSwatches (bool wide)
{
    const auto& t = theme();
    std::vector<std::optional<juce::Colour>> v { std::nullopt, t.colour (C::sel), t.colour (C::amber), t.colour (C::coral), t.colour (C::violet),
                                                 t.colour (C::sky), t.colour (C::gold), t.colour (C::swatchGreen) };
    if (wide) { v.push_back (t.colour (C::swatchPink)); v.push_back (t.colour (C::ink2)); }
    return v;
}

ColourIconPopover::ColourIconPopover (AppModel& m, std::int64_t n) : model (m), node (n)
{
    setWantsKeyboardFocus (true);
    styleEditor (hex, true);
    hex.setInputRestrictions (7, juce::String ("0123456789abcdefABCDEF") + "#");   // hex digits and the hash sign
    hex.onReturnKey = [this]
    {
        auto text = hex.getText().trim().toUpperCase();
        if (! text.startsWith ("#")) text = "#" + text;
        if (text.length() == 7) applyColour (text.toStdString());
    };
    addAndMakeVisible (hex);
    removeIcon.onClick = [this] { applyIcon (std::nullopt); };
    done.onClick = [this] { close(); };
    addAndMakeVisible (removeIcon);
    addAndMakeVisible (done);
    reload();
}

ColourIconPopover::~ColourIconPopover() = default;

ColourIconPopover* ColourIconPopover::show (juce::Component& owner, AppModel& model, std::int64_t node, juce::Rectangle<int> anchor)
{
    auto* p = new ColourIconPopover (model, node);
    p->anchorRow = anchor;
    const int top = juce::jlimit (8, std::max (8, owner.getHeight() - popH - 8), anchor.getCentreY() - 189);
    p->panelBounds = { anchor.getRight() + 12, top, popW, popH };
    p->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (p);
    p->grabKeyboardFocus();
    return p;
}

void ColourIconPopover::reload()
{
    auto& o = model.organisation();
    if (! pending)
    {
        if (auto info = o.node (virt::NodeId { node }))
        {
            kindWord = kindWordOf (info->kind);
            name = info->name;
            colour = info->colour;
            icon = info->icon;
        }
    }
    if (! pending)
        count = model.nodeCount (node);
    if (! hex.hasKeyboardFocus (true)) hex.setText (colour ? juce::String (*colour).toUpperCase() : juce::String(), false);
    userIcons.clear();
    auto st = model.database().prepare ("SELECT id, sha256 FROM icons WHERE kind = 'custom' AND sha256 IS NOT NULL ORDER BY id");
    while (st.step())
    {
        UserIcon u { st.int64 (0), st.text (1), {}, {} };
        if (! model.iconFolder().empty())
            u.image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 ((model.iconFolder() / (u.sha + ".png")).string().c_str())));
        if (u.image.isValid() && userIcons.size() < 5) userIcons.push_back (u);   // as many as fit beside Import PNG…
    }
    layoutCells();
    repaint();
}

void ColourIconPopover::layoutCells()
{
    cells.clear();
    const float x0 = (float) panelBounds.getX() + 20, y0 = (float) panelBounds.getY() + 18;
    const float cw = (560.0f - 7 * 6.0f) / 8.0f;
    auto add = [&] (const IconWord* list, std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i)
        {
            const int c = (int) (i % 8), r = (int) (i / 8);
            cells.push_back ({ list[i].key, list[i].word, { x0 + (float) c * (cw + 6), y0 + 162 + (float) r * 70, cw, 64 } });
        }
    };
    if (tab == 1) add (categoryIcons, std::size (categoryIcons));
    else if (tab == 0) add (categoryIcons, 20);                  // the sound sources: the categories without Loops, FX, Riser, Impact
    else if (tab == 2) add (genreIcons, std::size (genreIcons));
    else add (interfaceIcons, std::size (interfaceIcons));
    swatches.clear();
    float x = x0;
    for (auto& c : organisationSwatches (true)) { swatches.push_back ({ c, { x, y0 + 68, 30, 30 } }); x += 40; }
    float ux = x0;
    for (auto& u : userIcons) { u.r = { ux, y0 + 407, 64, 64 }; ux += 72; }
    importRect = { ux + 4, y0 + 407, 127, 64 };
}

void ColourIconPopover::resized()
{
    const int x0 = panelBounds.getX() + 20, y0 = panelBounds.getY() + 18;
    hex.setBounds (x0 + 10 * 40 - 10 + 6 + 52, y0 + 68, 120 - 52, 30);
    done.setBounds (x0 + 560 - done.idealWidth(), y0 + 558, done.idealWidth(), 34);
    removeIcon.setBounds (done.getX() - 10 - removeIcon.idealWidth(), y0 + 558, removeIcon.idealWidth(), 34);
    layoutCells();
}

void ColourIconPopover::close()
{
    setVisible (false);
    juce::Component::SafePointer<ColourIconPopover> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

ColourIconPopover* ColourIconPopover::showForNew (juce::Component& owner, AppModel& model, juce::Rectangle<int> anchor, std::string name, std::string kindWord,
                                                  std::optional<std::string> colour, std::optional<std::int64_t> iconId,
                                                  std::function<void (std::optional<std::string>, std::optional<std::int64_t>)> onChoice)
{
    auto* p = new ColourIconPopover (model, 0);
    p->pending = true;
    p->onPendingChoice = std::move (onChoice);
    p->name = name.empty() ? std::string ("New smart folder") : std::move (name);
    p->kindWord = std::move (kindWord);
    p->colour = std::move (colour);
    p->setIconFromId (iconId);
    p->anchorRow = anchor;
    // Beside the button, kept inside the window.
    const int top = juce::jlimit (8, std::max (8, owner.getHeight() - popH - 8), anchor.getCentreY() - 189);
    const int left = juce::jlimit (8, std::max (8, owner.getWidth() - popW - 8), anchor.getRight() + 12);
    p->panelBounds = { left, top, popW, popH };
    p->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (p);
    p->reload();
    p->grabKeyboardFocus();
    return p;
}

void ColourIconPopover::setIconFromId (std::optional<std::int64_t> iconId)
{
    icon.reset();
    if (! iconId) return;
    auto st = model.database().prepare ("SELECT kind, COALESCE(builtin_key, ''), COALESCE(sha256, '') FROM icons WHERE id = ?1");
    st.bind (1, *iconId);
    if (! st.step()) return;
    virt::IconRef r;
    r.id = *iconId;
    r.kind = st.text (0) == "custom" ? virt::IconRef::Kind::custom : virt::IconRef::Kind::builtin;
    r.key = r.kind == virt::IconRef::Kind::custom ? st.text (2) : st.text (1);
    icon = r;
}

void ColourIconPopover::applyColour (std::optional<std::string> value)
{
    if (pending)
    {
        colour = value;
        if (onPendingChoice) onPendingChoice (colour, icon ? std::optional<std::int64_t> (icon->id) : std::nullopt);
        reload();
        return;
    }
    model.organise ("Could not change the colour", [&] { return model.organisation().setColour (virt::NodeId { node }, value); });
    reload();
}

void ColourIconPopover::applyIcon (std::optional<std::int64_t> iconId)
{
    if (pending)
    {
        setIconFromId (iconId);
        if (onPendingChoice) onPendingChoice (colour, icon ? std::optional<std::int64_t> (icon->id) : std::nullopt);
        reload();
        return;
    }
    model.organise ("Could not change the icon", [&] { return model.organisation().setIcon (virt::NodeId { node }, iconId); });
    reload();
}

void ColourIconPopover::importPng()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a PNG to use as an icon", juce::File(), "*.png");
    juce::Component::SafePointer<ColourIconPopover> self (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [self] (const juce::FileChooser& fc)
    {
        if (self == nullptr || fc.getResult() == juce::File()) return;
        auto* owner = self->getParentComponent();
        if (owner == nullptr) return;
        auto* d = IconImportDialog::show (*owner, self->model, self->node, fc.getResult().getFullPathName().toStdString(), [self] { if (self != nullptr) self->reload(); });
        if (d != nullptr && self->pending) d->onStored = [self] (std::int64_t id) { if (self != nullptr) self->applyIcon (id); };   // D-51: a node not made yet
    });
}

void ColourIconPopover::mouseMove (const juce::MouseEvent& e)
{
    std::string key;
    for (auto& c : cells) if (c.r.contains (e.position)) key = c.key;
    if (key != hoverKey) { hoverKey = key; repaint(); }
}

void ColourIconPopover::mouseUp (const juce::MouseEvent& e)
{
    if (! panelBounds.toFloat().contains (e.position)) { close(); return; }
    for (std::size_t i = 0; i < swatches.size(); ++i)
        if (swatches[i].second.contains (e.position))
        {
            applyColour (swatches[i].first ? std::optional<std::string> (hexOf (*swatches[i].first).toStdString()) : std::nullopt);
            return;
        }
    for (int i = 0; i < (int) tabRects.size(); ++i)
        if (tabRects[(std::size_t) i].contains (e.position)) { tab = i; layoutCells(); repaint(); return; }
    for (auto& c : cells)
        if (c.r.contains (e.position))
        {
            auto id = model.organisation().builtinIcon (c.key);
            if (id) applyIcon (*id);
            return;
        }
    for (auto& u : userIcons) if (u.r.contains (e.position)) { applyIcon (u.id); return; }
    if (importRect.contains (e.position)) importPng();
}

bool ColourIconPopover::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return false;
}

juce::String ColourIconPopover::pngAdviceText() { return juce::String::fromUTF8 (pngAdvice); }

void ColourIconPopover::paint (juce::Graphics& g)
{
    const auto& t = theme();
    const auto p = panelBounds.toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.6f), 44, { 0, 18 }).drawForRectangle (g, panelBounds);
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (p, 12);
    g.setColour (t.colour (C::line));
    g.drawRoundedRectangle (p.reduced (0.5f), 12, 1);
    {
        // The arrow at the row: a 14 px square turned 45 degrees, its left and top edges outlined.
        const float ay = (float) anchorRow.getCentreY();
        juce::Path arrow;
        arrow.startNewSubPath (p.getX() + 1, ay - 9);
        arrow.lineTo (p.getX() - 8, ay);
        arrow.lineTo (p.getX() + 1, ay + 9);
        arrow.closeSubPath();
        g.setColour (t.colour (C::panel));
        g.fillPath (arrow);
        g.setColour (t.colour (C::line));
        g.drawLine (p.getX() + 1, ay - 9, p.getX() - 8, ay, 1);
        g.drawLine (p.getX() - 8, ay, p.getX() + 1, ay + 9, 1);
    }
    const float x0 = p.getX() + 20, y0 = p.getY() + 18;
    const auto accent = colour ? juce::Colour::fromString ("ff" + colour->substr (1)) : t.colour (C::ink2);
    // Title.
    t.drawIcon (g, "ui.colour", { x0, y0 + 2, 22, 22 }, t.colour (C::sel));
    const auto tf = t.fontPx (18, Weight::bold);
    g.setColour (t.colour (C::ink));
    g.setFont (tf);
    g.drawText ("Colour and icon", juce::Rectangle<float> (x0 + 32, y0, 300, 26), juce::Justification::centredLeft);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (15, Weight::medium));
    g.drawText (juce::String::fromUTF8 ("\xE2\x80\x94 ") + utf8 (kindWord) + juce::String::fromUTF8 (" \xE2\x80\x9C") + utf8 (name) + juce::String::fromUTF8 ("\xE2\x80\x9D"),
                juce::Rectangle<float> (x0 + 32 + textWidth (tf, "Colour and icon") + 10, y0, 380, 26), juce::Justification::centredLeft, true);
    // Colour.
    const auto lf = t.fontPx (14.5f, Weight::semibold);
    g.setFont (lf);
    g.setColour (t.colour (C::ink2));
    g.drawText ("Colour", juce::Rectangle<float> (x0, y0 + 41, 200, 18), juce::Justification::centredLeft);
    for (auto& [c, r] : swatches)
    {
        const bool current = c ? (colour && juce::String (*colour).equalsIgnoreCase (hexOf (*c))) : ! colour.has_value();
        if (current)
        {
            g.setColour (t.colour (C::ink));
            g.fillRoundedRectangle (r.expanded (4), 11);
            g.setColour (t.colour (C::panel));
            g.fillRoundedRectangle (r.expanded (2), 9.5f);
        }
        if (c) { g.setColour (*c); g.fillRoundedRectangle (r, 8); }
        else
        {
            g.setColour (t.colour (C::ink3));
            g.drawRoundedRectangle (r.reduced (1), 8, 2);
            g.drawLine (r.getRight() - 4, r.getY() + 4, r.getX() + 4, r.getBottom() - 4, 2);
        }
    }
    {
        const auto frame = juce::Rectangle<float> ((float) hex.getX() - 52, (float) hex.getY() - 1, 120, 32);
        drawFieldBox (g, frame, hex.hasKeyboardFocus (true));
        g.setColour (t.colour (C::ink3));
        g.setFont (t.fontPx (15));
        g.drawText ("Hex", frame.withTrimmedLeft (10), juce::Justification::centredLeft);
    }
    // Built-in icons and the tabs.
    g.setFont (lf);
    g.setColour (t.colour (C::ink2));
    g.drawText ("Built-in icons", juce::Rectangle<float> (x0, y0 + 116, 200, 34), juce::Justification::centredLeft);
    {
        const auto sf = t.fontPx (14.5f, Weight::semibold);
        float total = 6;
        for (auto* n : tabNames) total += textWidth (sf, n) + 24 + 2;
        auto seg = juce::Rectangle<float> (x0 + 560 - total, y0 + 116, total, 34);
        g.setColour (t.colour (C::well));
        g.fillRoundedRectangle (seg, 8);
        g.setColour (t.colour (C::line));
        g.drawRoundedRectangle (seg.reduced (0.5f), 8, 1);
        tabRects.clear();
        float x = seg.getX() + 3;
        for (int i = 0; i < 4; ++i)
        {
            const float w = textWidth (sf, tabNames[i]) + 24;
            const auto r = juce::Rectangle<float> (x, seg.getY() + 3, w, seg.getHeight() - 6);
            tabRects.push_back (r);
            if (i == tab)
            {
                g.setColour (t.colour (C::raised));
                g.fillRoundedRectangle (r, 6);
                g.setColour (t.colour (C::sel));
                g.fillRect (r.getX() + 4, r.getBottom() - 2, r.getWidth() - 8, 2.0f);
            }
            g.setColour (i == tab ? t.colour (C::ink) : t.colour (C::ink2));
            g.setFont (sf);
            g.drawText (tabNames[i], r, juce::Justification::centred);
            x += w + 2;
        }
    }
    for (auto& c : cells)
    {
        const bool current = icon && icon->kind == virt::IconRef::Kind::builtin && icon->key == c.key;
        const bool hover = c.key == hoverKey && ! current;
        g.setColour (current ? t.colour (C::safeBg) : hover ? t.colour (C::raised) : t.colour (C::well));
        g.fillRoundedRectangle (c.r, 8);
        if (current) { g.setColour (t.colour (C::sel)); g.drawRoundedRectangle (c.r.reduced (0.5f), 8, 1); }
        const auto ink = current || hover ? t.colour (C::ink) : t.colour (C::ink2);
        t.drawIcon (g, c.key, { c.r.getCentreX() - 12, c.r.getY() + 10, 24, 24 }, ink);
        g.setColour (ink);
        g.setFont (t.fontPx (13.5f));
        g.drawText (c.word, juce::Rectangle<float> (c.r.getX() + 2, c.r.getY() + 37, c.r.getWidth() - 4, 18), juce::Justification::centred, true);
    }
    // Your icons.
    g.setFont (lf);
    g.setColour (t.colour (C::ink2));
    g.drawText ("Your icons", juce::Rectangle<float> (x0, y0 + 382, 120, 18), juce::Justification::centredLeft);
    g.setColour (t.colour (C::ink3));
    g.setFont (t.fontPx (14.5f, Weight::medium));
    g.drawText (juce::String::fromUTF8 (pngAdvice), juce::Rectangle<float> (x0 + textWidth (lf, "Your icons") + 8, y0 + 382, 560 - textWidth (lf, "Your icons") - 8, 18), juce::Justification::centredLeft, true);
    for (auto& u : userIcons)
    {
        const bool current = icon && icon->kind == virt::IconRef::Kind::custom && icon->id == u.id;
        g.setColour (current ? t.colour (C::safeBg) : t.colour (C::well));
        g.fillRoundedRectangle (u.r, 8);
        if (current) { g.setColour (t.colour (C::sel)); g.drawRoundedRectangle (u.r.reduced (0.5f), 8, 1); }
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (u.image, u.r.withSizeKeepingCentre (32, 32), juce::RectanglePlacement::centred);
    }
    {
        g.setColour (t.colour (C::raised));
        g.fillRoundedRectangle (importRect, 7);
        g.setColour (t.colour (C::line));
        g.drawRoundedRectangle (importRect.reduced (0.5f), 7, 1);
        t.drawIcon (g, "ui.plus", { importRect.getCentreX() - 8, importRect.getY() + 8, 16, 16 }, t.colour (C::ink));
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (15, Weight::semibold));
        g.drawText (juce::String::fromUTF8 ("Import PNG\xE2\x80\xA6"), juce::Rectangle<float> (importRect.getX(), importRect.getY() + 36, importRect.getWidth(), 22), juce::Justification::centred);
    }
    // Preview: the sidebar row at real size, and the icon large.
    {
        const auto strip = juce::Rectangle<float> (x0, y0 + 486, 560, 58);
        g.setColour (t.colour (C::well));
        g.fillRoundedRectangle (strip, 8);
        g.setColour (t.colour (C::ink2));
        g.setFont (lf);
        g.drawText ("Preview", juce::Rectangle<float> (strip.getX() + 14, strip.getY(), 80, strip.getHeight()), juce::Justification::centredLeft);
        const auto row = juce::Rectangle<float> (strip.getX() + 14 + textWidth (lf, "Preview") + 18, strip.getCentreY() - 14, 236, 28);
        g.setColour (t.colour (C::panel));
        g.fillRoundedRectangle (row, 6);
        drawChevronDown (g, { row.getX() + 10, row.getCentreY() - 7, 14, 14 }, t.colour (C::ink3));
        const auto iconBox = juce::Rectangle<float> (row.getX() + 10 + 14 + 7, row.getCentreY() - 9, 18, 18);
        auto drawNodeIcon = [&] (juce::Rectangle<float> box)
        {
            if (icon && icon->kind == virt::IconRef::Kind::builtin) t.drawIcon (g, icon->key, box, accent);
            else if (icon)
            {
                const auto image = juce::ImageCache::getFromFile (juce::File (juce::String::fromUTF8 ((model.iconFolder() / (icon->key + ".png")).string().c_str())));
                if (image.isValid()) g.drawImage (image, box);
            }
            else { g.setColour (accent); g.fillRoundedRectangle (box.withSizeKeepingCentre (box.getWidth() * 0.55f, box.getHeight() * 0.55f), 3); }
        };
        drawNodeIcon (iconBox);
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (15));
        g.drawText (utf8 (name), juce::Rectangle<float> (iconBox.getRight() + 7, row.getY(), 150, row.getHeight()), juce::Justification::centredLeft, true);
        if (count >= 0)
        {
            g.setColour (t.colour (C::ink3));
            g.setFont (t.fontPx (14));
            g.drawText (juce::String (count), row.withTrimmedRight (10), juce::Justification::centredRight);
        }
        drawNodeIcon ({ row.getRight() + 16, strip.getCentreY() - 12, 24, 24 });   // as drawn: a little larger than the row's
    }
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (14.5f));
    g.drawText ("Only changes how the " + utf8 (kindWord) + " looks in Sonic Vault.", juce::Rectangle<float> (x0, y0 + 558, (float) removeIcon.getX() - x0 - 10, 34), juce::Justification::centredLeft, true);
}

// ---- screen 09: icon import ----------------------------------------------------------------------------
IconImportDialog* IconImportDialog::show (juce::Component& owner, AppModel& model, std::int64_t node, const std::filesystem::path& file, std::function<void()> onImported)
{
    auto* d = new IconImportDialog (model, node, file);
    d->onImported = std::move (onImported);
    d->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (d);
    d->grabKeyboardFocus();
    return d;
}

IconImportDialog::IconImportDialog (AppModel& m, std::int64_t n, std::filesystem::path f) : model (m), node (n), file (std::move (f))
{
    setWantsKeyboardFocus (true);
    if (auto info = model.organisation().node (virt::NodeId { node })) nodeName = info->name;
    // D-59: up to 8192 pixels a side and 20 MB. Reading such a picture takes a second or more, so it is done on a thread; one
    // no larger than an icon is stored is read at once, as before.
    std::error_code ec;
    bytes = (std::size_t) std::filesystem::file_size (file, ec);
    if (ec) { refusalTitle = "The file cannot be read"; refusalReason = file.filename().string() + " could not be opened."; }
    else if (bytes > virt::png::importLimits.maxFileBytes)
    {
        const auto r = virt::png::refusalForFileSize (file.filename().string(), bytes, virt::png::importLimits);
        refusalTitle = r.title; refusalReason = r.reason;
    }
    else if (bytes <= virt::png::Limits().maxFileBytes && longestSide (file) <= (std::uint32_t) virt::png::Limits().maxSide)
        take (read (file));
    else
    {
        reading = true;
        juce::Component::SafePointer<IconImportDialog> self (this);
        juce::Thread::launch ([self, f = file]
        {
            auto result = std::make_shared<Read> (read (f));
            juce::MessageManager::callAsync ([self, result]
            {
                if (self == nullptr) return;
                self->reading = false;
                self->take (std::move (*result));
                self->showButtons();
                self->resized();
                self->repaint();
            });
        });
    }
    cancel.onClick = [this] { close(); };
    use.onClick = [this]
    {
        // What was read and shown is what is kept: the file is not read again. Kept and used are one undo step (D-59).
        std::optional<std::int64_t> stored;
        auto& o = model.organisation();
        auto keep = [&]() -> sv::Result<void>
        {
            auto imported = virt::importIconBytes (o, png, file.filename().string(), model.iconFolder());
            if (! imported) return imported.error();
            stored = imported->iconId;
            return node > 0 ? o.setIcon (virt::NodeId { node }, stored) : sv::Result<void>();
        };
        const bool ok = model.organise ("Could not use the icon", [&] { return node > 0 ? o.batch ("Change the icon of \xE2\x80\x9C" + nodeName + "\xE2\x80\x9D", keep) : keep(); });
        if (ok && stored && node <= 0 && onStored) onStored (*stored);      // a node not made yet (D-51)
        auto done = onImported;
        close();
        if (done) done();
    };
    addChildComponent (use);
    addAndMakeVisible (cancel);
    showButtons();
}

void IconImportDialog::showButtons()
{
    use.setVisible (refusalTitle.empty() && ! reading);
    cancel.setButtonText (refusalTitle.empty() ? "Cancel" : "Close");
}

std::uint32_t IconImportDialog::longestSide (const std::filesystem::path& file)
{
    // Width and height stand at bytes 16 to 23 of every PNG. Anything else is refused quickly by the reader.
    unsigned char head[24] = {};
    std::ifstream in (file, std::ios::binary);
    in.read (reinterpret_cast<char*> (head), sizeof head);
    auto number = [&] (int at) { return (std::uint32_t) head[at] << 24 | (std::uint32_t) head[at + 1] << 16 | (std::uint32_t) head[at + 2] << 8 | (std::uint32_t) head[at + 3]; };
    return std::max (number (16), number (20));
}

IconImportDialog::Read IconImportDialog::read (const std::filesystem::path& file)
{
    Read out;
    std::ifstream in (file, std::ios::binary);
    std::string data ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    auto icon = virt::png::iconFrom (data);
    if (! icon)
    {
        // Screen 09's wording for each case, with the checker's measured sizes and kind of damage (virt::png::refusal).
        const bool jpeg = data.size() >= 3 && (unsigned char) data[0] == 0xFF && (unsigned char) data[1] == 0xD8 && (unsigned char) data[2] == 0xFF;
        const auto r = virt::png::refusal (file.filename().string(), icon.error(), jpeg);
        out.refusalTitle = r.title; out.refusalReason = r.reason;
        return out;
    }
    out.sourceSide = longestSide (file);
    out.width = icon->width; out.height = icon->height;
    const auto h = sv::sha256Hex (icon->png);
    out.stored = h.substr (0, 4) + "\xE2\x80\xA6" + h.substr (h.size() - 4);
    out.png = std::move (icon->png);
    return out;
}

void IconImportDialog::take (Read r)
{
    refusalTitle = r.refusalTitle; refusalReason = r.refusalReason;
    if (! refusalTitle.empty()) return;
    width = r.width; height = r.height; sourceSide = r.sourceSide; storedName = r.stored; png = std::move (r.png);
    // Only Sonic Vault's own canonical re-encoding is decoded by JUCE (docs/streams/B-libpng-review.md).
    preview = juce::ImageFileFormat::loadFrom (png.data(), png.size());
}

void IconImportDialog::close()
{
    setVisible (false);
    juce::Component::SafePointer<IconImportDialog> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

bool IconImportDialog::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return true;
}

juce::Rectangle<int> IconImportDialog::box() const
{
    return getLocalBounds().withSizeKeepingCentre (760, refusalTitle.empty() ? 472 : 52 + 18 + 74 + 18 + 58);
}

void IconImportDialog::resized()
{
    const auto b = box();
    const int fy = b.getBottom() - 58 + 12;
    use.setBounds (b.getRight() - 18 - use.idealWidth(), fy, use.idealWidth(), 34);
    cancel.setBounds ((use.isVisible() ? use.getX() : b.getRight() - 8) - 10 - cancel.idealWidth(), fy, cancel.idealWidth(), 34);
}

void IconImportDialog::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::scrim));
    const auto b = box().toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.6f), 60, { 0, 24 }).drawForRectangle (g, box());
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (b, 12);
    g.setColour (t.colour (C::line));
    g.fillRect (b.getX(), b.getY() + 51, b.getWidth(), 1.0f);
    g.fillRect (b.getX(), b.getBottom() - 58, b.getWidth(), 1.0f);
    g.drawRoundedRectangle (b.reduced (0.5f), 12, 1);
    const float x0 = b.getX() + 18;
    t.drawIcon (g, "ui.image", { x0, b.getY() + 17, 18, 18 }, t.colour (C::sel));
    const auto tf = t.fontPx (18, Weight::bold);
    g.setColour (t.colour (C::ink));
    g.setFont (tf);
    g.drawText ("Import PNG icon", juce::Rectangle<float> (x0 + 30, b.getY(), 300, 52), juce::Justification::centredLeft);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (15, Weight::medium));
    g.drawText (juce::String::fromUTF8 ("\xE2\x80\x94 for \xE2\x80\x9C") + utf8 (nodeName) + juce::String::fromUTF8 ("\xE2\x80\x9D"),
                juce::Rectangle<float> (x0 + 30 + textWidth (tf, "Import PNG icon") + 12, b.getY(), 400, 52), juce::Justification::centredLeft);
    const auto fileName = utf8 (file.filename().string());
    if (! refusalTitle.empty())
    {
        // A refusal reads as drawn on screen 09: a coral bar, the no-entry icon, a title and the reason.
        const auto card = juce::Rectangle<float> (x0, b.getY() + 52 + 18, b.getWidth() - 36, 74);
        g.setColour (t.colour (C::panel).brighter (0.04f));
        g.fillRoundedRectangle (card, 8);
        g.setColour (t.colour (C::line));
        g.drawRoundedRectangle (card.reduced (0.5f), 8, 1);
        g.setColour (t.colour (C::coral));
        g.fillRoundedRectangle (card.withWidth (3), 1.5f);
        t.drawIcon (g, "ui.not-allowed", { card.getX() + 20, card.getY() + 14, 20, 20 }, t.colour (C::coral));
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (16, Weight::semibold));
        g.drawText (utf8 (refusalTitle), juce::Rectangle<float> (card.getX() + 56, card.getY() + 12, card.getWidth() - 70, 22), juce::Justification::centredLeft);
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (14.5f));
        g.drawFittedText (utf8 (refusalReason), juce::Rectangle<float> (card.getX() + 56, card.getY() + 36, card.getWidth() - 70, 32).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        g.setColour (t.colour (C::ink2));
        g.drawText ("Nothing was stored, and the file you chose was not changed.", juce::Rectangle<float> (x0, b.getBottom() - 58, 500, 58), juce::Justification::centredLeft);
        return;
    }
    if (reading)
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (16));
        g.drawText (juce::String::fromUTF8 ("Reading the picture\xE2\x80\xA6"), b.reduced (18, 60), juce::Justification::centred);
        return;
    }
    // The image at the sizes the app uses: 64, 32, 24 and 18 px, bottoms aligned.
    const float base = b.getY() + 52 + 70;
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    float x = x0 + 4;
    for (float s : { 58.0f, 30.0f, 24.0f, 18.0f })
    {
        g.drawImage (preview, juce::Rectangle<float> (x, base - s, s, s), juce::RectanglePlacement::centred);
        x += s + 20;
    }
    g.setColour (t.colour (C::ink));
    g.setFont (t.fontPx (16, Weight::semibold));
    g.drawText (fileName, juce::Rectangle<float> (x0 + 223, b.getY() + 90, 400, 22), juce::Justification::centredLeft);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (14.5f));
    char meta[96];
    std::snprintf (meta, sizeof meta, "%d \xC3\x97 %d px \xC2\xB7 RGBA \xC2\xB7 %.1f kB", width, height, (double) bytes / 1024.0);
    const juce::String smaller = sourceSide > (std::uint32_t) std::max (width, height) ? " (made smaller; your file is " + juce::String (sourceSide) + " px)" : juce::String();
    g.drawText (juce::String::fromUTF8 (meta) + smaller, juce::Rectangle<float> (x0 + 223, b.getY() + 111, 500, 20), juce::Justification::centredLeft);
    // In the sidebar, selected, and as a drop target.
    const char* labels[] = { "In the sidebar", "Selected", "Drop target" };
    const float bw = (b.getWidth() - 36 - 2 * 11) / 3;
    for (int i = 0; i < 3; ++i)
    {
        const auto card = juce::Rectangle<float> (x0 + (float) i * (bw + 11), b.getY() + 144, bw, 84);
        g.setColour (t.colour (C::line));
        g.drawRoundedRectangle (card.reduced (0.5f), 8, 1);
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (14.5f));
        g.drawText (labels[i], juce::Rectangle<float> (card.getX() + 12, card.getY() + 12, bw - 24, 22), juce::Justification::centredLeft);
        auto row = juce::Rectangle<float> (card.getX() + 12, card.getY() + 43, bw - 24, 28);
        if (i == 1)
        {
            g.setColour (t.colour (C::raised));
            g.fillRoundedRectangle (row, 4);
            g.setColour (t.colour (C::sel));
            g.fillRect (row.getX(), row.getY(), 3.0f, row.getHeight());
        }
        if (i == 2)
        {
            g.setColour (t.colour (C::dropFill));
            g.fillRoundedRectangle (row, 6);
            g.setColour (t.colour (C::sel));
            g.drawRoundedRectangle (row.reduced (1), 6, 2);
        }
        g.drawImage (preview, juce::Rectangle<float> (row.getX() + 8, row.getCentreY() - 9, 18, 18), juce::RectanglePlacement::centred);
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (15));
        g.drawText (utf8 (nodeName), juce::Rectangle<float> (row.getX() + 34, row.getY(), row.getWidth() - 70, row.getHeight()), juce::Justification::centredLeft, true);
        if (i < 2)
        {
            std::int64_t n = -1;
            n = model.nodeCount (node);
            if (n >= 0)
            {
                g.setColour (t.colour (C::ink3));
                g.setFont (t.fontPx (14));
                g.drawText (juce::String (n), row.withTrimmedRight (8), juce::Justification::centredRight);
            }
        }
    }
    // What was checked.
    g.setColour (t.colour (C::ink));
    g.setFont (t.fontPx (15, Weight::bold));
    g.drawText ("Checked", juce::Rectangle<float> (x0, b.getY() + 244, 200, 22), juce::Justification::centredLeft);
    char sizeLine[96];
    std::snprintf (sizeLine, sizeof sizeLine, "16 to 8192 px on each side; file up to 20 MB");
    const juce::String lines[] = {
        juce::String::fromUTF8 ("A real PNG (from the file\xE2\x80\x99s contents, not its name)"),
        juce::String (sizeLine),
        "Decoded completely: every chunk checksum and the image data are intact",
        juce::String::fromUTF8 (("Copied into Sonic Vault\xE2\x80\x99s own data folder as icons/" + storedName + ".png, never into a sample folder; the original can be moved or deleted").c_str()) };
    float ly = b.getY() + 272;
    for (auto& line : lines)
    {
        juce::Path tick;
        tick.startNewSubPath (x0 + 2, ly + 10); tick.lineTo (x0 + 6, ly + 14); tick.lineTo (x0 + 13, ly + 6);
        g.setColour (t.colour (C::sel));
        g.strokePath (tick, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (t.colour (C::ink));
        g.setFont (t.fontPx (14.5f));
        const int h = textWidth (t.fontPx (14.5f), line) > b.getWidth() - 36 - 30 ? 40 : 20;
        g.drawFittedText (line, juce::Rectangle<float> (x0 + 30, ly, b.getWidth() - 36 - 30, (float) h).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        ly += (float) h + 8;
    }
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (14.5f));
    g.drawText ("Square images look best. Transparent backgrounds are kept.", juce::Rectangle<float> (x0, b.getBottom() - 58, 500, 58), juce::Justification::centredLeft);
}

} // namespace sv::gui

namespace sv::gui {

// ---- screen 04: the drag chip and the explanation --------------------------------------------------------
juce::Rectangle<float> drawDragChip (juce::Graphics& g, juce::Point<float> pointer, const std::string& icon, juce::Colour iconColour,
                                     const juce::String& name, bool deny, int badgeCount)
{
    const auto& t = theme();
    // `.drag`: 32 px, padding 0 12 0 10, 8 px gaps, semibold 15 px, raised with a line border and a shadow.
    const auto cf = t.fontPx (15, Weight::semibold);
    const auto bf = t.fontPx (14, Weight::bold);
    const juce::String badge = badgeCount > 0 ? juce::String (badgeCount) : juce::String();
    const float badgeW = badge.isEmpty() ? 0.0f : textWidth (bf, badge) + 16 + 8;
    const float w = 10 + 18 + 8 + textWidth (cf, name) + badgeW + 12;
    const auto chip = juce::Rectangle<float> (pointer.x + 6, pointer.y - 8, w, 32);
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.45f), 22, { 0, 8 }).drawForRectangle (g, chip.toNearestInt());
    g.setColour (t.colour (C::raised));
    g.fillRoundedRectangle (chip, 8);
    g.setColour (deny ? t.colour (C::coral) : t.colour (C::line));
    g.drawRoundedRectangle (chip.reduced (0.5f), 8, 1);
    t.drawIcon (g, deny ? "ui.not-allowed" : icon, { chip.getX() + 10, chip.getCentreY() - 9, 18, 18 }, deny ? t.colour (C::coral) : iconColour);
    g.setColour (t.colour (C::ink));
    g.setFont (cf);
    g.drawText (name, juce::Rectangle<float> (chip.getX() + 36, chip.getY(), textWidth (cf, name) + 2, 32), juce::Justification::centredLeft);
    if (badge.isNotEmpty())
    {
        const auto b = juce::Rectangle<float> (chip.getRight() - 12 - (badgeW - 8), chip.getCentreY() - 10, badgeW - 8, 20);
        drawPill (g, b, badge, t.colour (C::sel), t.colour (C::selInk), bf);
    }
    return chip;
}

void DragOverlay::paint (juce::Graphics& g)
{
    if (view.mode == DragView::Mode::none) return;
    const auto& t = theme();
    const bool deny = view.mode == DragView::Mode::deny;
    const auto chip = drawDragChip (g, view.pointer, view.chipIcon, view.chipColour, view.chip, deny, view.badge);
    if (view.tipTitle.isEmpty()) return;
    // `.tip`: well, line border (coral when refused), 8 px corners, padding 8 12, 14.5 px, the first line bold.
    const auto tf = t.fontPx (14.5f, Weight::bold), rf = t.fontPx (14.5f);
    const float tipW = 300;
    juce::AttributedString text;
    text.append (view.tipTitle + "\n", tf, t.colour (C::ink));
    text.append (view.tipText, rf, t.colour (C::ink2));
    text.setWordWrap (juce::AttributedString::byWord);
    text.setLineSpacing (2.5f);
    juce::TextLayout layout;
    layout.createLayout (text, tipW - 24);
    const auto tip = juce::Rectangle<float> (view.pointer.x - 112, chip.getBottom() + 14, tipW, layout.getHeight() + 16);
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.4f), 18, { 0, 6 }).drawForRectangle (g, tip.toNearestInt());
    g.setColour (t.colour (C::well));
    g.fillRoundedRectangle (tip, 8);
    g.setColour (deny ? t.colour (C::coral) : t.colour (C::line));
    g.drawRoundedRectangle (tip.reduced (0.5f), 8, 1);
    layout.draw (g, tip.reduced (12, 8));
}

} // namespace sv::gui

namespace sv::gui {

// ---- screen 06: saved searches -----------------------------------------------------------------------------
// As drawn: a 758 px panel 6 px under the search field; "Save this search" with a name field and two buttons
// in a well; 40 px rows with a handle, the saved-search icon in sky, the name (semibold) and a summary;
// Rename and Delete on the row under the pointer; "Recent" with 32 px rows; the note at the bottom.
namespace {
constexpr int ssW = 758, ssRow = 40, ssRecent = 32;
}

SavedSearchPanel* SavedSearchPanel::show (juce::Component& owner, AppModel& model, juce::Rectangle<int> searchBox)
{
    const juce::Rectangle<int> panel (std::max (8, searchBox.getX() - 93), searchBox.getBottom() + 6, ssW, 0);
    auto* p = new SavedSearchPanel (model, panel);
    p->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (p);
    p->name.grabKeyboardFocus();
    return p;
}

SavedSearchPanel::SavedSearchPanel (AppModel& m, juce::Rectangle<int> panel) : model (m), panelBounds (panel)
{
    setWantsKeyboardFocus (true);
    styleEditor (name, true);
    name.setTextToShowWhenEmpty ("Name this search", theme().colour (C::ink3));
    name.onReturnKey = [this] { save.triggerClick(); };
    // A suggested name, as drawn ("rolling reese 170-176 F#" gives "Rolling Reese F#"): the typed words,
    // capitalised, without the numbers and ranges the filters already show. Selected, so typing replaces it.
    {
        juce::StringArray words;
        words.addTokens (model.queryText().trim(), " ", "\"");
        juce::String suggestion;
        for (auto w : words)
        {
            w = w.unquoted().trim();
            if (w.isEmpty() || ! w.containsAnyOf ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ")) continue;
            suggestion << (suggestion.isEmpty() ? "" : " ") << w.substring (0, 1).toUpperCase() << w.substring (1);
        }
        name.setText (suggestion, false);
        name.selectAll();
    }
    addAndMakeVisible (name);
    save.onClick = [this]
    {
        const auto n = trim (name.getText().toStdString());
        if (n.empty()) { error = "Give the search a name."; repaint(); return; }
        const auto q = SmartFolderEditor::forNew (model, std::nullopt).query;
        if (model.organise ("Could not save the search", [&]() -> sv::Result<void> { auto r = model.organisation().saveSearch (n, q); if (! r) return r.error(); return {}; }))
        { name.setText ({}, false); error.clear(); reload(); }
    };
    saveSmart.onClick = [this]
    {
        auto setup = SmartFolderEditor::forNew (model, std::nullopt);
        if (name.getText().trim().isNotEmpty()) setup.name = name.getText().trim().toStdString();
        auto* owner = getParentComponent();
        close();
        if (owner != nullptr) SmartFolderEditor::show (*owner, model, setup);
    };
    addAndMakeVisible (save);
    addAndMakeVisible (saveSmart);
    reload();
}

void SavedSearchPanel::reload()
{
    saved.clear();
    if (auto s = model.organisation().savedSearches()) saved = *s;
    recent = model.recentSearches();
    if (recent.size() > 5) recent.resize (5);
    const int h = 18 + 22 + 6 + 58 + 18 + 22 + 6 + (int) saved.size() * ssRow + (recent.empty() ? 0 : 18 + 22 + 6 + (int) recent.size() * ssRecent) + 16 + 1 + 12 + 44 + 14;
    panelBounds.setHeight (h);
    resized();
    repaint();
}

juce::Rectangle<float> SavedSearchPanel::rowRect (int i) const
{
    const float x = (float) panelBounds.getX() + 16, y = (float) panelBounds.getY() + 18 + 22 + 6 + 58 + 18 + 22 + 6;
    return { x, y + (float) i * ssRow, (float) ssW - 32, (float) ssRow };
}

juce::Rectangle<float> SavedSearchPanel::recentRect (int i) const
{
    const auto last = rowRect ((int) saved.size());
    return { last.getX(), last.getY() + 18 + 22 + 6 + (float) i * ssRecent, last.getWidth(), (float) ssRecent };
}

juce::Rectangle<float> SavedSearchPanel::deleteRect (int i) const { const auto r = rowRect (i); return { r.getRight() - 8 - 68, r.getCentreY() - 15, 68, 30 }; }
juce::Rectangle<float> SavedSearchPanel::renameRect (int i) const { const auto d = deleteRect (i); return { d.getX() - 6 - 80, d.getY(), 80, 30 }; }

int SavedSearchPanel::rowAt (juce::Point<float> p) const
{
    for (int i = 0; i < (int) saved.size(); ++i) if (rowRect (i).contains (p)) return i;
    return -1;
}

void SavedSearchPanel::resized()
{
    const int x = panelBounds.getX() + 16 + 10, y = panelBounds.getY() + 18 + 22 + 6 + 11;
    const int sw = saveSmart.idealWidth(), bw = save.idealWidth();
    saveSmart.setBounds (panelBounds.getRight() - 16 - 10 - sw, y, sw, 34);
    save.setBounds (saveSmart.getX() - 10 - bw, y, bw, 34);
    name.setBounds (x + 1, y + 1, save.getX() - 10 - x - 2, 32);
}

void SavedSearchPanel::close()
{
    setVisible (false);
    juce::Component::SafePointer<SavedSearchPanel> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

juce::String SavedSearchPanel::summary (const search::SmartQuery& q, const library::Vocabulary& vocab)
{
    juce::StringArray parts;
    auto words = juce::String::fromUTF8 (q.text.c_str()).trim();
    for (auto& c : q.categories) if (auto term = vocab.bySlug ("category", c)) words += (words.isEmpty() ? "" : " ") + juce::String::fromUTF8 (term->name.c_str()).toLowerCase();
    if (q.bpmMin || q.bpmMax) words += (words.isEmpty() ? "" : " ") + (q.bpmMin ? juce::String ((int) *q.bpmMin) : juce::String()) + juce::String::fromUTF8 ("\xE2\x80\x93") + (q.bpmMax ? juce::String ((int) *q.bpmMax) : juce::String());
    if (words.isNotEmpty()) parts.add (words);
    if (q.pitchClass) parts.add (juce::String ("note ") + noteNames[*q.pitchClass % 12]);
    for (auto& gnr : q.genres) if (auto term = vocab.bySlug ("genre", gnr)) parts.add (juce::String::fromUTF8 (term->name.c_str()));
    if (q.minRating) parts.add ("rating " + juce::String (*q.minRating) + "+");
    if (q.favouritesOnly) parts.add ("favourites");
    if (q.match == search::SmartQuery::Match::any) parts.add ("any rule");
    return parts.joinIntoString (juce::String::fromUTF8 (" \xC2\xB7 "));
}

void SavedSearchPanel::paint (juce::Graphics& g)
{
    const auto& t = theme();
    const auto p = panelBounds.toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.55f), 36, { 0, 14 }).drawForRectangle (g, panelBounds);
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (p, 12);
    g.setColour (t.colour (C::line));
    g.drawRoundedRectangle (p.reduced (0.5f), 12, 1);
    const float x0 = p.getX() + 16;
    const auto lf = t.fontPx (14.5f, Weight::semibold);
    auto label = [&] (const juce::String& text, float y, const juce::String& extra = {})
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (lf);
        g.drawText (text, juce::Rectangle<float> (x0, y, 300, 22), juce::Justification::centredLeft);
        if (extra.isNotEmpty())
        {
            g.setColour (t.colour (C::ink3));
            g.setFont (t.fontPx (14.5f, Weight::medium));
            g.drawText (extra, juce::Rectangle<float> (x0 + textWidth (lf, text) + 8, y, 400, 22), juce::Justification::centredLeft);
        }
    };
    float y = p.getY() + 18;
    label ("Save this search", y);
    y += 22 + 6;
    {
        const auto well = juce::Rectangle<float> (x0, y, (float) ssW - 32, 58);
        g.setColour (t.colour (C::well));
        g.fillRoundedRectangle (well, 8);
        g.setColour (t.colour (C::line));
        g.drawRoundedRectangle (well.reduced (0.5f), 8, 1);
        drawFieldBox (g, name.getBounds().toFloat().expanded (1), name.hasKeyboardFocus (true));
        if (error.isNotEmpty())
        {
            g.setColour (t.colour (C::coral));
            g.setFont (t.fontPx (13.5f));
            g.drawText (error, juce::Rectangle<float> (x0 + 12, well.getBottom() - 2, 400, 16), juce::Justification::centredLeft);
        }
    }
    y += 58 + 18;
    label ("Saved searches", y, juce::String::fromUTF8 ("\xE2\x80\x94 drag to reorder"));
    const auto& vocab = model.vocabulary();
    for (int i = 0; i < (int) saved.size(); ++i)
    {
        const auto r = rowRect (i);
        const bool hover = i == hoverRow && dragFrom < 0;
        const bool dragged = i == dragFrom;
        if (hover) { g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (r, 7); }
        const float alpha = dragged ? 0.4f : 1.0f;
        t.drawIcon (g, "ui.drag-handle", { r.getX() + 8, r.getCentreY() - 8, 16, 16 }, t.colour (C::ink3).withMultipliedAlpha (alpha));
        t.drawIcon (g, "ui.saved-search", { r.getX() + 34, r.getCentreY() - 9, 18, 18 }, t.colour (C::sky).withMultipliedAlpha (alpha));
        const auto nf = t.fontPx (15, Weight::semibold);
        g.setColour (t.colour (C::ink).withMultipliedAlpha (alpha));
        g.setFont (nf);
        g.drawText (utf8 (saved[(std::size_t) i].name), juce::Rectangle<float> (r.getX() + 62, r.getY(), 190, r.getHeight()), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink2).withMultipliedAlpha (alpha));
        g.setFont (t.fontPx (14.5f));
        const float sx = r.getX() + 262;
        g.drawText (summary (saved[(std::size_t) i].query, vocab), juce::Rectangle<float> (sx, r.getY(), (hover ? renameRect (i).getX() - 8 : r.getRight() - 8) - sx, r.getHeight()), juce::Justification::centredLeft, true);
        if (hover)
        {
            for (auto [rr, text] : { std::pair<juce::Rectangle<float>, const char*> { renameRect (i), "Rename" }, { deleteRect (i), "Delete" } })
            {
                g.setColour (t.colour (C::raised).brighter (0.05f));
                g.fillRoundedRectangle (rr, 6);
                g.setColour (t.colour (C::line));
                g.drawRoundedRectangle (rr.reduced (0.5f), 6, 1);
                g.setColour (t.colour (C::ink));
                g.setFont (t.fontPx (15, Weight::semibold));
                g.drawText (text, rr, juce::Justification::centred);
            }
        }
    }
    if (dragFrom >= 0 && dragTo >= 0)
    {
        const auto at = rowRect (std::min (dragTo, (int) saved.size() - 1));
        const float ly = dragTo >= (int) saved.size() ? at.getBottom() : at.getY();
        g.setColour (t.colour (C::sel));
        g.fillRoundedRectangle (at.getX(), ly - 1.5f, at.getWidth(), 3.0f, 1.5f);
    }
    if (saved.empty())
    {
        g.setColour (t.colour (C::ink3));
        g.setFont (t.fontPx (14.5f));
        g.drawText ("No saved searches yet.", rowRect (0).withHeight (ssRow).withTrimmedLeft (10), juce::Justification::centredLeft);
    }
    if (! recent.empty())
    {
        const auto last = rowRect ((int) saved.size());
        label ("Recent", last.getY() + 18);
        for (int i = 0; i < (int) recent.size(); ++i)
        {
            const auto r = recentRect (i);
            t.drawIcon (g, "ui.search", { r.getX() + 34, r.getCentreY() - 9, 18, 18 }, t.colour (C::ink2));
            g.setColour (t.colour (C::ink));
            g.setFont (t.fontPx (15));
            g.drawText (recent[(std::size_t) i], r.withTrimmedLeft (62), juce::Justification::centredLeft, true);
        }
    }
    const float ny = p.getBottom() - 14 - 44;
    g.setColour (t.colour (C::line));
    g.fillRect (x0, ny - 12, (float) ssW - 32, 1.0f);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (14.5f));
    g.drawFittedText ("A saved search keeps the words and filters, not the results: it finds new samples as your libraries grow. Choosing one runs it here.",
                      juce::Rectangle<float> (x0, ny, (float) ssW - 32, 44).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
}

void SavedSearchPanel::mouseMove (const juce::MouseEvent& e)
{
    const int r = rowAt (e.position);
    if (r != hoverRow) { hoverRow = r; repaint(); }
}

void SavedSearchPanel::mouseDown (const juce::MouseEvent& e)
{
    dragFrom = dragTo = -1;
    const int r = rowAt (e.position);
    if (r >= 0 && e.position.x < rowRect (r).getX() + 28) dragFrom = r;      // the handle
}

void SavedSearchPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0) return;
    const auto first = rowRect (0);
    dragTo = juce::jlimit (0, (int) saved.size(), (int) std::floor ((e.position.y - first.getY()) / (float) ssRow + 0.5f));
    repaint();
}

void SavedSearchPanel::mouseUp (const juce::MouseEvent& e)
{
    if (dragFrom >= 0)
    {
        const int from = dragFrom, to = dragTo;
        dragFrom = dragTo = -1;
        if (to >= 0 && to != from && to != from + 1)
        {
            const auto id = saved[(std::size_t) from].id;
            model.organise ("Could not reorder the saved searches", [&] { return model.organisation().moveSavedSearch (id, (std::size_t) (to > from ? to - 1 : to)); });
            reload();
        }
        repaint();
        return;
    }
    if (! panelBounds.toFloat().contains (e.position)) { close(); return; }
    const int r = rowAt (e.position);
    if (r >= 0)
    {
        const auto ss = saved[(std::size_t) r];
        if (renameRect (r).contains (e.position))
        {
            OrgDialog::Setup s;
            s.title = juce::String::fromUTF8 (("Rename \xE2\x80\x9C" + ss.name + "\xE2\x80\x9D").c_str());
            s.message = "The saved search keeps its words and filters.";
            s.textField = true;
            s.text = utf8 (ss.name);
            s.confirm = "Rename";
            s.icon = "ui.saved-search";
            juce::Component::SafePointer<SavedSearchPanel> self (this);
            s.onConfirm = [self, id = ss.id] (const juce::String& text)
            {
                if (self == nullptr) return;
                const auto n = trim (text.toStdString());
                if (! n.empty()) self->model.organise ("Could not rename the search", [&] { return self->model.organisation().renameSavedSearch (id, n); });
                self->reload();
            };
            if (auto* owner = getParentComponent()) OrgDialog::show (*owner, s);
            return;
        }
        if (deleteRect (r).contains (e.position))
        {
            model.organise ("Could not delete the search", [&] { return model.organisation().deleteSavedSearch (ss.id); });   // Edit > Undo brings it back
            reload();
            return;
        }
        // Choosing one runs it here: words alone go into the search field; rules show as a smart query.
        const bool wordsOnly = ss.query.categories.empty() && ss.query.genres.empty() && ! ss.query.bpmMin && ! ss.query.bpmMax && ! ss.query.pitchClass && ! ss.query.minRating
                            && ! ss.query.favouritesOnly && ss.query.match == search::SmartQuery::Match::all;
        close();
        if (wordsOnly && ! ss.query.textExact && search::readsTheSame (model.vocabulary(), ss.query.text)) model.setQueryText (utf8 (ss.query.text));
        else model.showSmartQuery (ss.query, ss.name);
        return;
    }
    for (int i = 0; i < (int) recent.size(); ++i)
        if (recentRect (i).contains (e.position)) { const auto text = recent[(std::size_t) i]; close(); model.setQueryText (text); return; }
}

bool SavedSearchPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { close(); return true; }
    return false;
}

} // namespace sv::gui

namespace sv::gui {

// ---- screen 08: backup and restore -------------------------------------------------------------------------
OrganisationBackupDialog* OrganisationBackupDialog::showBackup (juce::Component& owner, AppModel& model)
{
    auto* d = new OrganisationBackupDialog (model, Kind::backup);
    d->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (d);
    d->grabKeyboardFocus();
    return d;
}

OrganisationBackupDialog* OrganisationBackupDialog::showRestore (juce::Component& owner, AppModel& model, const std::filesystem::path& file)
{
    auto* d = new OrganisationBackupDialog (model, Kind::restore);
    d->file = file;
    d->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (d);
    d->grabKeyboardFocus();
    // The whole check happens before anything changes: format, version (newer refused first), integrity,
    // structure, then every reference matched against this database. On the organisation worker (SV-R26:
    // about a second at 50,000 references); the dialogue shows its progress meanwhile.
    d->checking = true;
    d->updateButtons();
    d->startTimerHz (20);
    juce::Component::SafePointer<OrganisationBackupDialog> self (d);
    model.checkBackupLater (file, [self] (sv::Result<virt::RestorePlan> r)
    {
        if (self == nullptr) return;
        self->checking = false;
        self->stopTimer();
        if (r) self->plan = std::make_shared<const virt::RestorePlan> (std::move (*r));
        else if (r.error().code == virt::errc::cancelled) { self->close(); return; }
        else self->setRefusal (r.error());
        self->updateButtons();
        self->resized();
        self->repaint();
    });
    return d;
}

void OrganisationBackupDialog::setRefusal (const sv::Error& e)
{
    kind = Kind::refusal;
    // Reading refuses with its own codes; matching (planRestore) fails only with a database error.
    const bool newer = e.code == virt::errc::newerVersion;
    refusalTitle = newer ? "Made by a newer Sonic Vault" : juce::String::fromUTF8 ("This backup can\xE2\x80\x99t be restored");
    refusalLead = newer ? "This backup is from a newer version." : e.code == virt::errc::damaged ? "The file is damaged."
                : e.code == virt::errc::database ? "It could not be checked." : "This is not an organisation backup.";
    refusalText = utf8 (e.message);
}

juce::String OrganisationBackupDialog::progressText() const
{
    const auto& p = model.organisationJobProgress();
    const auto done = (juce::int64) p.done.load(), total = (juce::int64) p.total.load();
    auto count = [] (juce::int64 n) { return withThousands (n); };
    if (checking) return total > 0 ? "Checking the backup: " + count (done) + " of " + count (total) + " sample references matched" : juce::String::fromUTF8 ("Checking the backup\xE2\x80\xA6");
    if (stopping) return juce::String::fromUTF8 ("Stopping\xE2\x80\xA6");
    switch (p.stage.load())
    {
        case 1 + (int) virt::RestoreProgress::Stage::safetyBackup: return juce::String::fromUTF8 ("Backing up the current organisation first\xE2\x80\xA6");
        case 1 + (int) virt::RestoreProgress::Stage::icons:        return juce::String::fromUTF8 ("Storing the icons\xE2\x80\xA6");
        case 1 + (int) virt::RestoreProgress::Stage::rows:         return "Restoring: " + count (done) + " of " + count (total) + " folders and references";
        case 1 + (int) virt::RestoreProgress::Stage::undoStep:     return juce::String::fromUTF8 ("Recording the step for Undo\xE2\x80\xA6");
        default:                                                   return juce::String::fromUTF8 ("Starting\xE2\x80\xA6");
    }
}

void OrganisationBackupDialog::updateButtons()
{
    // While a check or a restore runs, Cancel stops it (a restore only until its undo step is being
    // recorded) and nothing else can be started.
    const bool recording = restoring && model.organisationJobProgress().stage.load() == 1 + (int) virt::RestoreProgress::Stage::undoStep;
    cancel.setButtonText (busy() ? "Stop" : "Cancel");
    cancel.setEnabled (! stopping && ! recording);
    primary.setEnabled (! busy());
    primary.setVisible (kind != Kind::restore || plan != nullptr);
    secondary.setVisible (! busy() && kind != Kind::backup && (kind == Kind::refusal || plan != nullptr));
}

void OrganisationBackupDialog::timerCallback()
{
    updateButtons();
    repaint();
}

OrganisationBackupDialog::OrganisationBackupDialog (AppModel& m, Kind k) : model (m), kind (k)
{
    setWantsKeyboardFocus (true);
    auto st = model.database().prepare ("SELECT sha256 FROM icons WHERE kind = 'custom' AND sha256 IS NOT NULL");
    while (st.step())
    {
        ++customIcons;
        std::error_code ec;
        const auto size = std::filesystem::file_size (model.iconFolder() / (st.text (0) + ".png"), ec);
        if (! ec) customIconBytes += (std::int64_t) size;
    }
    cancel.onClick = [this]
    {
        if (busy()) { stopping = true; model.cancelOrganisationJob(); updateButtons(); repaint(); return; }
        close();
    };
    primary.onClick = [this]
    {
        if (kind == Kind::backup) chooseFile (false);
        else if (kind == Kind::restore) doRestore();
        else close();
    };
    secondary.onClick = [this]
    {
        if (kind == Kind::refusal) { chooseFile (true); return; }
        // Save this report: the check as plain text, beside the backup.
        if (! plan) return;
        chooser = std::make_unique<juce::FileChooser> ("Save the restore report", juce::File (juce::String::fromUTF8 ((file.parent_path() / (file.stem().string() + " report.txt")).string().c_str())), "*.txt");
        juce::Component::SafePointer<OrganisationBackupDialog> self (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [self] (const juce::FileChooser& fc)
        {
            if (self == nullptr || fc.getResult() == juce::File()) return;
            const auto& p = *self->plan;
            juce::String text;
            text << "Organisation backup check\n" << juce::String::fromUTF8 (self->file.filename().string().c_str()) << "\n"
                 << "Format organisation-backup " << juce::String (p.backup.summary.version) << ", made " << juce::String (p.backup.summary.createdAt) << " by " << juce::String (p.backup.summary.createdBy) << "\n"
                 << "Integrity verified.\n" << (int) p.items.size() << " sample references: " << p.byContent << " found by content, " << p.byPath << " by library and path, " << p.unresolved << " not found.\n";
            for (auto& it : p.items) if (it.how == virt::ItemMatch::How::unresolved) text << "Not found: " << juce::String::fromUTF8 (it.description.c_str()) << "\n";
            fc.getResult().replaceWithText (text);
        });
    };
    if (kind == Kind::restore) { primary.setButtonText ("Restore"); }
    for (auto* b : { &cancel, &primary, &secondary }) addAndMakeVisible (b);
}

void OrganisationBackupDialog::close()
{
    setVisible (false);
    juce::Component::SafePointer<OrganisationBackupDialog> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

void OrganisationBackupDialog::chooseFile (bool restore)
{
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M");
    chooser = std::make_unique<juce::FileChooser> (restore ? "Choose an organisation backup" : "Save the organisation backup",
                                                   restore ? juce::File() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Organisation " + stamp + ".svorg.json"),
                                                   "*.svorg.json;*.json");
    juce::Component::SafePointer<OrganisationBackupDialog> self (this);
    const int flags = restore ? juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              : juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting;
    chooser->launchAsync (flags, [self, restore] (const juce::FileChooser& fc)
    {
        if (self == nullptr || fc.getResult() == juce::File()) return;
        const std::filesystem::path chosen = fc.getResult().getFullPathName().toStdString();
        auto* owner = self->getParentComponent();
        if (restore)
        {
            self->close();
            if (owner != nullptr) OrganisationBackupDialog::showRestore (*owner, self->model, chosen);
            return;
        }
        virt::BackupOptions bo;
        bo.iconFolder = self->model.iconFolder();
        bo.embedCustomIcons = self->embedIcons;
        bo.createdBy = std::string ("Sonic Vault ") + SV_VERSION;
        // Written on the organisation worker (SV-R26); the dialogue closes when the file is complete.
        self->primary.setEnabled (false);
        self->cancel.setEnabled (false);
        self->notice = juce::String::fromUTF8 ("Saving the backup\xE2\x80\xA6");
        self->repaint();
        auto& model = self->model;
        model.backupLater (chosen, bo, [self, &model] (sv::Result<void> r)
        {
            if (! r) model.organise ("Could not save the backup", [&] { return sv::Result<void> (r.error()); });
            if (self != nullptr) self->close();
        });
    });
}

void OrganisationBackupDialog::doRestore()
{
    if (! plan) return;
    virt::RestoreOptions ro;
    ro.mode = replace ? virt::RestoreMode::replace : virt::RestoreMode::addAsGroup;
    ro.iconFolder = model.iconFolder();
    ro.acceptUnresolved = true;              // the person has seen the list; with migration 9 they are kept as pending
    if (replace)
    {
        // Replacing: the person chose it here, and a safety backup of the current organisation comes first.
        ro.confirmReplace = true;
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S").toStdString();
        ro.safetyBackup = model.databaseFile().parent_path() / "backups" / ("Organisation before restore " + stamp + ".svorg.json");
        std::error_code ec;
        std::filesystem::create_directories (ro.safetyBackup->parent_path(), ec);
    }
    // On the organisation worker (SV-R26: 1.6 s at 50,000 references in the benchmark), with progress in
    // the footer and Stop; the dialogue closes when the restore has been kept.
    restoring = true;
    stopping = false;
    notice.clear();
    updateButtons();
    startTimerHz (20);
    juce::Component::SafePointer<OrganisationBackupDialog> self (this);
    model.restoreLater (plan, ro, [self] (sv::Result<virt::RestoreReport> r)
    {
        if (self == nullptr) return;
        self->restoring = false;
        self->stopping = false;
        self->stopTimer();
        if (r) { self->close(); return; }
        self->notice = r.error().code == virt::errc::cancelled ? juce::String ("Stopped. Nothing was changed.")
                                                              : "The restore did not happen: " + utf8 (r.error().message);
        self->updateButtons();
        self->repaint();
    });
}

juce::Rectangle<int> OrganisationBackupDialog::box() const
{
    if (kind == Kind::backup) return getLocalBounds().withSizeKeepingCentre (694, 242 + 78);   // + four more lines of "Not included"
    if (kind == Kind::refusal) return getLocalBounds().withSizeKeepingCentre (694, 234);
    if (! plan) return getLocalBounds().withSizeKeepingCentre (694, 234);     // checking
    int notFound = 0;
    if (plan) for (auto& it : plan->items) if (it.how == virt::ItemMatch::How::unresolved && notFound < 3) ++notFound;
    return getLocalBounds().withSizeKeepingCentre (820, 698 + 20 - (3 - notFound) * 30);        // + one more line under the choice
}

juce::String OrganisationBackupDialog::notIncludedText()
{
    return juce::String::fromUTF8 ("audio files and analysis; virtual samples themselves, with their recipes, saved versions and slice markers "
                                   "(a backup keeps only where each one is used); Recently Deleted; and the undo history. "
                                   "All of these stay in this library\xE2\x80\x99s database: restored into another one, references to virtual samples are listed as not found.");
}

juce::String OrganisationBackupDialog::replaceConsequenceText()
{
    return juce::String::fromUTF8 ("Replacing removes every group, folder, collection and saved search you have now (backed up first; \xE2\x8C\x98Z undoes it). "
                                   "Virtual samples that only they used are not deleted and are not moved to Recently Deleted: they stay in the library database, in no folder.");
}

// The "Not included" value (backup) or the green box's text (restore report): where it is drawn.
juce::Rectangle<float> OrganisationBackupDialog::noteArea() const
{
    const auto b = box().toFloat();
    const float x0 = b.getX() + 18, w = b.getWidth() - 36;
    if (kind == Kind::backup) return { x0 + 160, b.getY() + 52 + 14 + 42 + 30 + 4, w - 160, 6 * 19.0f };
    const float top = b.getBottom() - 58 - 12 - 82;
    return { x0 + 40, top + 10, w - 52, 82 - 20 };
}

juce::String OrganisationBackupDialog::shownNote() const
{
    if (kind == Kind::backup) return notIncludedText();
    if (kind == Kind::restore && plan != nullptr && replace) return replaceConsequenceText();
    if (kind == Kind::restore && plan != nullptr)
        return juce::String::fromUTF8 ("Restoring changes only Sonic Vault\xE2\x80\x99s organisation: groups, folders, collections, smart folders, saved searches, colours, icons and order. It never moves, copies or deletes audio files.");
    return {};
}

bool OrganisationBackupDialog::shownNoteFits() const
{
    const auto text = shownNote();
    if (text.isEmpty()) return false;
    juce::AttributedString s;
    s.append (text, theme().fontPx (kind == Kind::backup ? 15.0f : 14.5f), theme().colour (C::ink));
    s.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout layout;
    const auto area = noteArea();
    layout.createLayout (s, area.getWidth());
    return layout.getHeight() <= area.getHeight() + 0.5f && getLocalBounds().toFloat().contains (area);
}

// The button's words change with the choice, so it is laid out again (it was cut: "ace and res").
void OrganisationBackupDialog::chooseReplace (bool on)
{
    replace = on;
    primary.setButtonText (replace ? "Replace and restore" : "Restore");
    updateButtons();
    resized();
    repaint();
}

bool OrganisationBackupDialog::primaryButtonWhole() const
{
    return primary.isVisible() && primary.getWidth() >= primary.idealWidth() && box().contains (primary.getBounds())
        && (! cancel.isVisible() || ! primary.getBounds().intersects (cancel.getBounds()));
}

void OrganisationBackupDialog::resized()
{
    const auto b = box();
    const int fy = b.getBottom() - 58 + 12;
    if (kind == Kind::refusal) { primary.setButtonText ("OK"); secondary.setButtonText (juce::String::fromUTF8 ("Choose another file\xE2\x80\xA6")); cancel.setVisible (false); }
    if (kind == Kind::backup) secondary.setVisible (false);
    const int pw = primary.idealWidth(), cw = cancel.idealWidth(), sw = secondary.idealWidth();
    primary.setBounds (b.getRight() - 18 - pw, fy, pw, 34);
    if (kind == Kind::refusal) secondary.setBounds (primary.getX() - 10 - sw, fy, sw, 34);
    else
    {
        cancel.setBounds (primary.getX() - 10 - cw, fy, cw, 34);
        secondary.setBounds (b.getX() + 18, fy, sw, 34);
    }
}

bool OrganisationBackupDialog::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (cancel.isEnabled()) cancel.triggerClick(); return true; }
    return true;
}

void OrganisationBackupDialog::mouseUp (const juce::MouseEvent& e)
{
    if (busy()) return;
    if (replaceBox.contains (e.position)) chooseReplace (true);
    else if (addBox.contains (e.position)) chooseReplace (false);
    else if (iconsBox.contains (e.position)) { embedIcons = ! embedIcons; repaint(); }
}

void OrganisationBackupDialog::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::scrim));
    const auto b = box().toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.6f), 60, { 0, 24 }).drawForRectangle (g, box());
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (b, 12);
    g.setColour (t.colour (C::line));
    g.fillRect (b.getX(), b.getY() + 51, b.getWidth(), 1.0f);
    g.fillRect (b.getX(), b.getBottom() - 58, b.getWidth(), 1.0f);
    g.drawRoundedRectangle (b.reduced (0.5f), 12, 1);
    const float x0 = b.getX() + 18, w = b.getWidth() - 36;
    const auto tf = t.fontPx (18, Weight::bold);
    const juce::String title = kind == Kind::backup ? "Back up organisation" : kind == Kind::restore ? "Restore organisation" : refusalTitle;
    t.drawIcon (g, kind == Kind::refusal ? "ui.not-allowed" : "ui.restore", { x0, b.getY() + 17, 18, 18 }, kind == Kind::refusal ? t.colour (C::coral) : t.colour (C::sel));
    g.setColour (t.colour (C::ink));
    g.setFont (tf);
    g.drawText (title, juce::Rectangle<float> (x0 + 30, b.getY(), w - 30, 52), juce::Justification::centredLeft);
    if (kind == Kind::restore)
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (15, Weight::medium));
        g.drawText (juce::String::fromUTF8 ("\xE2\x80\x94 check before anything changes"), juce::Rectangle<float> (x0 + 30 + textWidth (tf, title) + 12, b.getY(), 400, 52), juce::Justification::centredLeft);
    }
    auto kv = [&] (const juce::String& k, const juce::String& v, float y, juce::Colour colour, bool bold = false)
    {
        g.setColour (t.colour (C::ink2));
        g.setFont (t.fontPx (15));
        g.drawText (k, juce::Rectangle<float> (x0, y, 160, 29), juce::Justification::centredLeft);
        g.setColour (colour);
        g.setFont (t.fontPx (15, bold ? Weight::semibold : Weight::regular));
        g.drawFittedText (v, juce::Rectangle<float> (x0 + 160, y, w - 160, 29).toNearestInt(), juce::Justification::centredLeft, 2, 1.0f);
    };
    if (kind == Kind::backup)
    {
        float y = b.getY() + 52 + 14;
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (15));
        g.drawText ("Includes", juce::Rectangle<float> (x0, y, 160, 29), juce::Justification::centredLeft);
        {
            // Two lines at the size of the rest (it was squeezed into one row's height and drawn small).
            juce::AttributedString s;
            s.append ("groups, folders, collections, smart folders, saved searches, colours, icons and order", t.fontPx (15), t.colour (C::ink));
            s.setWordWrap (juce::AttributedString::byWord);
            s.draw (g, { x0 + 160, y + 4, w - 160, 38 });
        }
        y += 42;
        iconsBox = { x0 + 160, y + 5, 20, 20 };
        g.setColour (embedIcons ? t.colour (C::sel) : t.colour (C::ink3));
        if (embedIcons) g.fillRoundedRectangle (iconsBox.reduced (1), 4); else g.drawRoundedRectangle (iconsBox.reduced (1), 4, 2);
        if (embedIcons)
        {
            juce::Path tick; tick.startNewSubPath (iconsBox.getX() + 5, iconsBox.getCentreY()); tick.lineTo (iconsBox.getX() + 9, iconsBox.getCentreY() + 4); tick.lineTo (iconsBox.getRight() - 4, iconsBox.getY() + 6);
            g.setColour (t.colour (C::selInk)); g.strokePath (tick, juce::PathStrokeType (2.2f));
        }
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (15));
        g.drawText ("Your PNG icons", juce::Rectangle<float> (x0, y, 160, 29), juce::Justification::centredLeft);
        g.setColour (t.colour (C::ink));
        g.drawText ("Include them in the file (" + juce::String (customIcons) + (customIcons == 1 ? " icon, " : " icons, ") + juce::String ((int) std::lround ((double) customIconBytes / 1024.0)) + " kB)",
                    juce::Rectangle<float> (x0 + 190, y, w - 190, 29), juce::Justification::centredLeft);
        y += 30;
        // Everything a backup does not carry, in words (Q74 open): wrapped in its own area, never cut.
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (15));
        g.drawText ("Not included", juce::Rectangle<float> (x0, y, 160, 29), juce::Justification::centredLeft);
        {
            juce::AttributedString s;
            s.append (notIncludedText(), t.fontPx (15), t.colour (C::ink));
            s.setWordWrap (juce::AttributedString::byWord);
            s.draw (g, noteArea());
        }
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14.5f));
        g.drawText (notice.isNotEmpty() ? notice : juce::String ("One JSON file with a checksum."), juce::Rectangle<float> (x0, b.getBottom() - 58, 400, 58), juce::Justification::centredLeft);
        return;
    }
    if (kind == Kind::refusal)
    {
        const auto box2 = juce::Rectangle<float> (x0, b.getY() + 52 + 14, w, 62);
        g.setColour (t.colour (C::dangerBg)); g.fillRoundedRectangle (box2, 8);
        g.setColour (t.colour (C::dangerBorder)); g.drawRoundedRectangle (box2.reduced (0.5f), 8, 1);
        juce::AttributedString s;
        s.append (refusalLead + " ", t.fontPx (14.5f, Weight::bold), t.colour (C::dangerInk));
        s.append (refusalText, t.fontPx (14.5f), t.colour (C::dangerInk));
        s.setWordWrap (juce::AttributedString::byWord);
        s.draw (g, box2.reduced (12, 9));
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14.5f));
        g.drawText ("Nothing was changed.", juce::Rectangle<float> (x0, box2.getBottom() + 10, w, 22), juce::Justification::centredLeft);
        return;
    }
    if (! plan)
    {
        // Checking on the worker (SV-R26): what is being done, how far, and Stop.
        g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (15, Weight::semibold));
        g.drawText (utf8 (file.filename().string()), juce::Rectangle<float> (x0, b.getY() + 52 + 14, w, 26), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14.5f));
        g.drawText (progressText(), juce::Rectangle<float> (x0, b.getY() + 52 + 44, w, 24), juce::Justification::centredLeft, true);
        const auto& p = model.organisationJobProgress();
        const auto total = p.total.load(), done = std::min (p.done.load(), total);
        const auto bar = juce::Rectangle<float> (x0, b.getY() + 52 + 78, w, 6);
        g.setColour (t.colour (C::well)); g.fillRoundedRectangle (bar, 3);
        if (total > 0) { g.setColour (t.colour (C::sel)); g.fillRoundedRectangle (bar.withWidth (w * (float) done / (float) total), 3); }
        g.setColour (t.colour (C::ink3)); g.setFont (t.fontPx (14));
        g.drawText ("Nothing changes until you choose Restore.", juce::Rectangle<float> (x0, b.getY() + 52 + 92, w, 24), juce::Justification::centredLeft, true);
        return;
    }
    const auto& sm = plan->backup.summary;
    float y = b.getY() + 52 + 12;
    kv ("File", utf8 (file.filename().string()), y, t.colour (C::ink), true); y += 29;
    kv ("Made", readableTime (sm.createdAt) + " by " + utf8 (sm.createdBy) + juce::String::fromUTF8 (" \xC2\xB7 format organisation-backup ") + utf8 (sm.version), y, t.colour (C::ink)); y += 29;
    kv ("Integrity", juce::String::fromUTF8 ("\xE2\x9C\x93 Verified \xE2\x80\x94 the file is complete and unchanged"), y, t.colour (C::sel), true); y += 29 + 8;
    // Three cards: groups and folders, collections and projects, smart folders and saved searches.
    const float cw = (w - 2 * 9) / 3;
    const juce::String cards[3][2] = {
        { juce::String (sm.groups) + (sm.groups == 1 ? " group" : " groups") + juce::String::fromUTF8 (" \xC2\xB7 ") + juce::String (sm.folders) + (sm.folders == 1 ? " folder" : " folders"), "nested up to " + juce::String (sm.deepest) + " levels" },
        { juce::String (sm.collections) + (sm.collections == 1 ? " collection" : " collections"), "and " + juce::String (sm.songProjects) + " song, " + juce::String (sm.packProjects) + " pack project" + (sm.packProjects == 1 ? "" : "s") },
        { juce::String (sm.smartFolders) + juce::String::fromUTF8 (" smart \xC2\xB7 ") + juce::String (sm.savedSearches) + " saved", juce::String::fromUTF8 ("smart folders \xC2\xB7 saved searches") } };
    for (int i = 0; i < 3; ++i)
    {
        const auto c = juce::Rectangle<float> (x0 + (float) i * (cw + 9), y, cw, 62);
        g.setColour (t.colour (C::well)); g.fillRoundedRectangle (c, 8);
        g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (20, Weight::bold));
        g.drawText (cards[i][0], juce::Rectangle<float> (c.getX() + 12, c.getY() + 8, cw - 24, 26), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14.5f));
        g.drawText (cards[i][1], juce::Rectangle<float> (c.getX() + 12, c.getY() + 34, cw - 24, 20), juce::Justification::centredLeft, true);
    }
    y += 62 + 12;
    const int refs = (int) plan->items.size();
    g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (15, Weight::semibold));
    g.drawText (withThousands (refs) + " sample references", juce::Rectangle<float> (x0, y, w, 22), juce::Justification::centredLeft);
    y += 22 + 8;
    const std::tuple<int, juce::String, C, bool> bars[] = {
        { plan->byContent, "Found by content (the same file, wherever it is now)", C::sel, false },
        { plan->byPath + plan->changed + plan->otherLibrary, "Found by library and path (not yet hashed when backed up)", C::sky, false },
        { plan->unresolved, juce::String::fromUTF8 ("Not found \xE2\x80\x94 kept as pending, matched when they turn up"), C::coral, true } };
    for (auto& [n, text, colour, bold] : bars)
    {
        const auto track = juce::Rectangle<float> (x0 + 8, y + 12, 218, 9);
        g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (track, 4.5f);
        g.setColour (t.colour (colour)); g.fillRoundedRectangle (track.withWidth (std::max (6.0f, refs > 0 ? 218.0f * (float) n / (float) refs : 0.0f)), 4.5f);
        g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (15, bold ? Weight::semibold : Weight::regular));
        g.drawText (text, juce::Rectangle<float> (x0 + 260, y, w - 300, 34), juce::Justification::centredLeft, true);
        g.setFont (t.fontPx (15, Weight::semibold));
        g.drawText (withThousands (n), juce::Rectangle<float> (b.getRight() - 18 - 80, y, 72, 34), juce::Justification::centredRight);
        y += 34;
    }
    int listed = 0;
    for (auto& it : plan->items)
    {
        if (it.how != virt::ItemMatch::How::unresolved || listed >= 3) continue;
        ++listed;
        t.drawIcon (g, "ui.pending", { x0 + 8, y + 7, 16, 16 }, t.colour (C::coral));
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14.5f));
        g.drawText (utf8 (it.description), juce::Rectangle<float> (x0 + 46, y, w - 60, 30), juce::Justification::centredLeft, true);
        g.setColour (t.colour (C::line).withAlpha (0.5f)); g.fillRect (x0, y + 29, w, 1.0f);
        y += 30;
    }
    y += 12;
    // The choice: adding as a new group is first and chosen by default (D-37).
    const float rw = (w - 10) / 2;
    addBox = { x0, y, rw, 84 };
    replaceBox = { x0 + rw + 10, y, rw, 84 };
    auto option = [&] (juce::Rectangle<float> r, bool on, const juce::String& head, const juce::String& text)
    {
        g.setColour (on ? t.colour (C::safeBg) : t.colour (C::well)); g.fillRoundedRectangle (r, 8);
        g.setColour (on ? t.colour (C::sel) : t.colour (C::line)); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1);
        const auto dot = juce::Rectangle<float> (r.getX() + 13, r.getY() + 13, 18, 18);
        g.setColour (on ? t.colour (C::sel) : t.colour (C::ink3)); g.drawEllipse (dot.reduced (1), 2);
        if (on) g.fillEllipse (dot.reduced (5));
        g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (15, Weight::semibold));
        g.drawText (head, juce::Rectangle<float> (r.getX() + 41, r.getY() + 10, r.getWidth() - 50, 22), juce::Justification::centredLeft);
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14.5f));
        g.drawFittedText (text, juce::Rectangle<float> (r.getX() + 41, r.getY() + 32, r.getWidth() - 52, 44).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    };
    option (addBox, ! replace, "Add as a new group", juce::String::fromUTF8 ("\xE2\x80\x9CRestored ") + juce::Time::getCurrentTime().formatted ("%e %b %Y").trim() + juce::String::fromUTF8 ("\xE2\x80\x9D, beside what you have now. Nothing you have changes."));
    option (replaceBox, replace, "Replace my organisation", juce::String::fromUTF8 ("Your current organisation is backed up first, and \xE2\x8C\x98Z undoes the restore."));
    y += 84 + 12;
    // The box under the choice: what a restore changes; with "Replace my organisation" chosen, what replacing does
    // (amber: it removes what is there now, and leaves the replaced folders' own virtual samples in no folder).
    const auto safe = juce::Rectangle<float> (x0, b.getBottom() - 58 - 12 - 82, w, 82);
    g.setColour (replace ? t.colour (C::warnBg) : t.colour (C::safeBg)); g.fillRoundedRectangle (safe, 8);
    g.setColour (replace ? t.colour (C::warnBorder) : t.colour (C::safeBorder)); g.drawRoundedRectangle (safe.reduced (0.5f), 8, 1);
    t.drawIcon (g, replace ? "ui.missing" : "ui.lock", { safe.getX() + 12, safe.getY() + 12, 18, 18 }, replace ? t.colour (C::warnInk) : t.colour (C::sel));
    {
        juce::AttributedString s;
        s.append (shownNote(), t.fontPx (14.5f), replace ? t.colour (C::warnInk) : t.colour (C::safeInk));
        s.setWordWrap (juce::AttributedString::byWord);
        s.draw (g, noteArea());
    }
    if (replace) primary.setButtonText ("Replace and restore"); else primary.setButtonText ("Restore");
    // The footer while the restore runs on the worker, or after it was stopped or failed (SV-R26).
    if (restoring || notice.isNotEmpty())
    {
        const auto area = juce::Rectangle<float> (x0, b.getBottom() - 58, (float) cancel.getX() - x0 - 16, 58);
        if (restoring)
        {
            const auto& p = model.organisationJobProgress();
            const auto total = p.total.load(), done = std::min (p.done.load(), total);
            const auto bar = juce::Rectangle<float> (area.getX(), area.getCentreY() + 8, std::min (area.getWidth(), 260.0f), 6);
            g.setColour (t.colour (C::well)); g.fillRoundedRectangle (bar, 3);
            if (total > 0) { g.setColour (t.colour (C::sel)); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) done / (float) total), 3); }
            g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14));
            g.drawText (progressText(), area.withTrimmedBottom (22), juce::Justification::bottomLeft, true);
        }
        else
        {
            g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (14.5f));
            g.drawFittedText (notice, area.toNearestInt(), juce::Justification::centredLeft, 2, 1.0f);
        }
    }
}

} // namespace sv::gui

namespace sv::gui {

// ---- component 9: the inspector's Folder / Collection tab (screens 01 and 07) ------------------------------
// Metrics of `.insp` in design/organisation/src/org.css: 22 px title with a 26 px icon, the sub-line, boxes on
// the well colour with 12 px padding and a 13 px heading, two-column key/value rows (150 px keys), the warning
// box, the buttons row and the "safe" note.
namespace {
juce::String builtinIconWord (const std::string& key)
{
    for (auto& w : categoryIcons) if (key == w.key) return w.word;
    for (auto& w : genreIcons) if (key == w.key) return w.word;
    for (auto& w : interfaceIcons) if (key == w.key) return w.word;
    return utf8 (key);
}
} // namespace

NodeInspector::NodeInspector (AppModel& m) : model (m)
{
    duplicate.onClick = [this]
    {
        const virt::NodeId id { info.node };
        model.organise ("Could not duplicate it", [&]() -> sv::Result<void> { auto r = model.organisation().duplicate (id); if (! r) return r.error(); return {}; });
    };
    colourIcon.onClick = [this] { if (onColourAndIcon && info.node > 0) onColourAndIcon (info.node); };
    addChildComponent (duplicate);
    addChildComponent (colourIcon);
}

juce::String NodeInspector::tabName() const
{
    return info.kind == virt::NodeKind::collection ? "Collection" : info.kind == virt::NodeKind::folder ? "Folder" : "Project";
}

void NodeInspector::update()
{
    info = {};
    const auto& src = model.source();
    if (! model.organisationSidebar() || src.kind != SourceKind::collection || src.nodeId <= 0) { repaint(); return; }
    auto& o = model.organisation();
    auto node = o.node (virt::NodeId { src.nodeId });
    if (! node || ! virt::holdsItems (node->kind)) { repaint(); return; }
    info.node = src.nodeId;
    info.kind = node->kind;
    info.name = utf8 (node->name);
    if (node->description) info.description = utf8 (*node->description);
    if (auto label = o.label (node->id))
    {
        juce::StringArray parts;
        for (auto& p : label->path) parts.add (utf8 (p));
        info.where = parts.joinIntoString (juce::String::fromUTF8 (" \xE2\x80\xBA "));
    }
    // Appearance: the colour by its name among the approved swatches, the icon by its word.
    static const char* swatchNames[] = { "No colour", "Teal", "Amber", "Coral", "Violet", "Sky", "Gold", "Green", "Pink", "Grey" };
    if (node->colour)
    {
        info.colour = juce::Colour::fromString ("ff" + juce::String (node->colour->substr (1)));
        info.colourName = utf8 (*node->colour);
        const auto swatches = organisationSwatches (true);
        for (std::size_t i = 1; i < swatches.size(); ++i)
            if (swatches[i] && swatches[i]->getARGB() == info.colour->getARGB()) info.colourName = swatchNames[i];
    }
    else info.colourName = "No colour";
    if (node->icon)
    {
        if (node->icon->kind == virt::IconRef::Kind::builtin) { info.iconKey = node->icon->key; info.iconName = builtinIconWord (node->icon->key) + " (built-in)"; }
        else { info.customIcon = (model.iconFolder() / (node->icon->key + ".png")).string(); info.iconName = "Your PNG icon"; }
    }
    else info.iconName = "None";
    // Contents: one node's rows, by indexed queries.
    auto& db = model.database();
    auto count = [&] (const char* sql) { auto st = db.prepare (sql); st.bind (1, info.node); return st.step() ? st.int64 (0) : std::int64_t (0); };
    info.originals = count ("SELECT count(*) FROM collection_items WHERE node_id = ?1 AND item_kind = 'original'");
    info.virtuals = count ("SELECT count(*) FROM collection_items WHERE node_id = ?1 AND item_kind = 'virtual'");
    info.subFolders = count ("SELECT count(*) FROM collection_nodes WHERE parent_id = ?1 AND trashed_at IS NULL");
    if (o.capabilities().pendingItems) info.pending = count ("SELECT count(*) FROM collection_pending_items WHERE node_id = ?1");
    {
        auto st = db.prepare ("SELECT count(*), COALESCE(group_concat(DISTINCT l.name), '') FROM collection_items i JOIN sample_files s ON s.id = i.sample_id"
                              " JOIN libraries l ON l.id = s.library_id WHERE i.node_id = ?1 AND l.state = 'offline'");
        st.bind (1, info.node);
        if (st.step()) { info.offline = st.int64 (0); info.offlineLibraries = utf8 (st.text (1)).replace (",", ", "); }
    }
    {
        // Linked (D-09): virtual samples here that other folders reference too, and where.
        auto st = db.prepare ("SELECT count(DISTINCT i.virtual_id), COALESCE(group_concat(DISTINCT n.name), '') FROM collection_items i"
                              " JOIN collection_items j ON j.virtual_id = i.virtual_id AND j.node_id <> i.node_id"
                              " JOIN collection_nodes n ON n.id = j.node_id WHERE i.node_id = ?1 AND i.item_kind = 'virtual'");
        st.bind (1, info.node);
        if (st.step()) { info.linked = st.int64 (0); info.linkedWith = utf8 (st.text (1)).replace (",", ", "); }
    }
    // Screen 07 draws the buttons for a collection; screen 01 draws none for a folder.
    const bool collection = info.kind == virt::NodeKind::collection;
    duplicate.setVisible (collection);
    colourIcon.setVisible (collection);
    resized();
    repaint();
}

void NodeInspector::resized()
{
    // The buttons sit under the boxes (paint computes where; contentHeight is the layout's result).
    repaint();
}

void NodeInspector::paint (juce::Graphics& g)
{
    const auto& t = theme();
    if (info.node <= 0) return;
    const float w = (float) getWidth();
    float y = 4;
    // Title: the node's icon in its colour, and its name.
    const auto accent = info.colour.value_or (t.colour (C::ink2));
    const auto iconBox = juce::Rectangle<float> (0, y, 22, 22);              // `.insp h2 svg`: 22 px, 10 px gap
    if (! info.customIcon.empty())
    {
        const auto image = juce::ImageCache::getFromFile (juce::File (utf8 (info.customIcon)));
        if (image.isValid()) g.drawImage (image, iconBox);
    }
    else t.drawIcon (g, info.iconKey.empty() ? (info.kind == virt::NodeKind::collection ? std::string ("ui.collection") : std::string ("ui.folder")) : info.iconKey, iconBox, accent);
    g.setColour (t.colour (C::ink));
    g.setFont (t.fontPx (18, Weight::bold));                                  // `.insp h2`: 18 px bold
    g.drawText (info.name, juce::Rectangle<float> (32, y, w - 32, 22), juce::Justification::centredLeft, true);
    y += 22 + 6;                                                              // `.sub` margin: 6 px above, 14 below
    const bool collection = info.kind == virt::NodeKind::collection;
    const juce::String sub = collection ? juce::String ("An ordered list of samples, like a crate. Collections have no sub-folders; use folders to nest.")
                                        : utf8 (kindWordOf (info.kind)).substring (0, 1).toUpperCase() + utf8 (kindWordOf (info.kind)).substring (1)
                                          + (info.where.isNotEmpty() ? " in " + info.where : juce::String());
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (14.5f));
    juce::AttributedString subText;
    subText.append (sub, t.fontPx (14.5f), t.colour (C::ink2));
    subText.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout subLayout;
    subLayout.createLayout (subText, w);
    subLayout.draw (g, { 0, y, w, subLayout.getHeight() });
    y += subLayout.getHeight() + 14;
    // A box with a heading and key/value rows.
    // A box (`.box`: the well colour, 8 px corners, 12 px padding; `.box h4`: 14 px, ink3, 8 px below) with
    // key/value rows (`.kv`: 112 px keys, 10 px column gap, 9 px row gap, 15 px text). `mark` draws a swatch
    // (26 px, `.sw-big`) or an 18 px icon before a row's value; `tall` rows are 26 px high for the swatch.
    auto box = [&] (const juce::String& heading, const std::vector<std::pair<juce::String, std::pair<juce::String, juce::Colour>>>& rows,
                    std::function<float (juce::Rectangle<float>, int)> mark = {}, int tallRow = -1)
    {
        constexpr float pad = 12, headH = 18, rowH = 20, gapY = 9, keyW = 112, gapX = 10;
        float h = pad + headH + 8 + pad - gapY;
        for (int i = 0; i < (int) rows.size(); ++i) h += (i == tallRow ? 26.0f : rowH) + gapY;
        const auto r = juce::Rectangle<float> (0, y, w, h);
        g.setColour (t.colour (C::well)); g.fillRoundedRectangle (r, 8);
        g.setColour (t.colour (C::ink3)); g.setFont (t.fontPx (14, Weight::semibold));
        g.drawText (heading, juce::Rectangle<float> (pad, y + pad, w - 2 * pad, headH), juce::Justification::centredLeft);
        float ry = y + pad + headH + 8;
        const float vx = pad + keyW + gapX;
        int i = 0;
        for (auto& [k, v] : rows)
        {
            const float rh = i == tallRow ? 26.0f : rowH;
            g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (15));
            g.drawText (k, juce::Rectangle<float> (pad, ry, keyW, rh), juce::Justification::centredLeft);
            const float indent = mark ? mark ({ vx, ry, rh, rh }, i) : 0.0f;
            g.setColour (v.second); g.setFont (t.fontPx (15));
            g.drawFittedText (v.first, juce::Rectangle<float> (vx + indent, ry, w - vx - pad - indent, rh).toNearestInt(), juce::Justification::centredLeft, 1, 0.9f);
            ry += rh + gapY;
            ++i;
        }
        y += h + 12;
    };
    const auto ink = t.colour (C::ink);
    const juce::String samples = juce::String (info.originals) + (info.originals == 1 ? " original, " : " originals, ") + juce::String (info.virtuals) + " virtual";
    if (! collection)
    {
        // Screen 01: Appearance (the colour square and the icon before their names), then Contents.
        box ("Appearance", { { "Colour", { info.colourName, ink } }, { "Icon", { info.iconName, ink } } }, [&] (juce::Rectangle<float> r, int row) -> float
        {
            if (row == 0)
            {
                if (! info.colour) return 0;
                g.setColour (*info.colour); g.fillRoundedRectangle (r, 7);       // `.sw-big`: 26 px, 7 px corners
                return r.getWidth() + 10;
            }
            const auto icon = r.withSizeKeepingCentre (18, 18).withX (r.getX());
            if (! info.customIcon.empty())
            {
                const auto image = juce::ImageCache::getFromFile (juce::File (utf8 (info.customIcon)));
                if (! image.isValid()) return 0;
                g.drawImage (image, icon);
                return 26;
            }
            if (info.iconKey.empty()) return 0;
            t.drawIcon (g, info.iconKey, icon, accent);
            return 26;
        }, info.colour ? 0 : -1);
        std::vector<std::pair<juce::String, std::pair<juce::String, juce::Colour>>> rows { { "Samples", { samples, ink } } };
        if (info.offline > 0) rows.push_back ({ "Offline", { juce::String (info.offline) + " (" + info.offlineLibraries + ")", ink } });
        if (info.pending > 0) rows.push_back ({ "Not found", { juce::String (info.pending) + juce::String::fromUTF8 (" \xE2\x80\x94 kept, waiting to be matched"), t.colour (C::dangerInk) } });
        rows.push_back ({ "Order", { info.subFolders == 0 ? juce::String ("Manual") : juce::String ("Each sub-folder in its own order"), ink } });
        rows.push_back ({ "Sub-folders", { info.subFolders == 0 ? juce::String ("none") : juce::String (info.subFolders), ink } });
        box ("Contents", rows);
        if (info.description.isNotEmpty())
        {
            juce::AttributedString d;
            d.append (info.description, t.fontPx (15), ink);
            d.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout l;
            l.createLayout (d, w - 24);
            const auto r = juce::Rectangle<float> (0, y, w, 12 + 18 + 8 + l.getHeight() + 12);
            g.setColour (t.colour (C::well)); g.fillRoundedRectangle (r, 8);
            g.setColour (t.colour (C::ink3)); g.setFont (t.fontPx (14, Weight::semibold));
            g.drawText ("Description", juce::Rectangle<float> (12, y + 12, w - 24, 18), juce::Justification::centredLeft);
            l.draw (g, { 12, y + 38, w - 24, l.getHeight() });
            y += r.getHeight() + 12;
        }
    }
    else
    {
        // Screen 07: Contents, the not-found warning, the buttons, the note.
        std::vector<std::pair<juce::String, std::pair<juce::String, juce::Colour>>> rows { { "Samples", { samples, ink } } };
        if (info.linked > 0) rows.push_back ({ "Linked", { juce::String (info.linked) + " shared with " + info.linkedWith, ink } });
        if (info.offline > 0) rows.push_back ({ "Offline", { juce::String (info.offline) + " (" + info.offlineLibraries + ")", ink } });
        if (info.pending > 0) rows.push_back ({ "Not found", { juce::String (info.pending) + juce::String::fromUTF8 (" \xE2\x80\x94 kept, waiting to be matched"), t.colour (C::dangerInk) } });
        box ("Contents", rows);
        findLink = {};
        if (info.pending > 0)
        {
            juce::AttributedString warn;
            warn.append (juce::String (info.pending) + (info.pending == 1 ? " sample from your backup was not found. " : " samples from your backup were not found. "),
                         t.fontPx (14.5f, Weight::bold), t.colour (C::warnInk));
            warn.append (juce::String (info.pending == 1 ? "It stays" : "They stay") + " in the list and " + (info.pending == 1 ? "is" : "are")
                         + " matched automatically when " + (info.pending == 1 ? "its drive or file returns" : "their drive or files return") + " (by content, then by path). ",
                         t.fontPx (14.5f), t.colour (C::warnInk));
            warn.append (juce::String::fromUTF8 ("Find it\xE2\x80\xA6"), t.fontPx (14.5f, Weight::semibold), t.colour (C::warnInk));
            warn.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout l;
            l.createLayout (warn, w - 24);
            const auto r = juce::Rectangle<float> (0, y, w, l.getHeight() + 22);
            g.setColour (t.colour (C::warnBg)); g.fillRoundedRectangle (r, 9);
            g.setColour (t.colour (C::warnBorder)); g.drawRoundedRectangle (r.reduced (0.5f), 9, 1);
            l.draw (g, r.reduced (12, 11));
            // "Find it…" is the end of the last line: the click area is that line's right end.
            const auto& last = l.getLine (l.getNumLines() - 1);
            const auto lb = last.getLineBounds();
            findLink = { r.getX() + 12 + lb.getRight() - 64, r.getY() + 11 + lb.getY(), 64, lb.getHeight() };
            g.fillRect (findLink.getX(), findLink.getBottom() - 2, findLink.getWidth(), 1.0f);
            y += r.getHeight() + 12;
        }
    }
    // A collection's buttons (screen 07), then the note. Placed where the boxes end (known only here).
    if (collection)
    {
        const int dw = duplicate.idealWidth(), cw = colourIcon.idealWidth();
        if (duplicate.getY() != (int) y || duplicate.getWidth() != dw)
        {
            duplicate.setBounds (0, (int) y, dw, 34);
            colourIcon.setBounds (dw + 8, (int) y, cw, 34);
        }
        y += 34 + 12;
    }
    const juce::String note = collection ? juce::String ("Removing a sample from a collection removes the reference only. The audio file is never touched.")
                                         : juce::String ("Folders hold references. Moving, renaming, recolouring or deleting a folder never moves, renames or deletes your audio files.");
    juce::AttributedString n;
    n.append (note, t.fontPx (14.5f), t.colour (C::safeInk));
    n.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout l;
    l.createLayout (n, w - 52);
    const auto safe = juce::Rectangle<float> (0, y, w, l.getHeight() + 20);     // `.safe`: 10 px 12 px padding
    g.setColour (t.colour (C::safeBg)); g.fillRoundedRectangle (safe, 8);
    g.setColour (t.colour (C::safeBorder)); g.drawRoundedRectangle (safe.reduced (0.5f), 8, 1);
    t.drawIcon (g, "ui.lock", { 12, y + 11, 18, 18 }, t.colour (C::sel));     // `.safe svg`: 18 px, 10 px gap
    l.draw (g, { 40, y + 10, w - 52, l.getHeight() });
}

void NodeInspector::mouseUp (const juce::MouseEvent& e)
{
    // "Find it…": the first not-found reference in the list, selected (its row says where it was).
    if (! findLink.isEmpty() && findLink.expanded (4).contains (e.position))
        for (int i = 0; i < (int) model.resultCount(); ++i)
            if (auto* r = model.manualRow (i); r && r->kind == AppModel::ManualRow::Kind::pending) { model.select (i, false); return; }
}

// ==================================================================================================
// D-51 (AV-7): a virtual sample's Info tab
// ==================================================================================================
namespace {
constexpr float vPad = 12, vHead = 18, vRow = 22, vTall = 30, vGap = 9, vKey = 112, vGapX = 10, vNotesH = 92;
const char* const virtualKeys[] = { "Name", "Rating", "Favourite", "Colour", "Versions", "Places" };
float rowHeight (int i) { return i == 0 ? vTall : vRow; }
}

VirtualInspector::VirtualInspector (AppModel& m) : model (m)
{
    const auto& t = theme();
    for (auto* e : { &name, &notes })
    {
        e->setFont (t.fontPx (15));
        e->setColour (juce::TextEditor::backgroundColourId, t.colour (C::panel));
        e->setColour (juce::TextEditor::outlineColourId, t.colour (C::line));
        e->setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
        e->setColour (juce::TextEditor::textColourId, t.colour (C::ink));
        e->setColour (juce::CaretComponent::caretColourId, t.colour (C::sel));
        e->setIndents (8, 5);
        addChildComponent (*e);
    }
    name.setJustification (juce::Justification::centredLeft);
    name.setTitle ("Name of the virtual sample");
    name.onReturnKey = [this] { commitName(); };
    name.onFocusLost = [this] { commitName(); };
    name.onEscapeKey = [this] { name.setText (utf8 (info.name), false); };
    notes.setMultiLine (true, true);
    notes.setReturnKeyStartsNewLine (true);
    notes.setTitle ("Notes of the virtual sample");
    notes.setTextToShowWhenEmpty ("notes", t.colour (C::ink3));
    notes.onFocusLost = [this] { commitNotes(); };
    open.onClick = [this] { if (onOpenInEditor) onOpenInEditor(); };
    addChildComponent (open);
}

void VirtualInspector::update()
{
    const auto id = model.organisationSidebar() ? model.selectedVirtualId() : std::nullopt;
    virt::VirtualSampleInfo next;
    if (id)
        if (auto i = virt::virtualSampleInfo (model.organisation().database(), *id); i && ! i->trashed) next = std::move (*i);
    const bool other = next.id != info.id;
    info = std::move (next);
    if (other) scrollY = 0;
    // A field being typed in keeps its text; another sample, or one not being edited, shows the stored value.
    if (other || ! name.hasKeyboardFocus (true)) name.setText (utf8 (info.name), false);
    if (other || ! notes.hasKeyboardFocus (true)) notes.setText (utf8 (info.notes.value_or ("")), false);
    for (juce::Component* c : { (juce::Component*) &name, (juce::Component*) &notes, (juce::Component*) &open }) c->setVisible (info.id > 0);
    resized();
    repaint();
}

void VirtualInspector::edit (const virt::VirtualSampleEdit& e)
{
    if (info.id <= 0) return;
    const auto id = info.id;
    model.organise ("Could not change the virtual sample", [&] { return virt::editVirtualSample (model.organisation(), [this] { return model.writesBlocked(); }, id, e); });
    update();
}

void VirtualInspector::commitName()
{
    const auto text = name.getText().trim().toStdString();
    if (info.id <= 0 || text == info.name) return;
    if (text.empty()) { name.setText (utf8 (info.name), false); return; }   // an empty name is not saved
    virt::VirtualSampleEdit e; e.name = text;
    edit (e);
}

void VirtualInspector::commitNotes()
{
    const auto text = notes.getText().toStdString();
    if (info.id <= 0 || text == info.notes.value_or ("")) return;
    virt::VirtualSampleEdit e; e.notes = text.empty() ? std::optional<std::string> {} : std::optional<std::string> (text);
    edit (e);
}

void VirtualInspector::resized()
{
    if (info.id <= 0) return;
    const float w = (float) getWidth();
    // The same geometry paint() uses: title (22) + 6, the source text (two lines reserved, more when it needs them), 14, then the box.
    const float boxY = detailsBoxTop();
    const float vx = vPad + vKey + vGapX;
    float boxH = vPad + vHead + 8 + vPad - vGap;
    for (int i = 0; i < 6; ++i) boxH += rowHeight (i) + vGap;
    notesTop = boxY + boxH + 12;
    buttonTop = notesTop + vPad + vHead + 8 + vNotesH + vPad + 12;
    // The content (paint() measures the note at its end); scrolled by scrollY.
    scrollY = juce::jlimit (0.0f, std::max (0.0f, contentHeight - (float) getHeight()), scrollY);
    name.setBounds (juce::Rectangle<float> (vx, boxY + vPad + vHead + 8 - scrollY, w - vx - vPad, vTall).toNearestInt());
    notes.setBounds (juce::Rectangle<float> (vPad, notesTop + vPad + vHead + 8 - scrollY, w - 2 * vPad, vNotesH).toNearestInt());
    open.setBounds (0, (int) (buttonTop - scrollY), open.idealWidth(), 34);
}

juce::TextLayout VirtualInspector::sourceLayout() const
{
    const auto& t = theme();
    juce::String sub = "A recipe applied to " + utf8 (info.sourceFilename.empty() ? std::string ("its original") : info.sourceFilename);
    if (info.variationOf && ! info.variationOfName.empty()) sub += juce::String::fromUTF8 (", made from \xE2\x80\x9C") + utf8 (info.variationOfName) + "\xE2\x80\x9D";
    sub += ".";
    juce::AttributedString subText;
    subText.append (sub, t.fontPx (14.5f), t.colour (C::ink2));
    subText.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout layout;
    layout.createLayout (subText, (float) getWidth());
    return layout;
}

juce::Rectangle<float> VirtualInspector::sourceTextBounds() const { return { 0, 4 + 22 + 6, (float) getWidth(), info.id > 0 ? sourceLayout().getHeight() : 0.0f }; }
int VirtualInspector::sourceTextLines() const { return info.id > 0 ? sourceLayout().getNumLines() : 0; }
// Two lines are reserved, as before; a longer text (a slice of a long name) moves the box down instead of running over it.
float VirtualInspector::detailsBoxTop() const { return 4 + 22 + 6 + std::max (2 * 18.0f, std::ceil (sourceTextBounds().getHeight())) + 14; }

void VirtualInspector::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const float before = scrollY;
    scrollY = juce::jlimit (0.0f, std::max (0.0f, contentHeight - (float) getHeight()), scrollY - wheel.deltaY * 80.0f);
    if (scrollY != before) { resized(); repaint(); }
}

void VirtualInspector::paint (juce::Graphics& g)
{
    const auto& t = theme();
    if (info.id <= 0) return;
    const float w = (float) getWidth();
    float y = 4;
    g.addTransform (juce::AffineTransform::translation (0, -scrollY));
    // Title: the name, 18 px bold, and the sky "Virtual" tag the browser's rows carry (AV-1).
    g.setFont (t.fontPx (18, Weight::bold));
    const auto tag = juce::String ("Virtual");
    const float tagW = textWidth (t.fontPx (12.5f, Weight::semibold), tag) + 14;
    g.setColour (t.colour (C::ink));
    g.drawText (utf8 (info.name), juce::Rectangle<float> (0, y, w - tagW - 10, 22), juce::Justification::centredLeft, true);
    const auto tagBox = juce::Rectangle<float> (w - tagW, y + 2, tagW, 18);
    g.setColour (t.colour (C::sky)); g.drawRoundedRectangle (tagBox.reduced (0.5f), 9, 1);
    g.setFont (t.fontPx (12.5f, Weight::semibold)); g.drawText (tag, tagBox, juce::Justification::centred);
    y += 22 + 6;
    // Where it comes from.
    sourceLayout().draw (g, sourceTextBounds());
    y = detailsBoxTop();
    // The box: its own data, as the Folder tab's boxes (`.box`, `.kv`).
    float boxH = vPad + vHead + 8 + vPad - vGap;
    for (int i = 0; i < 6; ++i) boxH += rowHeight (i) + vGap;
    g.setColour (t.colour (C::well)); g.fillRoundedRectangle ({ 0, y, w, boxH }, 8);
    g.setColour (t.colour (C::ink3)); g.setFont (t.fontPx (14, Weight::semibold));
    g.drawText ("Virtual sample", juce::Rectangle<float> (vPad, y + vPad, w - 2 * vPad, vHead), juce::Justification::centredLeft);
    float ry = y + vPad + vHead + 8;
    const float vx = vPad + vKey + vGapX;
    swatchAreas.clear();
    for (int i = 0; i < 6; ++i)
    {
        const float rh = rowHeight (i);
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (15));
        g.drawText (virtualKeys[i], juce::Rectangle<float> (vPad, ry, vKey, rh), juce::Justification::centredLeft);
        const auto value = juce::Rectangle<float> (vx, ry, w - vx - vPad, rh);
        if (i == 1)
        {
            ratingArea = { vx, ry + (rh - 14) / 2, 88, 14 };                       // Phase 1's Info tab: 88 x 14
            drawStars (g, ratingArea, info.rating.value_or (0), t.colour (C::gold), t.colour (C::gold));
        }
        else if (i == 2)
        {
            heartArea = { vx, ry + (rh - 16) / 2, 16, 16 };
            drawHeart (g, heartArea, info.favourite, info.favourite ? t.colour (C::coral) : t.colour (C::ink2));
            g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (15));
            g.drawText (info.favourite ? "Favourite" : "Add to favourites", value.withTrimmedLeft (26), juce::Justification::centredLeft);
        }
        else if (i == 3)
        {
            // The approved one-click colours (screen 02's row): no colour, then the seven swatches.
            float x = vx;
            const auto current = info.colour ? std::optional<juce::Colour> (juce::Colour::fromString ("ff" + utf8 (info.colour->substr (1)))) : std::nullopt;
            for (auto& c : organisationSwatches (false))
            {
                const auto r = juce::Rectangle<float> (x, ry + (rh - 18) / 2, 18, 18);
                if (c) { g.setColour (*c); g.fillRoundedRectangle (r, 5); }
                else { g.setColour (t.colour (C::ink3)); g.drawRoundedRectangle (r.reduced (0.5f), 5, 1); g.drawLine (r.getX() + 4, r.getBottom() - 4, r.getRight() - 4, r.getY() + 4, 1.2f); }
                const bool on = (! c && ! current) || (c && current && c->getARGB() == current->getARGB());
                if (on) { g.setColour (t.colour (C::ink)); g.drawRoundedRectangle (r.expanded (2.5f), 6, 1.5f); }
                swatchAreas.push_back ({ c, r });
                x += 18 + 8;
            }
        }
        else if (i == 4)
        {
            g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (15));
            g.drawText (juce::String (info.versions) + (info.versions == 1 ? " saved version" : " saved versions"), value, juce::Justification::centredLeft);
        }
        else if (i == 5)
        {
            const juce::String places = info.references == 0 ? juce::String ("Not in a folder or collection")
                                      : info.references == 1 ? juce::String ("In 1 folder or collection")
                                      : juce::String::fromUTF8 ("Linked \xC2\xB7 in ") + juce::String (info.references) + " places";
            g.setColour (info.references > 1 ? t.colour (C::sky) : t.colour (C::ink)); g.setFont (t.fontPx (15));
            g.drawText (places, value, juce::Justification::centredLeft);
        }
        ry += rh + vGap;
    }
    y += boxH + 12;
    // Notes, in a box of their own.
    const float notesBoxH = vPad + vHead + 8 + vNotesH + vPad;
    g.setColour (t.colour (C::well)); g.fillRoundedRectangle ({ 0, y, w, notesBoxH }, 8);
    g.setColour (t.colour (C::ink3)); g.setFont (t.fontPx (14, Weight::semibold));
    g.drawText ("Notes", juce::Rectangle<float> (vPad, y + vPad, w - 2 * vPad, vHead), juce::Justification::centredLeft);
    y += notesBoxH + 12 + 34 + 12;
    // The reassurance, as the Folder tab's note (`.safe`).
    const juce::String note = info.references > 1
        ? juce::String ("These details belong to the virtual sample, so they change in every place that uses it. The original audio file is never touched.")
        : juce::String ("These details belong to the virtual sample. The original audio file is never touched.");
    juce::AttributedString n;
    n.append (note, t.fontPx (14.5f), t.colour (C::safeInk));
    n.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout l;
    l.createLayout (n, w - 52);
    const auto safe = juce::Rectangle<float> (0, y, w, l.getHeight() + 20);
    g.setColour (t.colour (C::safeBg)); g.fillRoundedRectangle (safe, 8);
    g.setColour (t.colour (C::safeBorder)); g.drawRoundedRectangle (safe.reduced (0.5f), 8, 1);
    t.drawIcon (g, "ui.lock", { 12, y + 11, 18, 18 }, t.colour (C::sel));
    l.draw (g, { 40, y + 10, w - 52, l.getHeight() });
    const float height = y + safe.getHeight() + 8;
    if (height != contentHeight) { contentHeight = height; juce::MessageManager::callAsync ([safe2 = juce::Component::SafePointer<VirtualInspector> (this)] { if (safe2 != nullptr) safe2->resized(); }); }
}

void VirtualInspector::mouseUp (const juce::MouseEvent& event)
{
    if (info.id <= 0) return;
    const auto e = event.withNewPosition (event.position.translated (0, scrollY));   // the content's coordinates
    if (ratingArea.expanded (2).contains (e.position))
    {
        // As Phase 1's Info tab: the star under the pointer; the current rating again clears it.
        const int stars = juce::jlimit (0, 5, (int) ((e.position.x - ratingArea.getX()) / (ratingArea.getHeight() + 1)) + 1);
        virt::VirtualSampleEdit ed; ed.rating = std::optional<int> (stars == info.rating.value_or (0) ? 0 : stars);
        edit (ed);
        return;
    }
    if (heartArea.expanded (4).contains (e.position)) { virt::VirtualSampleEdit ed; ed.favourite = ! info.favourite; edit (ed); return; }
    for (auto& [c, r] : swatchAreas)
        if (r.expanded (3).contains (e.position))
        {
            virt::VirtualSampleEdit ed;
            ed.colour = c ? std::optional<std::string> ("#" + c->toDisplayString (false).toStdString()) : std::optional<std::string> {};
            edit (ed);
            return;
        }
}

// ==================================================================================================
// D-51: the commands of a row in a saved order (doc 10 §2; screen 04's keyboard alternatives)
// ==================================================================================================
namespace {
/** A listed row of a saved order, by its identity (the list may be refreshed while a menu is open). */
struct ListedItem
{
    std::int64_t node = 0, itemId = 0, pendingId = 0, virtualId = 0;
    AppModel::ManualRow::Kind kind = AppModel::ManualRow::Kind::original;
    std::string name, nodeName;
};

std::optional<ListedItem> listedItem (AppModel& model, int index)
{
    const auto& m = model.manualInfo();
    const auto* mr = model.manualRow (index);
    const auto* r = model.row (index);
    if (! m || ! mr || ! r || index < 0 || index >= (int) m->itemIds.size()) return std::nullopt;
    ListedItem it;
    it.node = m->node;
    it.kind = mr->kind;
    it.itemId = m->itemIds[(std::size_t) index];
    if (mr->kind == AppModel::ManualRow::Kind::pending) it.pendingId = -r->id;
    if (mr->kind == AppModel::ManualRow::Kind::virtualSample) it.virtualId = -r->id;
    // A catalogue row is named by its file; a virtual or not-found one by its own name.
    const auto dot = r->filename.rfind ('.');
    it.name = mr->kind == AppModel::ManualRow::Kind::original || dot == std::string::npos ? r->filename : r->filename.substr (0, dot);
    it.nodeName = m->name;
    if (it.itemId <= 0 && it.pendingId <= 0) return std::nullopt;
    return it;
}

std::string quoted (const std::string& s) { return "\xE2\x80\x9C" + s + "\xE2\x80\x9D"; }

/** Every folder, collection and project that holds samples, in sidebar order and named with its path,
    except `except`. */
std::vector<std::pair<std::int64_t, std::string>> itemTargets (virt::Organiser& o, std::int64_t except)
{
    std::vector<std::pair<std::int64_t, std::string>> out;
    std::function<void (std::optional<virt::NodeId>)> walk = [&] (std::optional<virt::NodeId> at)
    {
        auto kids = o.children (at);
        if (! kids) return;
        for (auto k : *kids)
        {
            auto ki = o.node (k);
            if (! ki) continue;
            if (virt::holdsItems (ki->kind) && k.value != except)
                if (auto label = o.label (k))
                    out.push_back ({ k.value, (label->path.empty() ? std::string() : label->pathText() + " \xE2\x80\xBA ") + label->display() });
            if (ki->kind != virt::NodeKind::collection && ki->kind != virt::NodeKind::smartFolder) walk (k);
        }
    };
    walk (std::nullopt);
    return out;
}

bool removeItem (AppModel& model, const ListedItem& it)
{
    auto& o = model.organisation();
    const auto label = "Remove " + quoted (it.name) + " from " + quoted (it.nodeName);
    return model.organise ("Could not remove it", [&]
    {
        return o.batch (label, [&] { return it.pendingId > 0 ? o.removePendingItems ({ it.pendingId }) : o.removeItems ({ it.itemId }); });
    });
}

enum class Placing { move, copy, link };

bool moveItem (AppModel& model, const ListedItem& it, std::int64_t target, Placing how)
{
    auto& o = model.organisation();
    const auto t = o.node (virt::NodeId { target });
    const auto label = std::string (how == Placing::move ? "Move " : how == Placing::copy ? "Copy " : "Link ") + quoted (it.name)
                       + (how == Placing::link ? " into " : " to ") + quoted (t ? t->name : std::string ("it"));
    return model.organise (how == Placing::move ? "Could not move it" : how == Placing::copy ? "Could not copy it" : "Could not link it", [&]
    {
        return o.batch (label, [&]
        {
            return o.moveItems ({ it.itemId }, virt::NodeId { target }, std::nullopt, how != Placing::move,
                                how == Placing::link ? virt::VirtualCopy::linked : virt::VirtualCopy::independent);
        });
    });
}
} // namespace

bool removeListedItem (AppModel& model, int index)
{
    const auto it = listedItem (model, index);
    if (! it) return false;
    removeItem (model, *it);
    return true;
}

std::vector<virt::ItemRef> sampleRefs (const std::vector<std::int64_t>& sampleIds)
{
    std::vector<virt::ItemRef> refs;
    for (auto id : sampleIds) refs.push_back ({ virt::ItemRef::Kind::sample, id });
    return refs;
}

std::vector<virt::ItemRef> selectedRefs (AppModel& model)
{
    const auto originals = model.selectedSampleIds();                  // without those in Recently deleted
    const std::unordered_set<std::int64_t> there (originals.begin(), originals.end());
    std::vector<virt::ItemRef> refs;
    for (const auto& r : model.selection().items())
        if (r.kind == RowKind::virtualSample) refs.push_back ({ virt::ItemRef::Kind::virtualSample, -r.id });
        else if (r.kind == RowKind::original && there.count (r.id) > 0) refs.push_back ({ virt::ItemRef::Kind::sample, r.id });
    return refs;
}

bool addSamplesTo (AppModel& model, std::int64_t node, const std::vector<virt::ItemRef>& refs)
{
    return model.organise ("Could not add the samples", [&]() -> sv::Result<void>
    {
        auto r = model.organisation().addItems (virt::NodeId { node }, refs);
        if (! r) return r.error();
        return {};
    });
}

std::optional<std::int64_t> newCollectionWith (AppModel& model, const std::vector<virt::ItemRef>& refs)
{
    auto& o = model.organisation();
    std::optional<std::int64_t> made;
    const bool ok = model.organise ("Could not make the collection", [&]
    {
        return o.batch ("New collection with " + std::to_string (refs.size()) + (refs.size() == 1 ? " sample" : " samples"), [&]() -> sv::Result<void>
        {
            virt::NewNode n;
            n.kind = o.capabilities().collectionKind ? virt::NodeKind::collection : virt::NodeKind::folder;
            n.name = "New collection";
            n.position = model.topLevelPosition();
            auto id = o.create (n);
            if (! id) return id.error();
            auto added = o.addItems (*id, refs);
            if (! added) return added.error();
            made = id->value;
            return {};
        });
    });
    return ok ? made : std::nullopt;
}

juce::PopupMenu addToMenu (AppModel& model, std::vector<virt::ItemRef> refs)
{
    AppModel* m = &model;
    juce::PopupMenu menu;
    menu.addItem ("New Collection", [m, refs] { newCollectionWith (*m, refs); });
    const auto targets = itemTargets (model.organisation(), 0);
    if (! targets.empty()) menu.addSeparator();
    for (const auto& [target, label] : targets)
        menu.addItem (utf8 (label), [m, refs, target = target] { addSamplesTo (*m, target, refs); });
    return menu;
}

namespace {
/** The chosen rows of the saved order shown, found by what they are. */
std::vector<ListedItem> chosenItems (AppModel& model)
{
    std::vector<ListedItem> out;
    for (const auto& r : model.selection().items())
        if (const int at = model.manualIndexOf (r); at >= 0)
            if (auto it = listedItem (model, at)) out.push_back (*it);
    return out;
}
} // namespace

bool removeSelectedItems (AppModel& model)
{
    const auto items = chosenItems (model);
    if (items.empty()) return false;
    if (items.size() == 1) return removeItem (model, items.front());
    std::vector<std::int64_t> ids, pending;
    for (const auto& it : items) if (it.pendingId > 0) pending.push_back (it.pendingId); else ids.push_back (it.itemId);
    auto& o = model.organisation();
    return model.organise ("Could not remove them", [&]
    {
        return o.batch ("Remove " + std::to_string (items.size()) + " items from " + quoted (items.front().nodeName), [&]() -> sv::Result<void>
        {
            if (! ids.empty()) if (auto r = o.removeItems (ids); ! r) return r.error();
            if (! pending.empty()) if (auto r = o.removePendingItems (pending); ! r) return r.error();
            return {};
        });
    });
}

void addSelectionCommands (AppModel& model, juce::PopupMenu& menu)
{
    const auto items = chosenItems (model);
    if (items.empty()) return;
    std::vector<std::int64_t> ids;
    for (const auto& it : items) if (it.itemId > 0) ids.push_back (it.itemId);      // a reference not found keeps its place
    AppModel* m = &model;
    juce::PopupMenu moveTo, copyTo;
    const auto targets = itemTargets (model.organisation(), items.front().node);
    for (const auto& [target, label] : targets)
        for (const bool copy : { false, true })
            (copy ? copyTo : moveTo).addItem (utf8 (label), [m, ids, copy, target = target]
            {
                m->organise (copy ? "Could not copy them" : "Could not move them", [&] { return m->organisation().moveItems (ids, virt::NodeId { target }, std::nullopt, copy); });
            });
    menu.addSubMenu ("Move to", moveTo, ! ids.empty() && ! targets.empty());
    menu.addSubMenu ("Copy to", copyTo, ! ids.empty() && ! targets.empty());
    menu.addItem ("Remove " + juce::String ((int) items.size()) + " from " + utf8 (quoted (items.front().nodeName)), [m] { removeSelectedItems (*m); });
}

void addItemCommands (AppModel& model, int index, juce::PopupMenu& menu, std::function<void()> openVirtual)
{
    const auto found = listedItem (model, index);
    if (! found) return;
    const auto it = *found;
    AppModel* m = &model;
    if (it.virtualId > 0 && openVirtual) menu.addItem (juce::String::fromUTF8 ("Open in Editor\t\xE2\x8C\x98" "E"), openVirtual);
    if (it.itemId > 0)
    {
        const auto targets = itemTargets (model.organisation(), it.node);
        juce::PopupMenu moveTo, copyTo, linkInto;
        for (auto& [target, label] : targets)
        {
            const auto id = target;
            moveTo.addItem (utf8 (label), [m, it, id] { moveItem (*m, it, id, Placing::move); });
            copyTo.addItem (utf8 (label), [m, it, id] { moveItem (*m, it, id, Placing::copy); });
            linkInto.addItem (utf8 (label), [m, it, id] { moveItem (*m, it, id, Placing::link); });
        }
        menu.addSubMenu ("Move to", moveTo, ! targets.empty());
        // D-09: Copy makes a new, independent virtual sample; a linked reference shares one; a linked one can be
        // made independent here.
        menu.addSubMenu (it.virtualId > 0 ? "Copy to (independent copy)" : "Copy to", copyTo, ! targets.empty());
        if (it.virtualId > 0)
        {
            menu.addSubMenu ("Add linked reference to", linkInto, ! targets.empty());
            const auto* mr = model.manualRow (index);
            if (mr != nullptr && mr->links > 1)
                menu.addItem ("Make independent here", [m, it]
                {
                    m->organise ("Could not make it independent", [m, it] { return m->organisation().makeIndependent (it.itemId); });
                });
        }
    }
    if (it.pendingId > 0)
        menu.addItem (juce::String::fromUTF8 ("Look for It Again"), [m]
        {
            // Every reference still waiting from a backup is matched again (a drive may be back): one undo step.
            m->organise ("Could not look for it", [m]() -> sv::Result<void> { auto r = virt::resolvePending (m->organisation()); if (! r) return r.error(); return {}; });
        });
    menu.addSeparator();
    if (it.virtualId > 0)
        menu.addItem (juce::String::fromUTF8 ("Move to Recently Deleted"), [m, it]
        {
            // doc 10 §2: the virtual sample itself (in every place that uses it); Put Back restores it (one undo step).
            m->organise ("Could not delete it", [m, it]
            {
                return virt::moveVirtualSamplesToRecentlyDeleted (m->organisation(), [m] { return m->writesBlocked(); }, { it.virtualId });
            });
        });
    menu.addItem (juce::String::fromUTF8 ("Remove from \xE2\x80\x9C") + utf8 (it.nodeName) + juce::String::fromUTF8 ("\xE2\x80\x9D\t\xE2\x8C\xAB"), [m, it] { removeItem (*m, it); });
    menu.addSectionHeader ("Removes the reference only. Audio files are never deleted.");
}

// ==================================================================================================
// D-51: portable collections (doc 10 §5)
// ==================================================================================================
bool canExportPortableCollection (AppModel& model)
{
    const auto& src = model.source();
    if (! model.organisationSidebar() || src.kind != SourceKind::collection || src.nodeId <= 0) return false;
    auto n = model.organisation().node (virt::NodeId { src.nodeId });
    return n && n->kind != virt::NodeKind::smartFolder;
}

namespace {
void notice (juce::Component& owner, const juce::String& title, const juce::String& message, bool danger = false)
{
    OrgDialog::Setup s;
    s.title = title;
    s.message = message;
    s.confirm = "OK";
    s.danger = danger;
    s.icon = "ui.collection";
    s.onConfirm = [] (const juce::String&) {};
    OrgDialog::show (owner, std::move (s));
}
juce::String plural (int n, const char* one, const char* many) { return juce::String (n) + " " + (n == 1 ? one : many); }
}

juce::String portableImportSummary (const virt::CollectionImportPlan& plan)
{
    const auto& s = plan.collection.summary;
    const int samples = (int) plan.items.size();
    const int found = samples - plan.unresolved;
    juce::String m = juce::String::fromUTF8 ("\xE2\x80\x9C") + utf8 (s.rootName) + juce::String::fromUTF8 ("\xE2\x80\x9D") + ", made by " + utf8 (s.createdBy)
                     + ": " + plural (s.nodes.groups + s.nodes.folders + s.nodes.collections + s.nodes.songProjects + s.nodes.packProjects + s.nodes.smartFolders,
                                      "folder or collection", "folders and collections") + " and " + plural (samples, "sample", "samples") + ".\n\n";
    m += plural (found, "sample was", "samples were") + " found in your libraries";
    if (found > 0)
        m += " (" + juce::String (plan.byContent + plan.byAudio) + " by their audio, " + juce::String (plan.byPath) + " by library and path, "
             + juce::String (plan.byNameAndSize) + " by name and size)";
    m += ".";
    if (plan.unresolved > 0) m += " " + plural (plan.unresolved, "was", "were") + " not found: they are kept, marked \xE2\x80\x9CNot found after restore\xE2\x80\x9D, and can be found again later.";
    if (plan.linkedVirtual > 0) m += " " + plural (plan.linkedVirtual, "virtual sample is", "virtual samples are") + " already here and will be linked (D-09).";
    if (s.withUserMetadata > 0) m += "\n\nRatings, favourites and notes in the file are listed, never applied: yours are kept.";
    m += "\n\nIt is added at the top level as one step (Edit > Undo removes it). Your audio files are never touched.";
    for (auto& w : plan.warnings) m += "\n" + utf8 (w);
    return juce::String::fromUTF8 (m.toRawUTF8());
}

void exportPortableCollection (juce::Component& owner, AppModel& model, std::unique_ptr<juce::FileChooser>& chooser)
{
    if (! canExportPortableCollection (model))
    {
        notice (owner, "Export Collection", (model.groupsBelow() ? juce::String ("Choose a folder in Groups, or a collection or project in the Collections tab first.") : juce::String ("Choose a folder, collection or project in the sidebar first.")) + " Smart folders fill themselves from their rules and are not exported.");
        return;
    }
    const virt::NodeId node { model.source().nodeId };
    const auto info = model.organisation().node (node);
    const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (utf8 ((info ? info->name : std::string ("Collection")) + virt::collectionExtension));
    juce::Component::SafePointer<juce::Component> safeOwner (&owner);
    chooser = std::make_unique<juce::FileChooser> ("Export the collection (metadata only, no audio)", start, juce::String ("*") + virt::collectionExtension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [&model, node, safeOwner] (const juce::FileChooser& fc)
    {
        if (fc.getResult() == juce::File() || safeOwner == nullptr) return;
        StallScope scope ("export collection");
        virt::CollectionExportOptions options;
        options.iconFolder = model.iconFolder();
        const auto file = std::filesystem::path (fc.getResult().getFullPathName().toStdString());
        if (auto r = virt::writeCollectionFile (model.organisation(), node, file, options); ! r)
            notice (*safeOwner, "Could not export the collection", utf8 (r.error().message), true);
    });
}

void importPortableCollection (juce::Component& owner, AppModel& model, std::unique_ptr<juce::FileChooser>& chooser)
{
    if (auto why = model.writesBlocked()) { notice (owner, "Could not import the collection", utf8 (*why), true); return; }   // SV-R26
    juce::Component::SafePointer<juce::Component> safeOwner (&owner);
    chooser = std::make_unique<juce::FileChooser> ("Choose a portable collection", juce::File(), juce::String ("*") + virt::collectionExtension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [&model, safeOwner] (const juce::FileChooser& fc)
    {
        if (fc.getResult() == juce::File() || safeOwner == nullptr) return;
        StallScope scope ("check collection");
        auto collection = virt::readCollectionFile (std::filesystem::path (fc.getResult().getFullPathName().toStdString()));
        if (! collection) { notice (*safeOwner, "This file cannot be imported", utf8 (collection.error().message), true); return; }
        auto plan = virt::planCollectionImport (model.organisation(), *collection);
        if (! plan) { notice (*safeOwner, "This file cannot be imported", utf8 (plan.error().message), true); return; }
        auto shared = std::make_shared<virt::CollectionImportPlan> (std::move (*plan));
        OrgDialog::Setup s;
        s.title = "Import Collection";
        s.message = portableImportSummary (*shared);
        s.confirm = "Import";
        s.icon = "ui.collection";
        s.onConfirm = [&model, shared, safeOwner] (const juce::String&)
        {
            virt::CollectionImportOptions options;
            options.acceptUnresolved = true;         // the dialogue said they are kept, waiting to be matched
            options.iconFolder = model.iconFolder();
            virt::CollectionImportReport report;
            const bool ok = model.organise ("Could not import the collection", [&]() -> sv::Result<void>
            {
                auto r = virt::importCollection (model.organisation(), *shared, options);
                if (! r) return r.error();
                report = std::move (*r);
                return {};
            });
            if (ok && report.userMetadataNotApplied > 0 && safeOwner != nullptr)
                notice (*safeOwner, "Imported", juce::String (report.userMetadataNotApplied)
                        + " ratings, favourites or notes in the file differ from yours. Yours were kept; the file's were not applied.");
        };
        OrgDialog::show (*safeOwner, std::move (s));
    });
}

// ==================================================================================================
// D-51: screen 07's Play in order
// ==================================================================================================
bool OrderPlayer::play (int from)
{
    const int n = (int) model.resultCount();
    for (int i = std::max (0, from); i < n; ++i)
    {
        const auto* mr = model.manualRow (i);
        if (mr == nullptr || mr->kind == AppModel::ManualRow::Kind::pending) continue;   // nothing to play
        model.select (i, false, false);                  // played, not chosen: the Folder tab with its Stop button stays
        given = model.listSoundsGiven();
        model.auditionSelected();
        index = i;
        started = asking = false;
        requestedMs = juce::Time::getMillisecondCounterHiRes();
        if (onChange) onChange();
        return true;
    }
    return false;
}

void OrderPlayer::start()
{
    const auto& m = model.manualInfo();
    if (! m || ! model.manualOrder()) return;
    node = m->node;
    stops = model.browserStops();
    if (! play (std::max (0, model.selectedIndex()))) { stop(); return; }
    startTimer (40);
}

void OrderPlayer::stop()
{
    stopTimer();
    const bool was = node > 0;
    node = 0;
    index = -1;
    if (was) model.stop();
    if (onChange) onChange();
}

void OrderPlayer::timerCallback()
{
    const auto& m = model.manualInfo();
    // The person moved on (another source, another row, or the sorted view): the player stops, the sound plays on. Or to the sample
    // editor, which has ended the sound (D-62): nothing more starts by itself.
    if (model.browserStops() != stops || ! m || ! model.manualOrder() || m->node != node || model.selectedIndex() != index)
    {
        stopTimer(); node = 0; index = -1;
        if (onChange) onChange();
        return;
    }
    if (model.playing()) { started = true; return; }
    if (model.listGate().holding()) { asking = true; return; }
    if (model.measuringSound()) { requestedMs = juce::Time::getMillisecondCounterHiRes(); return; }     // D-77: a long float file: as long as it takes
    if (std::exchange (asking, false))
    {
        requestedMs = juce::Time::getMillisecondCounterHiRes();
        if (model.listSoundsGiven() != given) return;           // Play Anyway: it starts at the engine's next block
        started = true;                                         // Cancel: that row is done with
    }
    const bool timedOut = juce::Time::getMillisecondCounterHiRes() - requestedMs > 15000.0;
    if (! started && ! timedOut) return;                // a virtual sample is still rendering
    if (! play (index + 1)) { stopTimer(); node = 0; index = -1; if (onChange) onChange(); }
}

// ==================================================================================================
// D-51: Recently deleted (doc 10 §2; owner question B-4, answer (b), provisional)
// ==================================================================================================
namespace {
constexpr int rdW = 680, rdRowH = 58, rdListMax = 6 * rdRowH;
juce::String whenText (const std::string& iso)
{
    const auto t = juce::Time::fromISO8601 (utf8 (iso));
    return t.toMilliseconds() == 0 ? utf8 (iso) : t.formatted ("%e %b %Y, %H:%M").trim();
}
}

RecentlyDeletedDialog::RecentlyDeletedDialog (AppModel& m) : model (m)
{
    setWantsKeyboardFocus (true);
    putAllBack.onClick = [this]
    {
        std::vector<std::int64_t> ids;
        for (auto& r : rows) ids.push_back (r.id);
        model.organise ("Could not put them back", [&] { return virt::putBackVirtualSamples (model.organisation(), [this] { return model.writesBlocked(); }, ids); });
        reload();
    };
    done.onClick = [this] { close(); };
    addAndMakeVisible (putAllBack);
    addAndMakeVisible (done);
    reload();
}

RecentlyDeletedDialog* RecentlyDeletedDialog::show (juce::Component& owner, AppModel& model)
{
    auto* d = new RecentlyDeletedDialog (model);
    d->setBounds (owner.getLocalBounds());
    owner.addAndMakeVisible (d);
    d->grabKeyboardFocus();
    return d;
}

void RecentlyDeletedDialog::reload()
{
    auto r = virt::recentlyDeletedVirtualSamples (model.organisation().database());
    rows = r ? std::move (*r) : std::vector<virt::DeletedVirtualSample> {};
    putAllBack.setEnabled (! rows.empty());
    scrollY = 0;
    resized();
    repaint();
}

void RecentlyDeletedDialog::close()
{
    setVisible (false);
    juce::Component::SafePointer<RecentlyDeletedDialog> self (this);
    juce::MessageManager::callAsync ([self] { if (self != nullptr) delete self.getComponent(); });
}

juce::Rectangle<int> RecentlyDeletedDialog::box() const
{
    const int list = rows.empty() ? 60 : std::min ((int) rows.size() * rdRowH, rdListMax);
    return getLocalBounds().withSizeKeepingCentre (rdW, 56 + 16 + 40 + 10 + list + 16 + 64);
}

juce::Rectangle<float> RecentlyDeletedDialog::listArea() const
{
    const auto b = box().toFloat();
    return { b.getX() + 20, b.getY() + 56 + 16 + 40 + 10, b.getWidth() - 40, b.getHeight() - (56 + 16 + 40 + 10) - 16 - 64 };
}

void RecentlyDeletedDialog::resized()
{
    const auto b = box();
    const int fy = b.getBottom() - 64 + 15;
    done.setBounds (b.getRight() - 20 - done.idealWidth(), fy, done.idealWidth(), 34);
    putAllBack.setBounds (b.getX() + 20, fy, putAllBack.idealWidth(), 34);
}

void RecentlyDeletedDialog::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::scrim));
    const auto b = box().toFloat();
    juce::DropShadow (t.colour (C::scrim).withAlpha (0.6f), 60, { 0, 24 }).drawForRectangle (g, box());
    g.setColour (t.colour (C::panel));
    g.fillRoundedRectangle (b, 12);
    g.setColour (t.colour (C::line));
    g.fillRect (b.getX(), b.getY() + 55, b.getWidth(), 1.0f);
    g.fillRect (b.getX(), b.getBottom() - 64, b.getWidth(), 1.0f);
    g.drawRoundedRectangle (b.reduced (0.5f), 12, 1);
    t.drawIcon (g, "ui.restore", { b.getX() + 20, b.getY() + 17, 22, 22 }, t.colour (C::sel));
    g.setColour (t.colour (C::ink));
    g.setFont (t.fontPx (18, Weight::bold));
    g.drawText ("Recently deleted", juce::Rectangle<float> (b.getX() + 54, b.getY(), b.getWidth() - 74, 56), juce::Justification::centredLeft, true);
    g.setColour (t.colour (C::ink2));
    g.setFont (t.fontPx (14.5f));
    g.drawFittedText ("Virtual samples you deleted. Put Back restores one exactly as it was, in every folder and collection that held it. "
                      "Nothing here is deleted automatically.",
                      juce::Rectangle<float> (b.getX() + 20, b.getY() + 56 + 16, b.getWidth() - 40, 40).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    const auto list = listArea();
    buttons.clear();
    if (rows.empty())
    {
        g.setColour (t.colour (C::ink3));
        g.setFont (t.fontPx (15));
        g.drawText ("Recently deleted is empty.", list, juce::Justification::centred);
        return;
    }
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (list.toNearestInt());
    const auto pill = [&] (juce::Rectangle<float> r, const juce::String& text, bool danger)
    {
        g.setColour (t.colour (C::raised)); g.fillRoundedRectangle (r, 7);
        g.setColour (danger ? t.colour (C::coral) : t.colour (C::line)); g.drawRoundedRectangle (r.reduced (0.5f), 7, 1);
        g.setColour (danger ? t.colour (C::coral) : t.colour (C::ink)); g.setFont (t.fontPx (14, Weight::semibold));
        g.drawText (text, r, juce::Justification::centred);
    };
    float y = list.getY() - scrollY;
    for (auto& r : rows)
    {
        const auto row = juce::Rectangle<float> (list.getX(), y, list.getWidth(), (float) rdRowH);
        g.setColour (t.colour (C::line)); g.fillRect (row.getX(), row.getBottom() - 1, row.getWidth(), 1.0f);
        const float delW = textWidth (t.fontPx (14, Weight::semibold), juce::String::fromUTF8 ("Delete Now\xE2\x80\xA6")) + 24;
        const float backW = textWidth (t.fontPx (14, Weight::semibold), "Put Back") + 24;
        const auto del = juce::Rectangle<float> (row.getRight() - delW, row.getCentreY() - 15, delW, 30);
        const auto back = juce::Rectangle<float> (del.getX() - 8 - backW, row.getCentreY() - 15, backW, 30);
        const float textW = back.getX() - row.getX() - 12;
        g.setColour (t.colour (C::ink)); g.setFont (t.fontPx (15, Weight::semibold));
        g.drawText (utf8 (r.name), juce::Rectangle<float> (row.getX(), y + 8, textW, 20), juce::Justification::centredLeft, true);
        juce::String sub = "Made from " + utf8 (r.sourceFilename.empty() ? std::string ("its original") : r.sourceFilename) + juce::String::fromUTF8 (" \xC2\xB7 deleted ") + whenText (r.deletedAt);
        if (r.references > 0) sub += juce::String::fromUTF8 (" \xC2\xB7 ") + (r.references == 1 ? juce::String ("in 1 folder (hidden)") : juce::String (r.references) + " folders (hidden)");
        g.setColour (t.colour (C::ink2)); g.setFont (t.fontPx (13.5f));
        g.drawText (sub, juce::Rectangle<float> (row.getX(), y + 30, textW, 18), juce::Justification::centredLeft, true);
        pill (back, "Put Back", false);
        pill (del, juce::String::fromUTF8 ("Delete Now\xE2\x80\xA6"), true);
        buttons.push_back ({ back, del });
        y += (float) rdRowH;
    }
}

void RecentlyDeletedDialog::mouseUp (const juce::MouseEvent& e)
{
    if (! listArea().contains (e.position)) return;
    for (std::size_t i = 0; i < buttons.size() && i < rows.size(); ++i)
    {
        if (buttons[i].first.contains (e.position))
        {
            const auto id = rows[i].id;
            model.organise ("Could not put it back", [&] { return virt::putBackVirtualSamples (model.organisation(), [this] { return model.writesBlocked(); }, { id }); });
            reload();
            return;
        }
        if (buttons[i].second.contains (e.position)) { confirmDelete (rows[i]); return; }
    }
}

void RecentlyDeletedDialog::confirmDelete (const virt::DeletedVirtualSample& d)
{
    auto* owner = getParentComponent();
    if (owner == nullptr) return;
    OrgDialog::Setup s;
    s.title = juce::String::fromUTF8 ("Delete \xE2\x80\x9C") + utf8 (d.name) + juce::String::fromUTF8 ("\xE2\x80\x9D now?");
    s.message = juce::String ("It is removed for good, with its saved versions") + (d.references > 0 ? " and its place in the folders that held it" : "")
                + ". Its recipe and the original audio file are kept. This cannot be undone.";
    s.confirm = "Delete Now";
    s.danger = true;
    s.icon = "ui.restore";
    const auto id = d.id;
    juce::Component::SafePointer<RecentlyDeletedDialog> self (this);
    s.onConfirm = [self, id] (const juce::String&)
    {
        if (self == nullptr) return;
        auto& m = self->model;
        m.organise ("Could not delete it", [&]() -> sv::Result<void>
        {
            auto r = virt::deleteVirtualSamplesNow (m.organisation(), [&m] { return m.writesBlocked(); }, { id });
            if (! r) return r.error();
            return {};
        });
        self->reload();
    };
    OrgDialog::show (*owner, std::move (s));
}

void RecentlyDeletedDialog::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const float content = (float) rows.size() * (float) rdRowH;
    scrollY = juce::jlimit (0.0f, std::max (0.0f, content - listArea().getHeight()), scrollY - w.deltaY * 80.0f);
    repaint();
}

bool RecentlyDeletedDialog::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey || k == juce::KeyPress::returnKey) { close(); return true; }
    return true;
}

} // namespace sv::gui
