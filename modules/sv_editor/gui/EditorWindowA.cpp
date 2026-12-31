#include "EditorWindowA.h"
#include "sv/dsp/Fades.h"
#include "sv/dsp/Onsets.h"
#include "sv/dsp/ZeroCrossing.h"
#include "sv/editor/EditSession.h"
#include "sv/editor/EditorController.h"
#include "sv/editor/ParameterRanges.h"
#include "sv/recipe/NumberText.h"
#include "sv/editor/KeyboardAudition.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace sv::editor::gui {

namespace {
std::string sliceCount (std::size_t n) { return std::to_string (n) + (n == 1 ? " slice" : " slices"); }

// ------------------------------------------------------------------------------------------ reasons
// Why a control is unavailable. Each names the decision or measurement it waits for.
const std::string kStretch = "Transparent time stretching (stage 5b) is refused by renderer 0.3.0 until S-5 passes its preregistered criteria "
                             "(S5-CRITERIA.md T1-T11): the current instrument fails the 4.0 dB guard at all four ratios "
                             "(log-spectral distance 5.14 to 8.50 dB, S5-EVALUATION-PLAN.md). Percussive and tonal are presets "
                             "proposed for recipe 1.1 (P-9); recipe 1.0 cannot store them yet.";
const std::string kAkai = "Classic Akai style: a character effect. The sound is read in short cycles that repeat or are skipped. The cycles are "
                          "heard, and the pitch can change. No machine is emulated.";
const std::string kAkaizer = "This recipe asks for the akaizer stretch. It is not implemented: its licence is not cleared (S5-LICENCES.md).";
const std::string kTimeRepitch = "A tempo change by speed in stage 5b is not implemented in renderer 0.3.0; "
                                 "5a Repitch changes the speed.";
const std::string kTempoOff = "Choose Classic Akai to set a tempo or a length.";
const std::string kShift = "Pitch shift keeping the length (or the formants) is refused by renderer 0.3.0 until S-5 passes "
                           "(S5-CRITERIA.md T1-T11; the instrument fails its 4.0 dB guard).";
const std::string kVintage = "Refused: renderer 0.3.0 renders the vintage sampler's SP-1200, MPC60 and S1000 styles with tg.vintage/1 "
                             "(measured, DSP-SPECIFICATIONS 12); this one asks for another method or for the S950 or Amiga style, whose "
                             "rate needs a decision first. \"SP-1200 style\" is a hardware-inspired name; no hardware emulation is claimed (D-41).";
const std::string kCompressor = "No compressor is implemented in renderer 0.3.0 (it needs a reviewer decision first, "
                                "REFUSED-STAGES.md); a recipe can keep one only bypassed.";
const std::string kDc = "DC removal (tg.dc-remove/1) is specified but not yet reviewed; renderer 0.3.0 refuses it unless "
                        "proposed methods are enabled.";
const std::string kSpectrogram = "The spectrogram view is not built in the window yet (its analysis, tg.spectrum/2, exists).";
const std::string kSlicesToVirtual = "Where slice markers are stored is the lead's decision (D-40; proposal in "
                                     "docs/research/editor/SLICE-STORAGE.md), and creating virtual samples needs the library "
                                     "database (Stream B). Unavailable until both are settled.";
const std::string kHost = "Not connected to the app yet: the app saves versions, renders to the store, exports and closes "
                          "the window (integration).";

juce::Colour rgba (int r, int g, int b, float a) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }

std::string fmtInt (std::int64_t n)
{
    std::string d = std::to_string (n < 0 ? -n : n), out;
    for (std::size_t i = 0; i < d.size(); ++i)
    {
        if (i > 0 && (d.size() - i) % 3 == 0) out += ',';
        out += d[i];
    }
    return (n < 0 ? "-" : "") + out;
}

std::string fixed (double v, int places)
{
    char buf[64];
    std::snprintf (buf, sizeof buf, "%.*f", places, v);
    return buf;
}

std::string minus (std::string s) { return ! s.empty() && s[0] == '-' ? "\xe2\x88\x92" + s.substr (1) : s; }

float lineHeight (float px) { const auto f = Theme::font (px); return f.getAscent() + f.getDescent(); }

// The baseline of a line of `px` text centred in a box, as CSS centres a line box.
float baselineIn (float top, float h, float px)
{
    const auto f = Theme::font (px);
    return top + (h - (f.getAscent() + f.getDescent())) / 2 + f.getAscent();
}

float baseText (juce::Graphics& g, const std::string& s, float x, float baseline, float px, Weight w, juce::Colour c)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (Theme::font (px, w), juce::String::fromUTF8 (s.c_str()), x, baseline);
    g.setColour (c);
    ga.draw (g);
    return measureText (s, px, w);
}

// "plain **bold** plain": the bold parts in their own weight and colour, on one baseline.
float richWidth (const std::string& s, float px, Weight w, Weight bw, float bpx = 0)
{
    float x = 0;
    bool bold = false;
    std::size_t at = 0;
    while (at <= s.size())
    {
        const auto next = s.find ("**", at);
        const auto part = s.substr (at, next == std::string::npos ? std::string::npos : next - at);
        x += measureText (part, bold && bpx > 0 ? bpx : px, bold ? bw : w);
        if (next == std::string::npos) break;
        bold = ! bold;
        at = next + 2;
    }
    return x;
}

float rich (juce::Graphics& g, const std::string& s, float x, float baseline, float px, Weight w, juce::Colour c, Weight bw, juce::Colour bc, float bpx = 0)
{
    bool bold = false;
    std::size_t at = 0;
    while (at <= s.size())
    {
        const auto next = s.find ("**", at);
        const auto part = s.substr (at, next == std::string::npos ? std::string::npos : next - at);
        x += baseText (g, part, x, baseline, bold && bpx > 0 ? bpx : px, bold ? bw : w, bold ? bc : c);
        if (next == std::string::npos) break;
        bold = ! bold;
        at = next + 2;
    }
    return x;
}

void lockIcon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    // SVE.LOCK: viewBox 24, rect 5 11 14 9 rx 2, path M8 11V8a4 4 0 0 1 8 0v3, stroke 2, round
    const float k = r.getWidth() / 24.f;
    auto P = [&] (float x, float y) { return juce::Point<float> (r.getX() + x * k, r.getY() + y * k); };
    juce::Path p;
    p.addRoundedRectangle (P (5, 11).x, P (5, 11).y, 14 * k, 9 * k, 2 * k);
    p.startNewSubPath (P (8, 11)); p.lineTo (P (8, 8));
    p.addCentredArc (P (12, 8).x, P (12, 8).y, 4 * k, 4 * k, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
    p.lineTo (P (16, 11));
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (2 * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void markIcon (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    // SVE.MARK: viewBox 32 x 20; two crossing waves (stroke 2.4) and four ticks (stroke 1.4)
    const float k = r.getWidth() / 32.f;
    auto P = [&] (float x, float y) { return juce::Point<float> (r.getX() + x * k, r.getY() + y * k); };
    juce::Path w;
    w.startNewSubPath (P (1, 10)); w.cubicTo (P (6, 0), P (10, 0), P (16, 10)); w.cubicTo (P (22, 20), P (26, 20), P (31, 10));
    w.startNewSubPath (P (1, 10)); w.cubicTo (P (6, 20), P (10, 20), P (16, 10)); w.cubicTo (P (22, 0), P (26, 0), P (31, 10));
    g.setColour (c);
    g.strokePath (w, juce::PathStrokeType (2.4f * k));
    juce::Path t;
    const std::array<float, 3> ticks[] = { { 6, 4.6f, 15.4f }, { 11, 3.4f, 16.6f }, { 21, 3.4f, 16.6f }, { 26, 4.6f, 15.4f } };
    for (const auto& tk : ticks) { t.startNewSubPath (P (tk[0], tk[1])); t.lineTo (P (tk[0], tk[2])); }
    g.strokePath (t, juce::PathStrokeType (1.4f * k));
}

// .val: well, 1 px line border, radius 7; hl: the accent border plus a 1 px inset ring
void valueBox (juce::Graphics& g, juce::Rectangle<float> r, bool hl, juce::Colour accent)
{
    const auto& C = Theme::colours();
    g.setColour (C.well);
    g.fillRoundedRectangle (r, 7.f);
    g.setColour (hl ? accent : C.line);
    g.drawRoundedRectangle (r.reduced (hl ? 1.f : 0.5f), 7.f, hl ? 2.f : 1.f);
}

void dashedRoundRect (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c, float width = 1.f)
{
    juce::Path border, dashed;
    border.addRoundedRectangle (r.reduced (width / 2), radius);
    const float dashes[] = { 3.f, 3.f };
    juce::PathStrokeType (width).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (c);
    g.fillPath (dashed);
}

// The status at the right of a stage or effect row: a 13 px dot and the word (14 px bold).
void statusAt (juce::Graphics& g, float right, float cy, const std::string& word, bool filled, juce::Colour ink, juce::Colour dot)
{
    const float ww = measureText (word, 14, Weight::bold);
    drawText (g, word, { right - ww - 1, cy - 10, ww + 1, 20 }, 14, Weight::bold, ink, juce::Justification::centredRight);
    juce::Rectangle<float> d (right - ww - 6 - 13, cy - 6.5f, 13, 13);
    g.setColour (dot);
    if (filled) g.fillEllipse (d);
    else g.drawEllipse (d.reduced (1.f), 2.f);
}

std::string actionName (const std::string& title)
{
    // "Fade out 60 ms" -> "Fade out", "Gain -1.5 dB" -> "Gain": the words before the first number or sign
    std::string out;
    std::size_t at = 0;
    while (at < title.size())
    {
        auto sp = title.find (' ', at);
        const auto word = title.substr (at, sp == std::string::npos ? std::string::npos : sp - at);
        const unsigned char c0 = word.empty() ? 0 : (unsigned char) word[0];
        if (std::isdigit (c0) || c0 == '+' || c0 == '-' || c0 == 0xE2) break;
        out += (out.empty() ? "" : " ") + word;
        if (sp == std::string::npos) break;
        at = sp + 1;
    }
    return out.empty() ? title : out;
}

constexpr float kTitle = 36, kToolbar = 64;
constexpr float kLowToolbar = 56, kLowDock = 180;     // D-77: where the display does not show the smallest layout
constexpr int kStageH = 33, kRackGap = 4, kModHead = 34;
constexpr float kTimeControls = 8 + 34 + 7 + 55.5f + 7 + 55.5f + 7 + 21 + 8;     // the mode; the tempos; length and cycle; the seconds
const char* const timeModes[] = { "Transparent", "Percussive", "Tonal", "Classic Akai", "Repitch", "Off" };

// ---- PB: the parameter bodies' text
// tg.fade/1's curves in editor-3a-v1's order, by schema name, title and method curve
const char* const sameNote = "same at any setting";
const char* const curveIds[] = { "linear", "equal_power", "s_curve", "exponential", "logarithmic" };
const char* const curveTitles[] = { "Linear", "Equal power", "S-curve", "Exponential", "Logarithmic" };
const dsp::FadeCurve curveMethods[] = { dsp::FadeCurve::linear, dsp::FadeCurve::equalPower, dsp::FadeCurve::sCurve, dsp::FadeCurve::exponential,
                                        dsp::FadeCurve::logarithmic };
const char* const kindTitles[] = { "Peak", "Low shelf", "High shelf", "High-pass", "Low-pass" };
const recipe::EqBandKind kinds[] = { recipe::EqBandKind::peak, recipe::EqBandKind::lowShelf, recipe::EqBandKind::highShelf, recipe::EqBandKind::highpass,
                                     recipe::EqBandKind::lowpass };
const std::string kTension = "Tension shapes the exponential and logarithmic curves only (tg.fade/1).";
const std::string kPassGain = "A high- or low-pass band has no gain in tg.eq.biquad/1.";
const std::string kMaxBands = "An equaliser has at most 8 bands (recipe schema).";

int curveIndex (const std::string& id)
{
    for (int k = 0; k < 5; ++k) if (id == curveIds[k]) return k;
    return 0;
}

int kindIndex (recipe::EqBandKind k)
{
    for (int i = 0; i < 5; ++i) if (kinds[i] == k) return i;
    return 0;
}

bool isPass (recipe::EqBandKind k) { return k == recipe::EqBandKind::highpass || k == recipe::EqBandKind::lowpass; }

std::string lowerAscii (std::string s)
{
    for (auto& ch : s) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
    return s;
}

std::string trimmed (const std::string& s)
{
    const auto a = s.find_first_not_of (" \t"), b = s.find_last_not_of (" \t");
    return a == std::string::npos ? std::string() : s.substr (a, b - a + 1);
}

// A typed number: an optional sign (+, - or U+2212), digits with one decimal point (or comma), then one of
// `units` (any case) or none; the number and the unit found. nullopt when the text is not that.
std::optional<std::pair<double, std::string>> typedNumber (std::string t, std::initializer_list<const char*> units)
{
    for (std::string::size_type at; (at = t.find ("\xe2\x88\x92")) != std::string::npos;) t.replace (at, 3, "-");
    t = lowerAscii (trimmed (t));
    std::string unit;
    for (const char* u : units)
    {
        const std::string us (u);
        if (t.size() >= us.size() && t.compare (t.size() - us.size(), us.size(), us) == 0) { unit = us; t = trimmed (t.substr (0, t.size() - us.size())); break; }
    }
    bool negative = false;
    if (! t.empty() && (t[0] == '-' || t[0] == '+')) { negative = t[0] == '-'; t = trimmed (t.substr (1)); }
    std::string whole, frac;
    bool point = false;
    for (char ch : t)
    {
        if (ch >= '0' && ch <= '9') (point ? frac : whole) += ch;
        else if ((ch == '.' || ch == ',') && ! point) point = true;
        else return std::nullopt;
    }
    if (whole.empty() && frac.empty()) return std::nullopt;
    const auto v = recipe::parseDouble ((negative ? "-" : "") + (whole.empty() ? std::string ("0") : whole) + (frac.empty() ? std::string() : "." + frac));
    if (! v) return std::nullopt;
    return std::make_pair (*v, unit);
}

std::string num (double v) { return recipe::canonicalNumber (v); }

std::string signedFixed (double v, int places)
{
    const auto s = fixed (std::abs (v), places);
    const bool zero = s.find_first_not_of ("0.") == std::string::npos;
    return zero ? s : (v < 0 ? "\xe2\x88\x92" : "+") + s;
}

std::string fadeText (double frames, double rate)
{
    if (rate <= 0) return fmtInt ((std::int64_t) std::llround (frames)) + " fr";
    const double ms = frames * 1000.0 / rate;
    return (ms > 0 && ms < 10 ? fixed (ms, 1) : fixed (ms, 0)) + " ms";
}

std::string freqText (double f)
{
    if (f >= 10000) return fixed (f / 1000, 1) + " kHz";
    if (f >= 1000) return fixed (f / 1000, 2) + " kHz";
    return fixed (f, f < 100 && std::abs (f - std::round (f)) > 1e-9 ? 1 : 0) + " Hz";
}

} // namespace

constexpr float kNoteLine = 21;       // a line of a note cell, 16 px

// ================================================================================================ parameter body
ParameterBody::ParameterBody()
{
    const auto& C = Theme::colours();
    addChildComponent (editor);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);           // a click leaves the computer's keys to the notes, as before
    editor.setColour (juce::TextEditor::backgroundColourId, C.well);
    editor.setColour (juce::TextEditor::outlineColourId, C.sel);
    editor.setColour (juce::TextEditor::focusedOutlineColourId, C.sel);
    editor.setColour (juce::TextEditor::textColourId, C.ink);
    editor.setColour (juce::TextEditor::highlightColourId, C.sel.withAlpha (0.45f));
    editor.setColour (juce::TextEditor::highlightedTextColourId, C.ink);
    editor.setColour (juce::CaretComponent::caretColourId, C.sel);
    editor.setSelectAllWhenFocused (true);
    editor.onReturnKey = [this] { finishTyping (true); };
    editor.onEscapeKey = [this] { finishTyping (false); };
    editor.onFocusLost = [this] { finishTyping (true); };
}

void ParameterBody::setCells (std::vector<Cell> c, juce::Colour bar, bool stageStyle)
{
    // a box being typed into stays open when it is still there (the host refreshed the window meanwhile)
    const std::string typingId = editing >= 0 && editing < (int) items.size() ? items[(std::size_t) editing].id : std::string();
    const std::string dragId = dragging >= 0 && dragging < (int) items.size() ? items[(std::size_t) dragging].id : std::string();
    items = std::move (c);
    barColour = bar;
    stage = stageStyle;
    editing = dragging = -1;
    for (int i = 0; i < (int) items.size(); ++i)
    {
        if (! typingId.empty() && items[(std::size_t) i].id == typingId) editing = i;
        if (! dragId.empty() && items[(std::size_t) i].id == dragId) dragging = i;
    }
    if (editing < 0 && editor.isVisible()) editor.setVisible (false);
    repaint();
}

const ParameterBody::Cell* ParameterBody::cell (const std::string& id) const
{
    for (const auto& c : items) if (c.id == id) return &c;
    return nullptr;
}

std::string ParameterBody::typing() const { return editing >= 0 && editing < (int) items.size() ? items[(std::size_t) editing].id : std::string(); }

int ParameterBody::cellAt (juce::Point<float> p) const
{
    for (int i = 0; i < (int) items.size(); ++i)
        if (items[(std::size_t) i].type != Cell::Type::label && items[(std::size_t) i].type != Cell::Type::note && items[(std::size_t) i].type != Cell::Type::hint && items[(std::size_t) i].bounds.contains (p)) return i;
    return -1;
}

bool ParameterBody::typeInto (const std::string& id, const std::string& text)
{
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& c = items[(std::size_t) i];
        if (c.id != id) continue;
        if (! c.unavailable.empty() || ! c.parse || ! c.commit) return false;
        if (c.type == Cell::Type::big || c.type == Cell::Type::value)
        {
            beginTyping (i);
            editor.setText (juce::String::fromUTF8 (text.c_str()), false);
            finishTyping (true);
        }
        else
        {
            const auto v = c.parse (text);
            auto commit = c.commit;
            const auto what = c.what;
            if (! v) { if (onRefused) onRefused ("\"" + text + "\" is not " + what); return true; }
            commit (*v);
        }
        return true;
    }
    return false;
}

bool ParameterBody::press (const std::string& id)
{
    for (const auto& c : items)
        if (c.id == id)
        {
            if (! c.unavailable.empty() || ! c.click) return false;
            auto click = c.click;   // the click may rebuild the cells
            click();
            return true;
        }
    return false;
}

void ParameterBody::beginTyping (int i)
{
    if (i < 0 || i >= (int) items.size()) return;
    editing = i;
    const auto& c = items[(std::size_t) i];
    const bool big = c.type == Cell::Type::big;
    const auto r = big ? juce::Rectangle<float> (c.bounds.getX() + 5, c.bounds.getY() + 5 + 18.2f - 2, c.bounds.getWidth() - 10, lineHeight (21) + 4)
                       : c.bounds.reduced (2);
    editor.setFont (Theme::font (big ? 21.f : 16.f, big ? Weight::bold : Weight::semibold));
    editor.setJustification (big ? juce::Justification::centredLeft : juce::Justification::centred);
    editor.setIndents (big ? 6 : 4, 0);
    editor.setBounds (r.getSmallestIntegerContainer());
    editor.setText (juce::String::fromUTF8 ((c.format ? c.format (c.value) : std::string()).c_str()), false);
    editor.setVisible (true);
    editor.selectAll();
    if (isShowing()) editor.grabKeyboardFocus();
    repaint();
}

void ParameterBody::finishTyping (bool set)
{
    if (editing < 0 || editing >= (int) items.size()) { editing = -1; return; }
    const auto c = items[(std::size_t) editing];
    const auto text = editor.getText().toStdString();
    editing = -1;
    editor.setVisible (false);
    repaint();
    if (! set || ! c.parse || ! c.commit) return;
    if (c.format && text == c.format (c.value)) return;   // nothing typed: nothing set
    const auto v = c.parse (text);
    if (! v) { if (onRefused) onRefused ("\"" + trimmed (text) + "\" is not " + c.what); return; }
    c.commit (*v);
}

void ParameterBody::mouseDown (const juce::MouseEvent& e)
{
    dragging = -1;
    dragged = false;
    const int i = cellAt (e.position);
    if (i < 0) return;
    const auto& c = items[(std::size_t) i];
    if (c.unavailable.empty() && c.drag && (c.type == Cell::Type::big || c.type == Cell::Type::value))
    {
        dragging = i;
        dragFrom = c.value;
    }
}

void ParameterBody::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0 || dragging >= (int) items.size()) return;
    const float dy = (float) e.getDistanceFromDragStartY();
    if (! dragged && std::abs (dy) < 3) return;
    if (! dragged && onDragging) onDragging (true);
    dragged = true;
    auto& c = items[(std::size_t) dragging];
    const double before = c.value;
    c.value = c.drag (dragFrom, dy);
    repaint();
    if (c.value != before && c.commit) { const auto set = c.commit; set (c.value); }   // rebuilds the cells: setCells keeps the drag
}

void ParameterBody::mouseUp (const juce::MouseEvent& e)
{
    if (dragging < 0 && std::exchange (dragged, false))   // the box went away while it was dragged (an undo from the keys): the drag still ends
    {
        if (onDragging) onDragging (false);
        return;
    }
    if (dragging >= 0 && dragging < (int) items.size())
    {
        const auto c = items[(std::size_t) dragging];
        const int i = dragging;
        dragging = -1;
        if (! dragged) beginTyping (i);
        else if (onDragging) onDragging (false);   // its values are set already
        dragged = false;
        repaint();
        return;
    }
    const int i = cellAt (e.position);
    if (i < 0 || i != cellAt (e.mouseDownPosition)) return;
    const auto& c = items[(std::size_t) i];
    if (! c.unavailable.empty() || ! c.click) return;
    auto click = c.click;
    click();
}

void ParameterBody::mouseMove (const juce::MouseEvent& e)
{
    const int i = cellAt (e.position);
    if (i < 0 || ! items[(std::size_t) i].unavailable.empty()) setMouseCursor (juce::MouseCursor::NormalCursor);
    else if (items[(std::size_t) i].drag) setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::String ParameterBody::getTooltip()
{
    const int i = cellAt (getMouseXYRelative().toFloat());
    if (i < 0) return {};
    const auto& c = items[(std::size_t) i];
    return juce::String::fromUTF8 ((c.unavailable.empty() ? c.tooltip : c.unavailable).c_str());
}

void ParameterBody::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat();
    if (stage)
    {
        // as a stage row (.st): raised, radius 7, the stage's 5 px colour bar
        g.setColour (C.raised);
        g.fillRoundedRectangle (r, 7.f);
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path p;
        p.addRoundedRectangle (r, 7.f);
        g.reduceClipRegion (p);
        g.setColour (barColour);
        g.fillRect (r.withWidth (5));
    }
    else
    {
        // inside the Effects module, under its effect: a 1 px line, radius 7, and the effect's 6 px bar
        g.setColour (C.line);
        g.drawRoundedRectangle (r.reduced (0.5f), 7.f, 1.f);
        g.setColour (barColour);
        g.fillRoundedRectangle (r.getX() + 3, r.getY() + 8, 4, r.getHeight() - 16, 2.f);
    }
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& c = items[(std::size_t) i];
        const auto b = c.bounds;
        const bool dim = ! c.unavailable.empty();
        const bool active = i == dragging || i == editing;
        if (dim) g.beginTransparencyLayer (0.62f);
        switch (c.type)
        {
            case Cell::Type::big:
            {
                // .pv .big: well, 1 px line, radius 7, padding 4 10; label 14 px, value 21 px bold
                valueBox (g, b, active, barColour);
                drawText (g, c.label, { b.getX() + 11, b.getY() + 5, b.getWidth() - 22, 18.2f }, 14, Weight::semibold, C.ink2);
                if (i != editing) drawText (g, c.format ? c.format (c.value) : c.text, { b.getX() + 11, b.getY() + 5 + 18.2f, b.getWidth() - bigValueSides, lineHeight (21) }, 21, Weight::bold, C.ink);     // as in the drawings, a long value uses the space at its right
                break;
            }
            case Cell::Type::value:
            {
                // .val: well, 1 px line, radius 7, 16 px semibold
                valueBox (g, b, active, barColour);
                if (i != editing)
                    drawText (g, dim && c.type == Cell::Type::value && c.id.rfind ("tension", 0) == 0 ? "\xe2\x80\x94" : (c.format ? c.format (c.value) : c.text),
                              b.reduced (4, 0), 16, Weight::semibold, C.ink, juce::Justification::centred);
                break;
            }
            case Cell::Type::icon:
            {
                // editor-3a-v1's .curves i: well, 1 px line, radius 5; the chosen one in the accent with an inset ring.
                // The curve is drawn from tg.fade/1 itself (rising for a fade-in, falling for a fade-out).
                g.setColour (C.well);
                g.fillRoundedRectangle (b, 5.f);
                g.setColour (c.selected ? C.sel : C.line);
                g.drawRoundedRectangle (b.reduced (c.selected ? 1.f : 0.5f), 5.f, c.selected ? 2.f : 1.f);
                const auto a = b.reduced (b.getWidth() * 0.16f, b.getHeight() * 0.2f);
                juce::Path p;
                for (int k = 0; k <= 32; ++k)
                {
                    const double x = k / 32.0;
                    const double gain = dsp::fadeGain (curveMethods[juce::jlimit (0, 4, c.curve)], c.shape, c.falling ? 1.0 - x : x);
                    const juce::Point<float> pt (a.getX() + (float) x * a.getWidth(), a.getBottom() - (float) gain * a.getHeight());
                    if (k == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                g.setColour (C.ink);
                g.strokePath (p, juce::PathStrokeType (2.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                break;
            }
            case Cell::Type::button:
                if (c.selected) { g.setColour (barColour); g.fillRoundedRectangle (b, 7.f); }      // as a chosen mode of the module
                else valueBox (g, b, active, barColour);
                drawText (g, c.text, b.reduced (4, 0), 15, c.selected ? Weight::bold : Weight::semibold, c.selected ? C.moduleInk : C.ink, juce::Justification::centred);
                break;
            case Cell::Type::menu:
            {
                // .menu: well, 1 px line, radius 7, 16 px semibold at the left, the arrow at the right
                valueBox (g, b, active, barColour);
                drawText (g, c.text, b.withTrimmedLeft (11).withTrimmedRight (28), 16, Weight::semibold, C.ink);
                juce::Path p;
                p.startNewSubPath (b.getRight() - 21, b.getCentreY() - 3);
                p.lineTo (b.getRight() - 15.5f, b.getCentreY() + 3);
                p.lineTo (b.getRight() - 10, b.getCentreY() - 3);
                g.setColour (C.ink2);
                g.strokePath (p, juce::PathStrokeType (2.f));
                break;
            }
            case Cell::Type::segment:
            {
                // .seg: one well for the row, the choice filled with the effect's colour
                juce::Path p;
                p.addRoundedRectangle (b.getX(), b.getY(), b.getWidth(), b.getHeight(), 8.f, 8.f, c.first, c.last, c.first, c.last);
                g.setColour (C.well);
                g.fillPath (p);
                g.setColour (C.line);
                g.fillRect (b.withHeight (1).reduced (c.first || c.last ? 6.f : 0.f, 0));
                g.fillRect (b.withTop (b.getBottom() - 1).reduced (c.first || c.last ? 6.f : 0.f, 0));
                {
                    juce::Graphics::ScopedSaveState clip (g);          // the outline of its end, open towards its neighbour
                    g.reduceClipRegion (b.getSmallestIntegerContainer());
                    g.drawRoundedRectangle (b.withTrimmedLeft (c.first ? 0.5f : -20.f).withTrimmedRight (c.last ? 0.5f : -20.f).reduced (0, 0.5f), 8.f, 1.f);
                }
                if (c.selected) { g.setColour (barColour); g.fillRoundedRectangle (b.reduced (c.first || c.last ? 3.f : 1.f, 3.f), 6.f); }
                drawText (g, c.text, b, 14.5f, c.selected ? Weight::bold : Weight::semibold, c.selected ? C.moduleInk : C.ink2, juce::Justification::centred);
                break;
            }
            case Cell::Type::hint:
            {
                const auto rows = juce::StringArray::fromLines (juce::String::fromUTF8 (c.text.c_str()));
                for (int k = 0; k < rows.size(); ++k) rich (g, rows[k].toStdString(), b.getX(), baselineIn (b.getY() + (float) k * 20, 20, 15), 15, Weight::regular, C.ink2, Weight::bold, C.ink);
                break;
            }
            case Cell::Type::add:
                // .addfx: 1 px dashed line, radius 7, 15 px semibold ink2
                dashedRoundRect (g, b, 7.f, C.line);
                drawText (g, c.text, b, 15, Weight::semibold, C.ink2, juce::Justification::centred);
                break;
            case Cell::Type::badge:   // the warning chip's colours
                g.setColour (C.warnBg);
                g.fillRoundedRectangle (b, b.getHeight() / 2);
                g.setColour (C.warnBorder);
                g.drawRoundedRectangle (b.reduced (0.5f), b.getHeight() / 2, 1.f);
                drawText (g, c.text, b, 14, Weight::semibold, C.warnInk, juce::Justification::centred);
                break;
            case Cell::Type::note:
            {
                // something to know, not a fault: the well with the effect's own colour at its edge, the main ink, 16 px
                g.setColour (C.well);
                g.fillRoundedRectangle (b, 7.f);
                g.setColour (barColour);
                g.fillRoundedRectangle (b.getX() + 7, b.getY() + 8, 4, b.getHeight() - 16, 2.f);
                const auto lines = juce::StringArray::fromLines (juce::String::fromUTF8 (c.text.c_str()));
                for (int k = 0; k < lines.size(); ++k)
                    drawText (g, lines[k].toStdString(), { b.getX() + 20, b.getY() + 7 + (float) k * kNoteLine, b.getWidth() - 26, kNoteLine }, 16, Weight::semibold, C.ink);
                break;
            }
            case Cell::Type::label:
                drawText (g, c.text, b, c.selected ? 15.f : 14.f, c.selected ? Weight::bold : Weight::semibold, c.selected ? C.ink : C.ink2);
                break;
        }
        if (dim) g.endTransparencyLayer();
        if (i == keyCell && hasKeyboardFocus (false)) { g.setColour (C.ink); g.drawRoundedRectangle (b.reduced (1), 7.f, 2.f); }
    }
}

bool ParameterBody::takesKeys (int i) const
{
    if (i < 0 || i >= (int) items.size()) return false;
    const auto& c = items[(std::size_t) i];
    return c.unavailable.empty() && (c.click || c.commit);
}

void ParameterBody::focusGained (FocusChangeType why)
{
    if (why != focusChangedDirectly && ! takesKeys (keyCell))
    {
        const bool back = why == focusChangedByTabKey && juce::ModifierKeys::currentModifiers.isShiftDown();
        keyCell = back ? (int) items.size() - 1 : 0;
        while (keyCell >= 0 && keyCell < (int) items.size() && ! takesKeys (keyCell)) keyCell += back ? -1 : 1;
    }
    repaint();
}

bool ParameterBody::keyPressed (const juce::KeyPress& k)
{
    using K = juce::KeyPress;
    if (editing >= 0) return false;
    const bool shift = k.getModifiers().isShiftDown();
    if (k.getKeyCode() == K::tabKey)
    {
        for (int i = keyCell + (shift ? -1 : 1); i >= 0 && i < (int) items.size(); i += shift ? -1 : 1) if (takesKeys (i)) { keyCell = i; repaint(); return true; }
        keyCell = -1;
        return false;                                  // out of the body, to the next control
    }
    if (! takesKeys (keyCell)) return false;
    const auto c = items[(std::size_t) keyCell];       // a copy: setting a value makes the cells anew
    if (k.getKeyCode() == K::returnKey)
    {
        if (c.click) c.click(); else if (c.type == Cell::Type::big || c.type == Cell::Type::value) beginTyping (keyCell);
        return true;
    }
    if (c.drag && c.commit && (k.getKeyCode() == K::upKey || k.getKeyCode() == K::downKey))
    {
        const double v = c.drag (c.value, (k.getKeyCode() == K::upKey ? -1.f : 1.f) * (shift ? 10.f : 1.f));
        if (v != c.value) c.commit (v);
        return true;
    }
    return false;
}

// ================================================================================================ sample inset
void SampleInset::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto box = getLocalBounds().toFloat();
    g.setColour (C.well);
    g.fillRoundedRectangle (box, 6.f);
    g.setColour (C.line);
    g.drawRoundedRectangle (box.reduced (0.5f), 6.f, 1.f);
    if (! pcm || pcm->channels.empty()) return;
    const auto r = box.reduced (1.f);
    const std::int64_t first = marker - pre, n = pre + post;
    const int lanes = (int) std::min<std::size_t> (2, pcm->channels.size());
    float peak = 1e-6f;
    for (int c = 0; c < lanes; ++c)
        for (std::int64_t i = 0; i < n; ++i)
        {
            const auto f = first + i;
            if (f >= 0 && f < pcm->frames()) peak = std::max (peak, std::abs (pcm->channels[(std::size_t) c][(std::size_t) f]));
        }
    const float k = 0.86f / peak, lh = r.getHeight() / lanes, step = r.getWidth() / (float) n;
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (r.toNearestInt());
    for (int c = 0; c < lanes; ++c)
    {
        const float top = r.getY() + c * lh, cy = top + lh / 2, amp = lh / 2 - 6;
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.fillRect (r.getX(), std::round (cy), r.getWidth(), 1.f);
        if (c > 0) { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (r.getX(), std::round (top), r.getWidth(), 1.f); }
        const juce::Colour col = c == 0 ? C.ink : C.sky;
        juce::Path line;
        std::vector<juce::Point<float>> pts;
        for (std::int64_t i = 0; i < n; ++i)
        {
            const auto f = first + i;
            if (f < 0 || f >= pcm->frames()) continue;
            const juce::Point<float> p (r.getX() + step * ((float) i + 0.5f), cy - pcm->channels[(std::size_t) c][(std::size_t) f] * k * amp);
            if (pts.empty()) line.startNewSubPath (p); else line.lineTo (p);
            pts.push_back (p);
        }
        g.setColour (col);
        g.strokePath (line, juce::PathStrokeType (1.6f));
        for (auto p : pts) g.fillEllipse (p.x - 2.6f, p.y - 2.6f, 5.2f, 5.2f);
    }
    g.setColour (C.sel);   // the marker on the boundary before its frame
    g.fillRect (std::round (r.getX() + step * (float) pre) - 1.5f, r.getY(), 3.f, r.getHeight());
}

// ================================================================================================ overview strip
void OverviewStrip::setState (std::optional<std::pair<std::int64_t, std::int64_t>> r, double f, double t, std::optional<std::int64_t> p)
{
    region = r;
    from = f;
    to = t;
    playhead = p;
    repaint();
}

double OverviewStrip::frameAtX (float x) const
{
    return pcm ? (double) x / juce::jmax (1, getWidth()) * (double) pcm->frames() : 0.0;
}

void OverviewStrip::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const float w = (float) getWidth(), h = (float) getHeight();
    juce::Path clip;
    clip.addRoundedRectangle (getLocalBounds().toFloat(), 6.f);
    g.reduceClipRegion (clip);
    g.fillAll (C.well);
    samplesRead = 0;
    if (! pcm || pcm->frames() == 0) return;
    const double frames = (double) pcm->frames();
    auto X = [&] (double f) { return (float) (f / frames * w); };
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int cols = (int) std::lround (w * scale);
    const float px = 1.f / scale, cy = h / 2, amp = h / 2 - 3;
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (0.f, std::round (cy), w, 1.f);
    // a long source is drawn from its levels (all channels together), a short one from the PCM
    const bool fromLevels = levels && levels->frames == pcm->frames() && pcm->frames() > WaveformView::directFramesBudget
                            && cols > 0 && levels->detailAvailable (frames / cols);
    for (int c = 0; c < cols; ++c)
    {
        const double a = frames * c / cols, b = frames * (c + 1) / cols;
        float lo = 1e9f, hi = -1e9f;
        if (fromLevels)
        {
            const auto i0 = (std::int64_t) std::ceil (a), i1 = std::min (pcm->frames(), (std::int64_t) std::ceil (b));
            if (i1 > i0)
            {
                levels->envelope (i0, i1, 1, -1, scratch);
                if (! scratch.empty() && ! scratch[0].empty) { lo = scratch[0].min; hi = scratch[0].max; }
            }
        }
        else
            for (auto i = (std::int64_t) std::ceil (a); (double) i < b && i < pcm->frames(); ++i)
            {
                for (const auto& ch : pcm->channels) { lo = std::min (lo, ch[(std::size_t) i]); hi = std::max (hi, ch[(std::size_t) i]); }
                samplesRead += (std::int64_t) pcm->channels.size();
            }
        if (lo > hi) continue;
        const bool inside = ! region || (a >= (double) region->first && b <= (double) region->second);
        g.setColour (inside ? C.waveTile : C.waveOutsideRegion);
        g.fillRect (c * px, cy - hi * amp, px, std::max (px, (hi - lo) * amp));
    }
    if (region)
    {
        g.setColour (C.sel);
        const float a = X ((double) region->first), b = X ((double) region->second);
        g.drawRect (juce::Rectangle<float> (a, 0, b - a, h), 2.f);   // CSS strokeRect(a + 1, 1, ..) at 2 px covers a .. a + 2
    }
    if (to > from)
    {
        const float a = X (from), b = X (to);
        g.setColour (rgba (20, 22, 26, 0.5f));
        if (a > 0) g.fillRect (0.f, 0.f, a, h);
        if (b < w) g.fillRect (b, 0.f, w - b, h);
        g.setColour (C.ink);
        g.drawRect (juce::Rectangle<float> (a, 0, b - a, h), 2.f);
    }
    if (playhead) { g.setColour (C.amber); g.fillRect (std::round (X ((double) *playhead)) - 1, 0.f, 2.f, h); }
    if (! caption.empty())
    {
        // .cap: 14 px semibold, a backplate rgba(26,29,34,.82), padding 2 x 6, radius 4, at 8, 6
        const float cw = measureText (caption, 14, Weight::semibold) + 12, ch = lineHeight (14) + 4;
        juce::Rectangle<float> r (8, 6, cw, ch);
        g.setColour (rgba (26, 29, 34, 0.82f));
        g.fillRoundedRectangle (r, 4.f);
        drawText (g, caption, r, 14, Weight::semibold, C.ink, juce::Justification::centred);
    }
}

void OverviewStrip::mouseDown (const juce::MouseEvent& e)
{
    const double f = frameAtX (e.position.x), span = to - from;
    grabOffset = f >= from && f <= to ? f - from : span / 2;
    if (! (f >= from && f <= to)) mouseDrag (e);
}

void OverviewStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (! pcm) return;
    const double span = to - from;
    const double f = juce::jlimit (-span / 2, (double) pcm->frames() - span / 2, frameAtX (e.position.x) - grabOffset);
    if (onViewMoved) onViewMoved (f);
}

// ================================================================================================ window
const std::string& EditorWindowA::reason (const std::string& key)
{
    static const std::string none;
    const std::pair<const char*, const std::string*> all[] = { { "stretch", &kStretch }, { "akai", &kAkai }, { "time-repitch", &kTimeRepitch }, { "shift", &kShift },
                                                               { "vintage", &kVintage }, { "compressor", &kCompressor }, { "dc", &kDc }, { "spectrogram", &kSpectrogram },
                                                               { "slices-to-virtual", &kSlicesToVirtual }, { "host", &kHost } };
    for (auto [k, v] : all) if (key == k) return *v;
    return none;
}

EditorWindowA::EditorWindowA()
{
    setWantsKeyboardFocus (true);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &undo, &redo, &save, &saveAs, &render, &exportButton, &close, &leftClip, &rackClip, &addSection,
                                                                        &viewTabs, &lanes, &snap, &overview, &wave, &inset, &sliceMethod,
                                                                        &sensitivity, &equalCount, &equalCustom, &playSlice, &addSlice, &removeSlice, &slicesToVirtual, &scrollBack, &scrollFwd,
                                                                        &zoomOut, &zoomFit, &zoomIn, &zoomSelection, &zoomSamples,
                                                                        &ab, &transport, &keysPlay, &noteNames, &midi, &keyboard, &peakView, &outputView })
        addAndMakeVisible (c);
    addChildComponent (placement);
    addChildComponent (editOrBreak);
    editOrBreak.onChange = [this] (int) { editOrBreak.setSelected (0); if (onBreakView) onBreakView(); };
    for (auto* b : { &openOriginal, &locateOriginal, &revealOriginal, &storage }) addChildComponent (b);
    openOriginal.setTooltip ("Starts a new edit of the original file. This edit stays open as it is.");
    locateOriginal.setTooltip ("Shows the original file in the library's list.");
    revealOriginal.setTooltip ("Shows the original file in the Finder.");
    storage.setTooltip ("Where your edits and the audio dragged out are kept.");
    addChildComponent (picker);
    addChildComponent (loud);
    peakView.onAction = [this]
    {
        if (loud.showsDetails()) loud.close();
        else if (! loudNumbers.rows.empty()) loud.showDetails (loudNumbers, { peakView.getX(), peakView.getY() - 8 }, loudCanTurnDown);
    };
    outputView.onAction = [this] { if (onClearOutput) onClearOutput(); };
    loud.onChoice = [this] (bool question, LoudPanel::Choice choice)
    {
        if (isShowing()) (cover != nullptr ? cover : this)->grabKeyboardFocus();              // the computer's keys play notes again
        if (question) { if (auto answer = std::exchange (loudAnswer, nullptr)) answer (choice); }
        else if (choice == LoudPanel::Choice::fit && onTurnDown) onTurnDown();
    };
    placement.onClick = [this] { if (onPlacement) onPlacement(); };
    addSection.onChoose = [this] { openPlacePicker(); };
    picker.onClosed = [this] { addSection.placeField().grabKeyboardFocus(); };
    for (auto* c : { &leftClip, &rackClip }) c->setInterceptsMouseClicks (false, true);
    leftClip.addAndMakeVisible (historyView);
    leftClip.addAndMakeVisible (versions);
    historyView.setViewedComponent (&history, false);
    historyView.setScrollBarsShown (false, false, true, false);   // scrolls by wheel and drag; no bar is drawn (none in the mockup)
    for (juce::Component* c : std::initializer_list<juce::Component*> { &pitchHead, &timeHead, &effectsHead, &pitchMode, &transients })
        rackClip.addAndMakeVisible (c);
    rackClip.addChildComponent (paramBody);   // PB: opened under a stage row or an effect
    rackClip.addChildComponent (timeControls);
    for (auto* b : { &paramBody, &timeControls }) b->onRefused = [this] (const std::string& why) { showRefusal ({ why }); };
    history.setRowHeight (29);   // variant A: .left .hist li { min-height: 29px }
    versions.setRowHeight (27);  //            .left .vers li { min-height: 27px }
    ab.setStretch (true);
    wave.setCornerRadii (0, 6);   // .main { border-radius: 0 0 6px 6px }

    // unavailable now, whatever the content
    pitchMode.setUnavailable (1, kShift);
    pitchMode.setUnavailable (2, kShift);
    hostReasons["slices-to-virtual"] = kSlicesToVirtual;   // until a host that stores slices clears it (D-40)
    transients.setUnavailable (kStretch);
    effectsHead.setHint ("drag to reorder \xc2\xb7 + Add");

    // toolbar
    undo.onClick = [this]
    {
        if (model.historyCurrent <= 0) return;
        --model.historyCurrent;
        emit ({ "undo" });
        refresh();
    };
    redo.onClick = [this]
    {
        if (model.historyCurrent + 1 >= (int) model.history.size()) return;
        ++model.historyCurrent;
        emit ({ "redo" });
        refresh();
    };
    save.onClick = [this] { emit ({ "save" }); };
    saveAs.onClick = [this] { emit ({ "save-as" }); };
    render.onClick = [this] { emit ({ "render" }); };
    exportButton.onClick = [this] { emit ({ "export" }); };
    close.onClick = [this] { emit ({ "close" }); };
    // left
    for (auto* b : { &paramBody, &timeControls }) b->onDragging = [this] (bool on) { emit ({ "value-drag", on ? 1 : 0 }); };
    history.onStepClicked = [this] (int i) { model.historyCurrent = i; emit ({ "history", i }); refresh(); };
    versions.onVersionClicked = [this] (int i) { if (! hostConnected) return; model.openVersion = i; emit ({ "version", i }); refresh(); };
    tile.fileToDrag = [this]() -> std::optional<juce::File> { return fileToDrag ? fileToDrag() : std::nullopt; };
    tile.onPointerOver = [this] { if (onTilePointerOver) onTilePointerOver(); };
    tile.internalDrag = [this] { return tileDrag ? tileDrag (tile) : false; };
    // centre
    viewTabs.onChange = [this] (int i)
    {
        wave.setDisplay (i == 1 ? WaveformView::Display::spectrogram : WaveformView::Display::waveform);
        updateSpectrogramSide();
        emit ({ "view-tab", i });
    };
    lanes.onChange = [this] (int i)
    {
        showLanes (i);
        emit ({ "lanes", i });
        refresh();
        updateSpectrogramSide();
    };
    snap.onChange = [this] (bool b) { emit ({ "snap", b ? 1 : 0 }); };
    overview.onViewMoved = [this] (double f) { const double span = wave.viewEnd() - wave.viewStart(); wave.setView (f, f + span); };
    wave.onViewChanged = [this]
    {
        model.viewFrom = wave.viewStart();
        model.viewTo = wave.viewEnd();
        overview.setState (std::make_pair (model.regionStart, model.regionEnd), model.viewFrom, model.viewTo, model.playhead);
        repaint();
    };
    wave.onPlayheadSet = [this] (std::int64_t f) { model.playhead = f; overview.setState (std::make_pair (model.regionStart, model.regionEnd), model.viewFrom, model.viewTo, f); emit ({ "playhead", f }); };
    wave.onRegionChanged = [this] (std::int64_t a, std::int64_t b) { setRegion (a, b); };
    wave.onRegionDragEnded = [this] { emit ({ "region-done" }); };
    wave.snapFrame = [this] (std::int64_t f) { return snap.isOn() ? snapToZero (f) : f; };
    sliceMethod.onChange = [this] (int) { detectSlices(); };
    sensitivity.onChange = [this] (double v) { model.sensitivity = (int) std::lround (v * 100); if (sliceMethod.getSelected() == 0) detectSlices(); else repaint(); };
    playSlice.onClick = [this] { emit ({ "play-slice", model.selectedSlice }); };
    addSlice.onClick = [this] { if (model.playhead) addSliceAt (*model.playhead); };
    removeSlice.onClick = [this] { removeSliceMarker (model.selectedSlice); };
    // SV-BETA-004: the markers by hand, on the waveform
    wave.onSliceAdd = [this] (std::int64_t f) { addSliceAt (f); };
    wave.onSliceSelected = [this] (int i) { selectSlice (i); };
    wave.onSliceMoved = [this] (int i, std::int64_t was, std::int64_t to)
    {
        if (i <= 0 || i >= (int) model.slices.size()) return;
        model.slices[(std::size_t) i] = to;
        emit ({ "slice-move", was, to });
        refresh();
    };
    wave.onSliceDragEnded = [this] { emit ({ "slice-move-done" }); };
    wave.onSliceMenu = [this] (int i)
    {
        selectSlice (i);
        juce::PopupMenu m;
        m.addItem (1, "Remove slice " + juce::String (i + 1), i > 0);
        m.addItem (2, "Play slice " + juce::String (i + 1));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&wave).withMousePosition(), [safe = juce::Component::SafePointer<EditorWindowA> (this), i] (int chosen)
        {
            if (safe == nullptr) return;
            if (chosen == 1) safe->removeSliceMarker (i);
            if (chosen == 2) safe->emit ({ "play-slice", i });
        });
    };
    // SV-BETA-006: how many equal slices
    equalCount.onChange = [this] (int i) { static const int n[] = { 4, 8, 16, 32, 64 }; setEqualCount (n[i], true); };
    equalCustom.setFont (Theme::font (15, Weight::semibold));
    equalCustom.setJustification (juce::Justification::centred);
    equalCustom.setInputRestrictions (4, "0123456789");
    equalCustom.setTooltip ("Any number of equal slices, 1 to 4096: type it and press Enter.");
    equalCustom.setColour (juce::TextEditor::backgroundColourId, Theme::colours().well);
    equalCustom.setColour (juce::TextEditor::outlineColourId, Theme::colours().line);
    equalCustom.setColour (juce::TextEditor::focusedOutlineColourId, Theme::colours().sel);
    equalCustom.setColour (juce::TextEditor::textColourId, Theme::colours().ink);
    equalCustom.setColour (juce::CaretComponent::caretColourId, Theme::colours().sel);
    equalCustom.setText ("16", false);
    equalCustom.onReturnKey = [this] { typeEqualCount (equalCustom.getText().toStdString()); grabKeyboardFocus(); };
    equalCustom.onEscapeKey = [this] { equalCustom.setText (juce::String (equalSlices), false); grabKeyboardFocus(); };
    equalCustom.onFocusLost = [this] { equalCustom.setText (juce::String (equalSlices), false); };
    // S-7: the host makes the virtual samples (D-40); the window says how many
    slicesToVirtual.onClick = [this]
    {
        const auto n = model.slicesToMake >= 0 ? (std::int64_t) model.slicesToMake : (std::int64_t) model.slices.size();
        if (n > 0) emit ({ "slices-to-virtual", n });
    };
    auto span = [this] { return wave.viewEnd() - wave.viewStart(); };
    scrollBack.onClick = [this, span] { wave.setView (wave.viewStart() - span() / 4, wave.viewEnd() - span() / 4); };
    scrollFwd.onClick = [this, span] { wave.setView (wave.viewStart() + span() / 4, wave.viewEnd() + span() / 4); };
    zoomOut.onClick = [this] { wave.zoomAround ((wave.viewStart() + wave.viewEnd()) / 2, 2.0); };
    zoomIn.onClick = [this] { wave.zoomAround ((wave.viewStart() + wave.viewEnd()) / 2, 0.5); };
    zoomFit.onClick = [this] { if (model.pcm) wave.setView (0, (double) model.pcm->frames()); };
    zoomSelection.onClick = [this]
    {
        const int i = model.selectedSlice;
        if (i >= 0 && i < (int) model.slices.size())
            wave.setView ((double) model.slices[(std::size_t) i], (double) (i + 1 < (int) model.slices.size() ? model.slices[(std::size_t) i + 1] : model.regionEnd));
        else wave.setView ((double) model.regionStart, (double) model.regionEnd);
    };
    zoomSamples.onClick = [this]   // one frame per logical pixel, around the playhead
    {
        const double c = model.playhead ? (double) *model.playhead : (wave.viewStart() + wave.viewEnd()) / 2, w = wave.getWidth();
        wave.setView (c - w / 2, c + w / 2);
    };
    // rack
    pitchHead.onStateChange = [this] (StageState s) { model.pitchOn = s == StageState::on; emit ({ "stage", model.pitchOn ? 1 : 0, 0, "5a" }); };
    timeHead.onStateChange = [this] (StageState s) { emit ({ "stage", s == StageState::on ? 1 : 0, 0, "5b" }); showTime(); };
    pitchMode.onChange = [this] (int i) { model.pitchMode = i; emit ({ "pitch-mode", i }); };
    for (auto* h : { &pitchHead, &timeHead, &effectsHead })
        h->onHeaderClicked = [this, h] (juce::Point<float> p)
        {
            if (h == &effectsHead && p.x > h->getWidth() - 10 - measureText ("+ Add", 14, Weight::bold) - 4)
            {
                addEffectMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&effectsHead), [this] (int r)
                {
                    if (r == 1) model.effects.push_back ({ "Equaliser", "flat", Theme::colours().violet, StageState::on, {} });
                    if (r == 2) model.effects.push_back ({ "Stereo width", "100 %", Theme::colours().sky, StageState::on, {} });
                    if (r == 4) model.effects.push_back ({ "Vintage sampler", "SP-1200 style \xc2\xb7 drive 0.00", Theme::colours().coral, StageState::on, {} });
                    if (r == 7) model.effects.push_back ({ "Filter", "Low-pass", Theme::colours().violet, StageState::bypassed, {} });
                    if (r == 8) model.effects.push_back ({ "Transient shaper", "Attack 0.0", Theme::colours().amber, StageState::on, {} });
                    if (r == 1 || r == 2 || r == 4 || r == 7 || r == 8)
                    {
                        emit ({ "effect-add", 0, 0, model.effects.back().name });
                        refresh();
                        if (! model.effects.empty() && model.effects.back().editable) openParameters ("fx" + std::to_string (model.effects.size() - 1));   // PB
                    }
                });
                return;
            }
            const std::string name = h == &pitchHead ? "Pitch" : h == &timeHead ? "Time stretch" : "Effects";
            setCollapsed (name, ! isCollapsed (name));
        };
    // dock
    ab.onChange = [this] (int i) { forcedOriginal = false; model.audition = i; updateSpectrogramSide(); emit ({ "audition", i }); };
    transport.onPlay = [this] (bool b) { emit ({ "play", b ? 1 : 0 }); };
    transport.onStop = [this] { emit ({ "stop" }); };
    transport.onLoop = [this] (bool b) { emit ({ "loop", b ? 1 : 0 }); };
    transport.onFollow = [this] (bool b) { emit ({ "follow", b ? 1 : 0 }); };
    keysPlay.onChange = [this] (int i) { emit ({ "keys-mode", i }); refresh(); };
    noteNames.onChange = [this] (int i) { model.keys.c3is60 = i == 0; emit ({ "note-names", i }); refresh(); };
    keyboard.onNoteOn = [this] (int n, float v) { playNote (n, juce::jlimit (1, 127, (int) std::lround (v * 127))); };
    keyboard.onNoteOff = [this] (int n) { releaseNote (n); };
    setHostConnected (false);
}

void EditorWindowA::openPlacePicker()
{
    picker.openBelow (getLocalArea (&addSection.placeField(), addSection.placeField().getLocalBounds()));      // D-62 (stream S)
}

void EditorWindowA::setBreakView (std::function<void()> f)
{
    onBreakView = std::move (f);
    editOrBreak.setVisible (onBreakView != nullptr);
    layoutChildren();
    repaint();
}

void EditorWindowA::setCover (juce::Component* over)
{
    if (cover != nullptr) removeChildComponent (cover);
    cover = over;
    if (cover != nullptr) { focusLost (focusChangedDirectly); addAndMakeVisible (cover); }     // no note stays on below it
    layoutChildren();
    repaint();
}

void EditorWindowA::setLoudness (const LoudLine& peak, const LoudLine& output, LoudDetails details, bool canTurnDown)
{
    peakView.setLine (peak);
    outputView.setLine (output);
    const bool same = details.title == loudNumbers.title && details.rows == loudNumbers.rows && canTurnDown == loudCanTurnDown;
    loudNumbers = std::move (details);
    loudCanTurnDown = canTurnDown;
    if (! same && loud.showsDetails()) loud.close();       // the numbers of an edit that is no more
}

void EditorWindowA::askLoud (const LoudQuestion& q, bool offersFit, std::function<void (LoudPanel::Choice)> answer)
{
    while (! model.keysOn.empty()) { const int n = model.keysOn.back(); releaseNote (n); }       // a key let go behind the question would not be heard of
    qwertyHeld.clear();
    loudAnswer = std::move (answer);
    loud.showQuestion (q, offersFit);
}

void EditorWindowA::takeBackQuestion()
{
    loudAnswer = nullptr;
    if (loud.showsQuestion()) { loud.close(); if (isShowing()) (cover != nullptr ? cover : this)->grabKeyboardFocus(); }
}

void EditorWindowA::setPlacementButton (std::string t, std::string tip)
{
    placement.setVisible (! t.empty());
    placement.setText (std::move (t));
    placement.setTooltip (juce::String::fromUTF8 (tip.c_str()));
    layoutChildren();
    repaint();
}

void EditorWindowA::setSourceActions (SourceActions a)
{
    sourceActions = std::move (a);
    openOriginal.onClick = [this] { sourceActions.open(); };
    locateOriginal.onClick = [this] { sourceActions.locate(); };
    revealOriginal.onClick = [this] { sourceActions.reveal(); };
    storage.onClick = [this] { sourceActions.storage(); };
    for (auto* b : { &openOriginal, &locateOriginal, &revealOriginal, &storage }) b->setVisible (sourceActions.open != nullptr);
    layoutChildren();
    repaint();
}

void EditorWindowA::setSourceState (std::string text, std::string tooltip)
{
    model.lockText = std::move (text);
    model.lockTooltip = std::move (tooltip);
    repaint();
}

void EditorWindowA::setHostConnected (bool c)
{
    hostConnected = c;
    SaveAndAddSection::State none;
    if (! c) none.unavailable = kHost;
    addSection.setState (none);          // the host fills it when it is there
    applyAvailability();
}

void EditorWindowA::showLanes (int i)
{
    lanePcm.reset();
    laneLevels.reset();
    laneLevelChannel = 0;
    if (i > 0 && model.pcm && model.pcm->channels.size() == 2)
    {
        auto p = std::make_shared<render::SourcePcm>();
        p->sampleRate = model.pcm->sampleRate;
        const auto& L = model.pcm->channels[0];
        const auto& R = model.pcm->channels[1];
        if (i == 1)   // Mid, amplitude-preserving: (L + R) / 2 (DSP-SPECIFICATIONS §2)
        {
            std::vector<float> m (L.size());
            for (std::size_t k = 0; k < m.size(); ++k) m[k] = (float) (((double) L[k] + (double) R[k]) * 0.5);
            // a long source's Mid lane gets its own levels, made once here, so its paints read no PCM
            if (model.levels && (std::int64_t) m.size() > WaveformView::directFramesBudget)
            {
                waveform::LevelBuilder builder (1, p->sampleRate);
                builder.add (m.data(), (std::int64_t) m.size());
                laneLevels = std::make_shared<const waveform::Levels> (builder.finish());
            }
            p->channels.push_back (std::move (m));
        }
        else
        {
            p->channels.push_back (i == 2 ? L : R);
            laneLevels = model.levels;   // the source's levels, channel 0 (L) or 1 (R)
            laneLevelChannel = i == 2 ? 0 : 1;
        }
        lanePcm = std::move (p);
    }
}

void EditorWindowA::setContent (Content c)
{
    // the same source keeps the lane shown (Mid, L or R); another source starts from its own channels
    const bool sameSource = c.pcm == model.pcm && c.levels == model.levels;
    model = std::move (c);
    if (! sameSource) showLanes (lanes.getSelected());
    if (! refusalText.empty() && model.recipeId != refusalRecipe) refusalText.clear();   // PB: a new recipe, a new state
    if (const int fx = openEffect(); paramsOpen.rfind ("fx", 0) == 0 && fx < 0) paramsOpen.clear();   // that effect is gone or not editable
    overview.setSource (model.pcm, model.levels);
    wave.setSource (model.pcm, model.levels);
    inset.setSource (model.pcm);
    if (model.viewTo > model.viewFrom) wave.setView (model.viewFrom, model.viewTo);
    tile.setFileName (model.dragFileName);
    sensitivity.setValue (model.sensitivity / 100.0);
    pitchMode.setSelected (model.pitchMode);
    transients.setOn (model.transients);
    ab.setSelected (model.audition);
    noteNames.setSelected (model.keys.c3is60 ? 0 : 1);
    midi.setState (model.midiDevice, model.midiChannel, model.midiActivity);
    pitchHead.setState (model.pitchOn ? StageState::on : StageState::bypassed);
    timeHead.setUnavailable (akaiOn() || model.timeMode == 5 ? std::string() : model.timeMode == 3 ? kAkaizer : model.timeMode == 4 ? kTimeRepitch : kStretch);
    timeHead.setState (akaiOn() ? StageState::on : StageState::off);
    refresh();
    measureSide();                                // D-63
    if (! paramsOpen.empty() || akaiOn() || timeControls.isVisible()) layoutChildren();   // PB: the body's height and values
    updateSpectrogramSide();
}

void EditorWindowA::setProcessedAudio (std::shared_ptr<const render::SourcePcm> pcm, std::string recipeId, std::int64_t regionStart, std::int64_t regionEnd,
                                       double ratio, bool reversed, std::vector<render::SlicePlace> slices)
{
    processedPcm = std::move (pcm);
    processedRecipe = std::move (recipeId);
    processedRegionStart = regionStart;
    processedRegionEnd = regionEnd;
    processedRatio = ratio > 0 ? ratio : 1.0;
    processedReversed = reversed;
    processedSlices = std::move (slices);
    updateSpectrogramSide();
}

void EditorWindowA::setSpectrogramJobs (std::function<void (std::function<void()>)> run, std::function<void (std::function<void()>)> post)
{
    wave.runSpectrogramJob = std::move (run);
    wave.postToMessageThread = std::move (post);
    measureSide();
}

// ------------------------------------------------------------------------------------------ D-63: is there a side for the width to change?
EditorWindowA::SideKey EditorWindowA::sideKey() const
{
    const bool wanted = std::any_of (model.effects.begin(), model.effects.end(), [] (const EffectRow& e) { return e.width.has_value() && e.unavailable.empty(); });
    if (! wanted || model.pcm == nullptr || model.pcm->channels.empty() || model.pcm->channels.size() > 2) return {};
    const auto frames = model.pcm->frames();
    const auto from = juce::jlimit<std::int64_t> (0, frames, model.regionStart), to = juce::jlimit<std::int64_t> (from, frames, model.regionEnd);
    return { model.pcm, from, to };
}

void EditorWindowA::measureSide()
{
    const auto key = sideKey();
    if (key.pcm == nullptr) { if (sideJob) sideJob->store (true); side.reset(); sideOf = {}; return; }
    if (sideMeasured() || ! wave.runSpectrogramJob || ! wave.postToMessageThread) return;
    if (sideJob) { sideJob->store (true); return; }       // one at a time: when it has stopped, the newest region is next
    sideJob = std::make_shared<std::atomic<bool>> (false);
    wave.runSpectrogramJob ([safe = juce::Component::SafePointer<EditorWindowA> (this), stop = sideJob, pcm = model.pcm, key, post = wave.postToMessageThread]
    {
        const auto& l = pcm->channels.front();
        const auto& r = pcm->channels.back();             // one channel made into two: the same
        const auto found = dsp::measureSideLevel (l.data() + key.from, r.data() + key.from, key.to - key.from, stop.get());
        post ([safe, found, key]
        {
            if (safe == nullptr) return;
            auto& w = *safe;
            const auto before = w.widthNotice();
            w.sideJob.reset();
            if (found && key == w.sideKey()) { w.side = found; w.sideOf = key; w.noticeChanged (before); }
            w.measureSide();                              // the region has moved on meanwhile
        });
    });
}

void EditorWindowA::setOutputChannels (int n)
{
    if (n == outputChannels) return;
    const auto before = widthNotice();
    outputChannels = n;
    noticeChanged (before);
}

std::vector<std::string> EditorWindowA::widthNotice() const
{
    std::vector<std::string> out;
    if (sideKey().pcm == nullptr) return out;
    if (outputChannels == 1) out.push_back ("Your sound output is mono. Width cannot be heard on it.");
    if (side)
        switch (side->content())
        {
            case dsp::StereoContent::same: out.push_back ("The source region is mono: left and right are the same. Width may not be heard."); break;
            case dsp::StereoContent::little:
                out.push_back ("Very little stereo in the source region: " + (std::isfinite (side->decibels()) ? "the side is " + fixed (-side->decibels(), 0) + " dB below the middle" : std::string ("the side has no sound")) + ". Width may be hard to hear.");
                break;
            case dsp::StereoContent::silent: case dsp::StereoContent::stereo: break;
        }
    return out;
}

std::string EditorWindowA::widthRemark() const
{
    if (sideKey().pcm == nullptr) return {};
    const auto c = side ? side->content() : dsp::StereoContent::stereo;
    return c == dsp::StereoContent::same ? "mono source" : c == dsp::StereoContent::little ? "very little stereo" : outputChannels == 1 ? "mono output" : "";
}

void EditorWindowA::noticeChanged (const std::vector<std::string>& before)
{
    if (widthNotice() == before) { repaint(); return; }
    // the body grows below its box, which stays where it is; the rack follows when the whole body was in view and no box is held
    const auto rack = geometry().rack;
    const auto body = parameterBounds();
    const int fx = openEffect();
    const bool inView = fx >= 0 && model.effects[(std::size_t) fx].width && body.getY() >= rack.getY() && body.getBottom() <= rack.getBottom() + 1;
    layoutChildren();
    if (inView && ! paramBody.isMouseButtonDown() && paramBody.typing().empty()) openParameters (paramsOpen);
    repaint();
}

/** Words into lines of at most `w`, as measured. */
static std::vector<std::string> wrapped (const std::string& text, float w, float px)
{
    std::vector<std::string> lines { "" };
    for (const auto& word : juce::StringArray::fromTokens (juce::String::fromUTF8 (text.c_str()), " ", ""))
    {
        const auto longer = lines.back() + (lines.back().empty() ? "" : " ") + word.toStdString();
        if (! lines.back().empty() && measureText (longer, px, Weight::semibold) > w) lines.push_back (word.toStdString()); else lines.back() = longer;
    }
    return lines;
}

static std::vector<std::string> noticeLines (const std::vector<std::string>& notice, float bodyWidth)
{
    std::vector<std::string> all;
    for (const auto& n : notice) for (auto& l : wrapped (n, bodyWidth - 14 - 10 - 28, 16)) all.push_back (std::move (l));
    return all;
}

float EditorWindowA::noticeHeight() const
{
    const auto notice = widthNotice();
    return notice.empty() ? 0.f : 14 + kNoteLine * (float) noticeLines (notice, geometry().rw - 20).size();
}

void EditorWindowA::updateSpectrogramSide()
{
    if (! model.pcm) return;
    const int n = (int) model.pcm->channels.size(), lane = lanes.getSelected();
    std::vector<int> channels { 0 };
    if (n >= 2) channels = lane == 1 ? std::vector<int> { -1 } : lane == 2 ? std::vector<int> { 0 } : lane == 3 ? std::vector<int> { 1 } : std::vector<int> { 0, 1 };
    editor::SpectroSide side;
    if (model.audition == 0)
    {
        // A · Processed: the host's render of this very recipe, mapped onto the source timeline
        side.identity = false;
        if (processedPcm && processedRecipe == model.recipeId && ! model.recipeId.empty())
        {
            side.pcm = processedPcm;
            side.key = "processed " + processedRecipe;
            side.regionStart = processedRegionStart;
            side.regionEnd = processedRegionEnd;
            side.ratio = processedRatio;
            side.reversed = processedReversed;
            side.slices = processedSlices;
            if (processedPcm->channels.size() < 2) channels = { 0 };   // a mono render: one lane
        }
        else side.key = "processed (not rendered) " + model.recipeId;
    }
    else
    {
        side.pcm = model.pcm;
        side.key = "original " + std::to_string ((std::uintptr_t) model.pcm.get()) + "/" + std::to_string (model.pcm->frames());
    }
    const bool wanted = model.audition == 0 && side.pcm == nullptr && showsSpectrogram();
    if (side.key != wave.spectrogramSide().key || channels != spectroLaneChannels)
    {
        spectroLaneChannels = channels;
        wave.setSpectrogramSide (std::move (side), channels);
    }
    if (wanted && onProcessedAudioWanted) onProcessedAudioWanted();
}

std::string EditorWindowA::renderRefusal() const
{
    if (model.refusals.empty()) return {};
    std::string s = "This recipe does not render in renderer 0.3.0: ";
    for (std::size_t i = 0; i < model.refusals.size(); ++i) s += (i ? "; " : "") + model.refusals[i];
    return s + ".";
}

void EditorWindowA::setHostUnavailable (const std::string& control, std::string reason)
{
    hostReasons[control] = std::move (reason);
    applyAvailability();
}

void EditorWindowA::setDrawsTitleBar (bool draws)
{
    if (drawTitleBar == draws) return;
    drawTitleBar = draws;
    resized();
    repaint();
}

std::string EditorWindowA::windowTitle() const
{
    return "Sample Editor \xe2\x80\x94 " + model.sampleName + (model.titleDetail.empty() ? std::string() : " " + model.titleDetail);
}

void EditorWindowA::applyAvailability()
{
    const std::string refusal = renderRefusal();
    auto hostReason = [this] (const char* control)
    {
        if (! hostConnected) return std::string (kHost);
        const auto it = hostReasons.find (control);
        return it == hostReasons.end() ? std::string() : it->second;
    };
    save.setUnavailable (hostConnected ? "" : kHost);
    saveAs.setUnavailable (hostConnected ? "" : kHost);
    close.setUnavailable (hostConnected ? "" : kHost);
    render.setUnavailable (! refusal.empty() ? refusal : hostReason ("render"));
    exportButton.setUnavailable (! refusal.empty() ? refusal : hostReason ("export"));
    {
        const auto it = hostReasons.find ("tile");
        tile.setUnavailable (! refusal.empty() ? refusal : (it == hostReasons.end() ? std::string() : it->second));
    }
    {
        // S-7 (D-40): a host that stores slices makes it available; nothing to make, nothing to do
        const auto it = hostReasons.find ("slices-to-virtual");
        std::string why = it == hostReasons.end() ? kSlicesToVirtual : it->second;
        if (why.empty() && ! hostConnected) why = kHost;
        if (why.empty() && model.slicesToMake == 0) why = "Every slice is a virtual sample already: making slices again makes none.";
        slicesToVirtual.setUnavailable (why);
    }
    ab.setUnavailable (0, refusal);
    if (! refusal.empty() && ab.getSelected() == 0) { ab.setSelected (1); model.audition = 1; forcedOriginal = true; }   // only the original can be heard
    if (refusal.empty() && forcedOriginal)   // it renders again: back to what the user had chosen, A
    {
        forcedOriginal = false;
        ab.setSelected (0);
        model.audition = 0;
    }
    undo.setUnavailable (model.historyCurrent > 0 ? "" : "Nothing to undo.");
    redo.setUnavailable (model.historyCurrent + 1 < (int) model.history.size() ? "" : "Nothing to redo.");
}

void EditorWindowA::refresh()
{
    const auto& h = model.history;
    history.setSteps (h, model.historyCurrent);
    versions.setVersions (model.versions, model.openVersion);
    applyAvailability();

    if (lanePcm) wave.setSource (lanePcm, laneLevels, laneLevelChannel);
    else if (model.pcm) wave.setSource (model.pcm, model.levels);
    WaveformView::Marks m;
    m.region = std::make_pair (model.regionStart, model.regionEnd);
    m.loop = model.loop;
    m.fadeIn = model.fadeIn;
    m.fadeOut = model.fadeOut;
    m.fadeOutLabel = model.fadeOutLabel;
    m.slices = model.slices;
    m.sliceEnd = model.regionEnd;
    m.selectedSlice = model.selectedSlice;
    m.playhead = model.playhead;
    m.bpm = model.sourceBpm;
    if (lanePcm) m.laneNames = { lanes.getSelected() == 1 ? "Mid" : lanes.getSelected() == 2 ? "L" : "R" };
    wave.setMarks (m);
    overview.setState (m.region, wave.viewStart(), wave.viewEnd(), model.playhead);
    if (model.pcm)
    {
        const double secs = (double) model.pcm->frames() / model.pcm->sampleRate;
        const double bars = model.sourceBpm > 0 ? secs * model.sourceBpm / 60.0 / 4.0 : 0;
        overview.setCaption ("Overview \xc2\xb7 drag the frame to move \xc2\xb7 " + (bars > 0 ? fixed (bars, 0) + " bars \xc2\xb7 " : std::string()) + fixed (secs, 3)
                             + " s \xc2\xb7 " + fixed (model.pcm->sampleRate / 1000.0, 1) + " kHz \xc2\xb7 " + (model.sourceFormat.empty() ? "" : model.sourceFormat + " ")
                             + (model.pcm->channels.size() == 2 ? "stereo" : std::to_string (model.pcm->channels.size()) + " ch"));
    }
    if (model.selectedSlice >= 0 && model.selectedSlice < (int) model.slices.size()) inset.setMarker (model.slices[(std::size_t) model.selectedSlice]);
    playSlice.setText ("\xe2\x96\xb6 Play slice " + std::to_string (model.selectedSlice + 1));
    const auto toMake = model.slicesToMake >= 0 ? (std::size_t) model.slicesToMake : model.slices.size();
    slicesToVirtual.setText ("Slices \xe2\x86\x92 " + std::to_string (toMake) + (toMake == 1 ? " virtual sample\xe2\x80\xa6" : " virtual samples\xe2\x80\xa6"));
    removeSlice.setUnavailable (model.selectedSlice > 0 ? "" : "The first slice starts at the region start; move the Start marker instead.");
    addSlice.setUnavailable (model.playhead && *model.playhead > model.regionStart && *model.playhead < model.regionEnd ? "" : "Set the playhead inside the region first.");

    // time stretch: every mode but Off is unavailable; a recipe that asks for one shows it as refused
    // pitch: a recipe asking for a shift mode shows it the same way (the segmented control draws it)
    auto layout = model.keys;
    if (keysPlay.getSelected() == 1) { layout.slices = std::make_pair (layout.root, (int) model.slices.size()); layout.zone.reset(); }
    keyboard.setLayout (layout);
    keyboard.setNotesOn (model.keysOn);
    pitchHead.setState (model.pitchOn ? StageState::on : StageState::bypassed);
    layoutChildren();
    repaint();
}

std::string EditorWindowA::regionBars (std::int64_t a, std::int64_t b) const
{
    if (model.sourceBpm <= 0 || ! model.pcm) return {};
    // counted to the nearest sixteenth note: a region that ends a few frames after a bar line ends on that bar
    const double bar = 4 * 60.0 / model.sourceBpm * model.pcm->sampleRate, tol = 1.0 / 16;
    const int first = (int) std::floor ((double) a / bar + tol) + 1, last = std::max (first, (int) std::ceil ((double) b / bar - tol));
    return first == last ? "bar " + std::to_string (first) : "bars " + std::to_string (first) + "\xe2\x80\x93" + std::to_string (last);
}

std::int64_t EditorWindowA::snapToZero (std::int64_t f) const
{
    if (! model.pcm) return f;
    std::vector<const float*> ptr;
    for (const auto& c : model.pcm->channels) ptr.push_back (c.data());
    const auto z = dsp::nearestZeroCrossing ({ ptr.data(), (int) ptr.size(), model.pcm->frames() }, f, 1024);
    return z ? *z : f;
}

void EditorWindowA::setRegion (std::int64_t a, std::int64_t b)
{
    model.regionStart = a;
    model.regionEnd = b;
    if (! model.slices.empty()) model.slices[0] = a;
    model.slices.erase (std::remove_if (model.slices.begin() + (model.slices.empty() ? 0 : 1), model.slices.end(),
                                        [&] (std::int64_t s) { return s <= a || s >= b; }), model.slices.end());
    if (model.selectedSlice >= (int) model.slices.size()) model.selectedSlice = (int) model.slices.size() - 1;
    for (auto& s : model.stagesBefore)
        if (s.number == "2") s.value = fmtInt (a) + " \xe2\x80\x93 " + fmtInt (b) + " \xc2\xb7 " + regionBars (a, b);
    emit ({ "region", a, b });
    refresh();
}

void EditorWindowA::selectSlice (int i)
{
    model.selectedSlice = i;
    emit ({ "slice-select", i });
    refresh();
}

void EditorWindowA::detectSlices()
{
    if (! model.pcm) return;
    std::vector<std::int64_t> next { model.regionStart };
    const auto len = model.regionEnd - model.regionStart;
    const int method = sliceMethod.getSelected();
    if (method == 0)   // tg.onset.flux/1 over the region, as EditSession::detectSlices
    {
        std::vector<const float*> ptr;
        for (const auto& c : model.pcm->channels) ptr.push_back (c.data());
        const dsp::PlanarView v { ptr.data(), (int) ptr.size(), model.pcm->frames() };
        dsp::OnsetParams params;
        params.sensitivity = model.sensitivity / 100.0;
        for (const auto& o : dsp::detectOnsets (v, model.pcm->sampleRate, params))
            if (! editor::onsetInFirstSlice (o.frame, model.regionStart, model.pcm->sampleRate, params.minGapMs) && o.frame < model.regionEnd) next.push_back (o.frame);
        checkSensitivityRange();
    }
    else if (method == 1 && model.sourceBpm > 0)   // beat grid: eighth notes at the source tempo
    {
        const double step = 30.0 / model.sourceBpm * model.pcm->sampleRate;
        for (int k = 1; (double) k * step < (double) len - 0.5; ++k) next.push_back (model.regionStart + (std::int64_t) std::llround (k * step));
    }
    else if (method == 2)   // equal: the count asked for, whatever was there before (SV-BETA-006)
    {
        const auto n = std::min<std::int64_t> (equalSlices, len);
        for (std::int64_t k = 1; k < n; ++k) next.push_back (model.regionStart + (std::int64_t) std::llround ((double) len * (double) k / (double) n));
    }
    const auto asked = method == 2 ? (std::int64_t) equalSlices : (std::int64_t) next.size();
    model.slices = std::move (next);
    model.selectedSlice = std::min (std::max (0, model.selectedSlice), (int) model.slices.size() - 1);
    if (model.playingSlice >= (int) model.slices.size()) model.playingSlice = -1;
    emit ({ "slices-detected", asked, method, std::to_string (model.sensitivity) });
    refresh();
}

// SV-BETA-006: on many samples the detector finds the same transients over the slider's whole range. Then the slicer says so
// beside the count. Measured on the host's worker (the spectrogram's), once for each audio and region: lowest, middle, highest.
void EditorWindowA::checkSensitivityRange()
{
    if (! model.pcm || (rangePcm == model.pcm && rangeStart == model.regionStart && rangeEnd == model.regionEnd)) return;
    rangePcm = model.pcm;
    rangeStart = model.regionStart;
    rangeEnd = model.regionEnd;
    sameAtAnySetting = false;
    const int asked = ++rangeAsked;
    juce::Component::SafePointer<EditorWindowA> safe (this);
    auto deliver = [safe, asked] (bool same)
    {
        if (safe == nullptr || safe->rangeAsked != asked) return;
        safe->rangeAnswered = asked;
        safe->sameAtAnySetting = same;
        safe->resized();
        safe->repaint();
    };
    auto job = [pcm = model.pcm, a = model.regionStart, b = model.regionEnd, deliver, post = wave.postToMessageThread]
    {
        std::vector<const float*> ptr;
        for (const auto& c : pcm->channels) ptr.push_back (c.data());
        const dsp::PlanarView v { ptr.data(), (int) ptr.size(), pcm->frames() };
        std::vector<std::int64_t> first;
        bool same = true;
        for (const double s : { 0.0, 0.5, 1.0 })
        {
            dsp::OnsetParams params;
            params.sensitivity = s;
            std::vector<std::int64_t> at;
            for (const auto& o : dsp::detectOnsets (v, pcm->sampleRate, params))
                if (! editor::onsetInFirstSlice (o.frame, a, pcm->sampleRate, params.minGapMs) && o.frame < b) at.push_back (o.frame);
            if (s == 0.0) first = std::move (at);
            else same = same && at == first;
        }
        if (post) post ([deliver, same] { deliver (same); });
        else deliver (same);
    };
    if (wave.runSpectrogramJob) wave.runSpectrogramJob (std::move (job));
    else job();
}

bool EditorWindowA::sensitivityChangesNothing() const
{
    return sliceMethod.getSelected() == 0 && sameAtAnySetting && rangePcm == model.pcm && rangeStart == model.regionStart && rangeEnd == model.regionEnd;
}

void EditorWindowA::setEqualCount (int n, bool slice)
{
    equalSlices = juce::jlimit (1, 4096, n);
    static const int presets[] = { 4, 8, 16, 32, 64 };
    int at = -1;
    for (int i = 0; i < 5; ++i) if (presets[i] == equalSlices) at = i;
    if (at >= 0) equalCount.setSelected (at); else equalCount.clearSelected();
    equalCustom.setText (juce::String (equalSlices), false);
    if (slice && sliceMethod.getSelected() == 2) detectSlices();
}

void EditorWindowA::typeEqualCount (const std::string& text)
{
    const int n = juce::String (text).getIntValue();
    if (n < 1 || n > 4096) { showRefusal ({ "\"" + text + "\" is not a number of slices (1 to 4096)" }); equalCustom.setText (juce::String (equalSlices), false); return; }
    setEqualCount (n, true);
}

void EditorWindowA::addSliceAt (std::int64_t f)
{
    if (snap.isOn() && model.pcm)
    {
        std::vector<const float*> ptr;
        for (const auto& c : model.pcm->channels) ptr.push_back (c.data());
        f = dsp::snapBackToZeroCrossing ({ ptr.data(), (int) ptr.size(), model.pcm->frames() }, f, 1024);
    }
    if (f <= model.regionStart || f >= model.regionEnd) { showRefusal ({ "a slice marker goes between Start and End" }); return; }
    if (const auto there = std::find (model.slices.begin(), model.slices.end(), f); there != model.slices.end()) { selectSlice ((int) (there - model.slices.begin())); return; }
    model.slices.insert (std::upper_bound (model.slices.begin(), model.slices.end(), f), f);
    emit ({ "slice-add", f });
    const auto at = std::find (model.slices.begin(), model.slices.end(), f);   // the engine's markers by now
    if (at != model.slices.end()) selectSlice ((int) (at - model.slices.begin()));
}

void EditorWindowA::removeSliceMarker (int i)
{
    if (i <= 0 || i >= (int) model.slices.size()) return;   // the first slice is the region start
    const auto f = model.slices[(std::size_t) i];
    model.slices.erase (model.slices.begin() + i);
    if (model.playingSlice >= (int) model.slices.size()) model.playingSlice = -1;
    emit ({ "slice-remove", f });
    selectSlice (std::min (i, (int) model.slices.size() - 1));
}

// ------------------------------------------------------------------------------------------ geometry
std::string EditorWindowA::undoText (bool withAction) const
{
    const auto& h = model.history;
    return "\xe2\x86\xb6 Undo" + (withAction && model.historyCurrent > 0 && model.historyCurrent < (int) h.size() ? " " + actionName (h[(std::size_t) model.historyCurrent].title) : std::string());
}
std::string EditorWindowA::redoText (bool withAction) const
{
    const auto& h = model.history;
    return "\xe2\x86\xb7 Redo" + (withAction && model.historyCurrent + 1 < (int) h.size() ? " " + actionName (h[(std::size_t) model.historyCurrent + 1].title) : std::string());
}

// The centre keeps 644 px (the slicer's 620 and its margins): below 1,360 px of window first the rack, then the left column gives way.
std::array<int, 2> EditorWindowA::sideWidths() const
{
    int l = leftW, r = rackW, over = l + r + 4 + 24 + 620 - getWidth();
    if (over > 0) { const int take = juce::jmin (over, r - 360); r -= juce::jmax (0, take); over -= juce::jmax (0, take); }
    if (over > 0) l -= juce::jmin (over, juce::jmax (0, l - 240));
    return { l, r };
}

float EditorWindowA::listHeight (const Geometry& g) const
{
    // the step list scrolls when the card is short: it keeps room for the versions block below it
    if (isCollapsed ("History")) return 0;
    const float versionsBlock = 8 + 1 + 7 + 20.1f + 4 + (isCollapsed ("Recipe versions") ? 0.f : (float) versions.preferredHeight()) + 12;
    const float avail = g.history.getHeight() - (12 + 22.1f + 8) - versionsBlock;
    return juce::jlimit (0.f, (float) history.preferredHeight(), std::floor (avail / 31) * 31 - 2);
}

std::function<int()> EditorWindowA::displayHeight = []
{
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    return d != nullptr ? d->userBounds.toNearestInt().getHeight() : 0;
};

int EditorWindowA::layoutHeight() const
{
    if (seenForTests > 0) return juce::jmin (getHeight(), seenForTests);
    const auto* top = getTopLevelComponent();
    if (top == nullptr || top->getPeer() == nullptr) return getHeight();
    const int display = displayHeight();
    if (display <= 0) return getHeight();
    constexpr int system = 32;                                   // the system's title bar, as EditorHost::scaleFor and BreakPanel::seenHeight
    const float k = juce::Desktop::getInstance().getGlobalScaleFactor() / top->getDesktopScaleFactor();      // the app's units to this window's
    const int room = (int) ((float) display * k) - system - top->getLocalPoint (this, juce::Point<int>()).y;
    const int least = dockedMinimumHeight + (drawTitleBar ? 36 : 0);
    return room >= least ? getHeight() : juce::jmin (getHeight(), juce::jmax (room, seenMinimumHeight));
}

EditorWindowA::Geometry EditorWindowA::geometry() const
{
    Geometry g;
    const auto sides = sideWidths();
    const float W = (float) getWidth(), H = (float) layoutHeight(), L = (float) sides[0], R = (float) sides[1];
    const bool low = laidOutLow();                               // D-77
    const float D = low ? kLowDock : (float) dockH, bar = low ? kLowToolbar : kToolbar;
    const float tH = drawTitleBar ? kTitle : 0.f;
    const float y0 = tH + bar;
    g.titleBar = { 0, 0, W, tH };
    g.toolbar = { 0, tH, W, bar };
    g.left = { 0, y0, L, H - y0 };
    const float centreW = W - L - R - 4;
    g.centre = { L + 2, y0, centreW, H - y0 - D - 2 };
    g.rack = { W - R, y0, R, H - y0 };
    g.dockTransport = { L + 2, H - D, 292, D };
    g.dockKeys = { L + 2 + 294, H - D, centreW - 294, D };
    // left column: the History card grows (flex 1); Save & Add keeps its height unless collapsed
    const float nvH = isCollapsed ("Save & Add") ? 12 + 22.1f + 12 : (float) SaveAndAddSection::neededHeight;
    g.newVariation = { 0, H - nvH, L, nvH };
    g.history = { 0, y0, L, H - nvH - 2 - y0 };
    g.versionsHeader = { 14, y0 + 12 + 22.1f + 8 + listHeight (g) + 8, L - 28, 1 + 7 + 20.1f };
    // centre column
    g.cx = g.centre.getX() + 12;
    g.cw = centreW - 24;
    const float bottom = g.centre.getBottom();
    const float ys = y0 + (sourceActions.open ? 38.f : 0.f);            // the original file: open, locate, reveal; where things are kept
    g.sourceLine = { g.centre.getX(), y0, centreW, ys - y0 };
    const float y1 = ys + (model.variations.empty() ? 0.f : 38.f);      // the line that names the edited versions
    g.variations = { g.cx, ys + 6, g.cw, y1 - ys - 6 };
    g.whead = { g.centre.getX(), y1, centreW, 48 };
    // in the lowest window with both lines above, the overview gives the waveform what it lacks
    const float lacks = juce::jlimit (0.f, 24.f, 60 - (bottom - 222 - (y1 + 146)));
    g.overview = { g.cx, y1 + 48, g.cw, 62 - lacks };
    g.ruler = { g.cx, y1 + 116 - lacks, g.cw, 30 };
    if (const float left = bottom - 222 - (y1 + 146); low && left + 24 < 60)      // one line above it, or both: the overview goes, then the ruler
    {
        g.overview = { g.cx, y1 + 48, g.cw, 0 };
        const float ruler = left + 68 < 60 ? 0.f : 30.f;
        g.ruler = { g.cx, y1 + 48, g.cw, ruler };
        g.main = { g.cx, y1 + 48 + ruler, g.cw, juce::jmax (60.f, bottom - 222 - (y1 + 48 + ruler)) };
    }
    else g.main = { g.cx, y1 + 146 - lacks, g.cw, juce::jmax (60.f, bottom - 222 - (y1 + 146 - lacks)) };
    g.strip = { g.centre.getX(), bottom - 222, centreW, 176 };
    g.zbar = { g.centre.getX(), bottom - 46, centreW, 46 };
    // the strip: the slicer keeps 620 px; the sample view takes up to 318 px of the rest, and below 180 px it is hidden
    g.insetW = juce::jlimit (0.f, 318.f, g.cw - 12 - 620);
    if (g.insetW < 180) g.insetW = 0;
    g.sx = g.cx + (g.insetW > 0 ? g.insetW + 12 : 0);
    g.sw = g.cx + g.cw - g.sx;
    g.rx = g.rack.getX() + 12;
    g.rw = R - 24;
    return g;
}

std::vector<EditorWindowA::RackItem> EditorWindowA::rackLayout (const Geometry& g) const
{
    std::vector<RackItem> items;
    float y = g.rack.getY() + 8 + 2 + 22.1f + 4 + kRackGap - rackScroll;   // padding 8; .h3 margin 2 0 4; gap 4
    auto add = [&] (RackItem::Kind k, int i, float h) { items.push_back ({ k, i, { g.rx, y, g.rw, h } }); y += h + kRackGap; };
    // PB: an open body follows its stage row (one in the Effects module makes the module taller)
    auto stageRow = [&] (const StageRow& st, int index)
    {
        add (RackItem::stage, index, kStageH);
        if (! paramsOpen.empty() && st.number == paramsOpen) add (RackItem::params, index, parametersHeight());
    };
    for (int i = 0; i < (int) model.stagesBefore.size(); ++i) stageRow (model.stagesBefore[(std::size_t) i], i);
    add (RackItem::pitch, 0, isCollapsed ("Pitch") ? kModHead : kModHead + 140.5f);
    add (RackItem::time, 0, isCollapsed ("Time stretch") ? kModHead : akaiOn() ? kModHead + 8 + 68 + 7 + kTimeControls + 8 : kModHead + 174.f);
    float fxBody = 8 + (float) model.effects.size() * 42 + (float) std::max<int> (0, (int) model.effects.size() - 1) * 5 + 8;
    if (openEffect() >= 0) fxBody += 5 + parametersHeight();
    add (RackItem::effects, 0, isCollapsed ("Effects") ? kModHead : kModHead + fxBody);
    for (int i = 0; i < (int) model.stagesAfter.size(); ++i) stageRow (model.stagesAfter[(std::size_t) i], 100 + i);
    return items;
}

void EditorWindowA::resized() { layoutChildren(); }

void EditorWindowA::layoutChildren()
{
    if (getWidth() <= 0) return;
    if (cover != nullptr) cover->setBounds (getLocalBounds());
    laidOutFor = layoutHeight();
    const bool low = laidOutLow();
    const auto g = geometry();
    const float buttonY = g.toolbar.getY() + (g.toolbar.getHeight() - 2 - 38) / 2;
    auto at = [] (juce::Component& c, float x, float y, float w, float h) { c.setBounds (juce::Rectangle<float> (x, y, w, h).getSmallestIntegerContainer()); };
    auto atR = [] (juce::Component& c, float x, float y, float w, float h) { c.setBounds ((int) std::lround (x), (int) std::lround (y), (int) std::lround (w), (int) std::lround (h)); };
    // toolbar: buttons right-aligned, 14 px apart, padding 16; .btn height 38
    // rows of buttons are laid out in exact (fractional) CSS widths; each edge is rounded on its own, so
    // widths do not add up rounding errors along the row
    auto edge = [] (juce::Component& c, float x0, float x1, float y, float h) { c.setBounds ((int) std::lround (x0), (int) std::lround (y), (int) std::lround (x1) - (int) std::lround (x0), (int) std::lround (h)); };
    // Undo and Redo name their step as long as the sample's own name has room beside the row; else the tooltip names it
    float apart = 14;
    auto nameRoom = [&]
    {
        float row = 16 + apart;
        for (auto* b : { &close, &placement, &exportButton, &render, &saveAs, &save, &redo, &undo }) if (b != &placement || placement.isVisible()) row += b->preferredWidthExact() + apart;
        if (editOrBreak.isVisible()) row += (float) editOrBreak.preferredWidth() + apart;
        return g.toolbar.getWidth() - row - 62 - 53;
    };
    undo.setText (undoText (true));
    redo.setText (redoText (true));
    for (auto* b : { &render, &save, &redo, &undo }) { b->setShortcutShown (true); b->setSignOnly (false); }
    const bool named = nameRoom() >= 190;
    if (! named) { undo.setText (undoText (false)); redo.setText (redoText (false)); }
    if (nameRoom() < 190) for (auto* b : { &render, &save, &redo, &undo }) b->setShortcutShown (false);   // then the shortcuts (they are in the tooltips and menus)
    // D-74: with "Edit | Break" in the row the smallest window has no room left for the sample's name: then Undo and Redo are their signs alone
    const bool signs = editOrBreak.isVisible() && nameRoom() < 100;
    for (auto* b : { &undo, &redo }) b->setSignOnly (signs);
    if (signs) apart = 8;
    if (undo.isAvailable()) undo.setTooltip (named ? juce::String() : juce::String::fromUTF8 (undoText (true).c_str()));
    if (redo.isAvailable()) redo.setTooltip (named ? juce::String() : juce::String::fromUTF8 (redoText (true).c_str()));
    float x = g.toolbar.getRight() - 16;
    for (auto* b : { &close, &placement, &exportButton, &render, &saveAs, &save, &redo, &undo })
    {
        if (b == &placement && ! placement.isVisible()) continue;
        const float w = b->preferredWidthExact();
        edge (*b, x - w, x, buttonY, 38);
        x -= w + apart;
    }
    if (editOrBreak.isVisible()) edge (editOrBreak, x - (float) editOrBreak.preferredWidth(), x, buttonY, 38);
    // left
    const bool histOpen = ! isCollapsed ("History"), versOpen = ! isCollapsed ("Recipe versions"), nvOpen = ! isCollapsed ("Save & Add");
    leftClip.setBounds (g.history.toNearestInt());
    const auto lo = leftClip.getPosition().toFloat();
    historyView.setVisible (histOpen);
    history.setSize ((int) (g.left.getWidth() - 28), history.preferredHeight());
    atR (historyView, 14 - lo.x, g.history.getY() + 12 + 22.1f + 8 - lo.y, g.left.getWidth() - 28, listHeight (g));
    {
        // keep the current step in view when the list scrolls
        const int rowTop = history.current() * 31, rowBottom = rowTop + 29, top = historyView.getViewPositionY(), h = historyView.getHeight();
        if (rowBottom > top + h) historyView.setViewPosition (0, rowBottom - h);
        else if (rowTop < top) historyView.setViewPosition (0, rowTop);
    }
    versions.setVisible (versOpen);
    atR (versions, 14 - lo.x, g.versionsHeader.getBottom() + 4 - lo.y, g.left.getWidth() - 28, (float) versions.preferredHeight());
    addSection.setVisible (nvOpen);
    addSection.setBounds (g.newVariation.toNearestInt());
    if (sourceActions.open)
    {
        float sx0 = g.cx;
        for (auto* b : { &openOriginal, &locateOriginal, &revealOriginal }) { const float w = b->preferredWidthExact(); edge (*b, sx0, sx0 + w, g.sourceLine.getY() + 5, 32); sx0 += w + 8; }
        edge (storage, g.cx + g.cw - storage.preferredWidthExact(), g.cx + g.cw, g.sourceLine.getY() + 5, 32);
    }
    // centre: .whead items 10 px apart from the left; the region text is painted at the right
    atR (viewTabs, g.cx, g.whead.getY() + 7, (float) viewTabs.preferredWidth(), 34);
    atR (lanes, (float) viewTabs.getRight() + 10, g.whead.getY() + 7, (float) lanes.preferredWidth(), 34);
    atR (snap, (float) lanes.getRight() + 10, g.whead.getY() + 14, (float) snap.preferredWidth(), 20);
    overview.setVisible (g.overview.getHeight() > 0);
    at (overview, g.overview.getX(), g.overview.getY(), g.overview.getWidth(), g.overview.getHeight());
    atR (wave, g.main.getX(), g.main.getY(), g.main.getWidth(), g.main.getHeight());
    const float sy = g.strip.getY() + 10, sx = g.sx, sw = g.sw;
    inset.setVisible (g.insetW > 0);
    atR (inset, g.cx, sy + 24.1f, g.insetW, 111.7f);
    atR (sliceMethod, sx + measureText (sliceCount (model.slices.size()), 17, Weight::bold) + 10, sy, (float) sliceMethod.preferredWidth(), 34);
    layoutSlicer (sx, sy, sw);
    float bx = sx;
    for (auto* b : { &playSlice, &addSlice, &removeSlice })
    {
        edge (*b, bx, bx + b->preferredWidthExact(), sy + 116, 32);
        bx += b->preferredWidthExact() + 8;
    }
    edge (slicesToVirtual, sx + sw - slicesToVirtual.preferredWidthExact(), sx + sw, sy + 116, 32);
    // zoom bar: buttons 8 px apart, "Zoom" between the scroll and zoom buttons
    {
        float zx = g.cx;
        const float zy = g.zbar.getY() + 1 + 6.5f;
        for (auto* b : { &scrollBack, &scrollFwd })
        {
            edge (*b, zx, zx + b->preferredWidthExact(), zy, 32);
            zx += b->preferredWidthExact() + 8;
        }
        zoomTextX = zx;
        zx += measureText ("Zoom", 15, Weight::regular) + 8;
        for (auto* b : { &zoomOut, &zoomFit, &zoomIn, &zoomSelection, &zoomSamples })
        {
            edge (*b, zx, zx + b->preferredWidthExact(), zy, 32);
            zx += b->preferredWidthExact() + 8;
        }
        zoomInfoX = zx;
    }
    // rack
    rackClip.setBounds (g.rack.toNearestInt());
    {
        // the rack scrolls (wheel) when its stages do not fit
        const float saved = rackScroll;
        rackScroll = 0;
        const auto all = rackLayout (g);
        rackScroll = juce::jlimit (0.f, juce::jmax (0.f, all.back().bounds.getBottom() + 8 - g.rack.getBottom()), saved);
    }
    const auto ro = rackClip.getPosition().toFloat();
    auto atRack = [&] (juce::Component& c, float x, float y, float w, float h) { atR (c, x - ro.x, y - ro.y, w, h); };
    timeControls.setVisible (false);
    pitchHead.setVisible (false); timeHead.setVisible (false); effectsHead.setVisible (false); pitchMode.setVisible (false); transients.setVisible (false);
    pitchHead.setCollapsed (isCollapsed ("Pitch")); timeHead.setCollapsed (isCollapsed ("Time stretch")); effectsHead.setCollapsed (isCollapsed ("Effects"));
    for (const auto& it : rackLayout (g))
    {
        const auto r = it.bounds;
        if (it.kind == RackItem::pitch)
        {
            pitchHead.setVisible (true);
            atRack (pitchHead, r.getX(), r.getY(), r.getWidth(), kModHead);
            pitchMode.setVisible (! isCollapsed ("Pitch"));
            atRack (pitchMode, r.getX() + 10, r.getY() + kModHead + 8 + 55.5f + 7, r.getWidth() - 20, 34);
        }
        if (it.kind == RackItem::time)
        {
            timeHead.setVisible (true);
            atRack (timeHead, r.getX(), r.getY(), r.getWidth(), kModHead);
            transients.setVisible (! isCollapsed ("Time stretch") && ! akaiOn());      // the transparent stretch's alone
            if (akaiOn() && ! isCollapsed ("Time stretch"))
            {
                timeControls.setVisible (true);
                atRack (timeControls, r.getX() + 10, r.getY() + kModHead + 8 + 68 + 7, r.getWidth() - 20, kTimeControls);
                buildTime();
            }
            const float tw = (float) transients.preferredWidth();
            atRack (transients, r.getRight() - 10 - tw, r.getY() + kModHead + 8 + 68 + 7 + 7, tw, 20);
        }
        if (it.kind == RackItem::effects)
        {
            effectsHead.setVisible (true);
            atRack (effectsHead, r.getX(), r.getY(), r.getWidth(), kModHead);
        }
    }
    {
        // PB: the open body, with its cells for its width
        const auto pb = parameterBounds();
        paramBody.setVisible (! pb.isEmpty());
        if (! pb.isEmpty())
        {
            atRack (paramBody, pb.getX(), pb.getY(), pb.getWidth(), pb.getHeight());
            buildParameters();
        }
    }
    // dock: transport (A/B, buttons, position) and keyboard (top row, info, keys)
    const auto t = g.dockTransport, k = g.dockKeys;
    atR (ab, t.getX() + 14, t.getY() + 12, t.getWidth() - 28, 38);
    atR (transport, t.getX() + 14, t.getY() + 59, t.getWidth() - 28, 80);
    const float kx = k.getX() + 14, kw = k.getWidth() - 28;
    // in a narrow dock the "Keys play" label goes first, then the MIDI line, so the two controls never meet
    showKeysLabel = measureText ("Keys play", 15, Weight::regular) + 12 + keysPlay.preferredWidth() + 12 + noteNames.preferredWidth() <= kw;
    atR (keysPlay, kx + (showKeysLabel ? measureText ("Keys play", 15, Weight::regular) + 12 : 0.f), k.getY() + 8, (float) keysPlay.preferredWidth(), 34);
    atR (noteNames, kx + kw - noteNames.preferredWidth(), k.getY() + 8, (float) noteNames.preferredWidth(), 34);
    atR (midi, (float) keysPlay.getRight() + 12, k.getY() + 9 + 6, midi.preferredWidth() + 1, 20);
    midi.setVisible (midi.getRight() <= noteNames.getX() - 12);   // hidden, not overlapped, when the dock is narrow
    const float foot = low ? 41 : 47;
    atR (keyboard, kx, k.getY() + 58, kw, k.getHeight() - 58 - 8 - foot);      // the keys from 82 px, and 8 px above the Output line, as drawn
    keyboard.setKeysTop (24);
    // D-75, 3 and 4: the two lines, 11 px above the lower edge (5 in the low layout)
    atR (peakView, t.getX() + 14, t.getBottom() - foot, t.getWidth() - 28, LoudLineView::height);
    atR (outputView, kx, k.getBottom() - foot, std::min (kw, 340.f), LoudLineView::height);
    loud.setBounds (getLocalBounds());
}

// The slicer's own setting beside the method: Transients has the sensitivity, Equal the number of slices, the beat grid none.
void EditorWindowA::layoutSlicer (float sx, float sy, float sw)
{
    auto place = [] (juce::Component& c, float x, float y, float w, float h) { c.setBounds ((int) std::lround (x), (int) std::lround (y), (int) std::lround (w), (int) std::lround (h)); };
    const int method = sliceMethod.getSelected();
    sensitivity.setVisible (method == 0);
    equalCount.setVisible (method == 2);
    equalCustom.setVisible (method == 2);
    const float sensX = (float) sliceMethod.getRight() + 10 + measureText ("Sensitivity", 15, Weight::regular) + 10;
    const bool same = sensitivityChangesNothing();   // that note always stays; the slider gives it the room
    float right = sx + sw - measureText (same ? sameNote : "lengths in ms", 14, Weight::regular) - 10 - measureText (std::to_string (model.sensitivity), 15, Weight::bold) - 10;
    showLengthsNote = same || right - sensX >= 60;   // the note goes first when the slicer is narrow
    if (! showLengthsNote) right = sx + sw - measureText (std::to_string (model.sensitivity), 15, Weight::bold) - 10;
    place (sensitivity, sensX - 12, sy + 5, juce::jmax (40.f, right - sensX) + 24, 24);
    if (method == 0) return;
    const float x = (float) sliceMethod.getRight() + 10;
    place (equalCount, x, sy, (float) equalCount.preferredWidth(), 34);
    equalLabelX = (float) equalCount.getRight() + 10;
    float fieldX = equalLabelX + measureText ("Custom", 15, Weight::regular) + 8;
    showCustomLabel = fieldX + 56 <= sx + sw;   // the word goes, not the field, when the slicer is narrow (the field's tooltip says it)
    if (! showCustomLabel) fieldX = equalLabelX;
    place (equalCustom, fieldX, sy + 3, 56, 28);
    showLengthsNote = sx + sw - measureText ("lengths in ms", 14, Weight::regular) - 10 >= (method == 2 ? fieldX + 56 : x + 220);
}

juce::Rectangle<float> EditorWindowA::cellBounds (int i) const
{
    const int first = cellPage();
    if (i < first || i >= first + 16) return {};
    i -= first;
    const auto g = geometry();
    const float sx = g.sx, sw = g.sw, cw = (sw - 7 * 4) / 8;
    const float y = g.strip.getY() + 10 + 34 + 8 + (float) (i / 8) * 35;
    return { sx + (float) (i % 8) * (cw + 4), y, cw, 31 };
}

juce::Rectangle<float> EditorWindowA::stageBounds (const std::string& number) const
{
    for (const auto& it : rackLayout (geometry()))
    {
        if (it.kind != RackItem::stage) continue;
        const auto& s = it.index >= 100 ? model.stagesAfter[(std::size_t) it.index - 100] : model.stagesBefore[(std::size_t) it.index];
        if (s.number == number) return it.bounds;
    }
    return {};
}

juce::Rectangle<float> EditorWindowA::modeBounds (int mode) const
{
    for (const auto& it : rackLayout (geometry()))
        if (it.kind == RackItem::time && ! isCollapsed ("Time stretch"))
        {
            const float cw = (it.bounds.getWidth() - 20 - 8) / 3;
            return { it.bounds.getX() + 10 + (float) (mode % 3) * (cw + 4), it.bounds.getY() + kModHead + 8 + (float) (mode / 3) * 36, cw, 32 };
        }
    return {};
}

juce::Rectangle<float> EditorWindowA::effectBounds (int i) const
{
    for (const auto& it : rackLayout (geometry()))
        if (it.kind == RackItem::effects && ! isCollapsed ("Effects"))
        {
            const int open = openEffect();
            const float below = open >= 0 && i > open ? 5 + parametersHeight() : 0.f;   // PB: the open body sits under its effect
            return { it.bounds.getX() + 10, it.bounds.getY() + kModHead + 8 + (float) i * 47 + below, it.bounds.getWidth() - 20, 42 };
        }
    return {};
}

juce::Rectangle<float> EditorWindowA::pitchBoxBounds (int which) const
{
    for (const auto& it : rackLayout (geometry()))
        if (it.kind == RackItem::pitch && ! isCollapsed ("Pitch"))
        {
            const float bw = (it.bounds.getWidth() - 20 - 8) / 2;
            return { it.bounds.getX() + 10 + (float) which * (bw + 8), it.bounds.getY() + kModHead + 8, bw, 55.5f };
        }
    return {};
}

juce::Rectangle<float> EditorWindowA::headerBounds (const std::string& section) const
{
    const auto g = geometry();
    if (section == "History") return { 14, g.history.getY() + 12, g.left.getWidth() - 28, 22.1f };
    if (section == "Recipe versions") return g.versionsHeader;
    if (section == "Save & Add") return { 14, g.newVariation.getY() + 12, g.left.getWidth() - 28, 22.1f };
    return {};
}

bool EditorWindowA::isCollapsed (const std::string& s) const { return std::find (collapsed.begin(), collapsed.end(), s) != collapsed.end(); }

void EditorWindowA::setCollapsed (const std::string& s, bool c)
{
    collapsed.erase (std::remove (collapsed.begin(), collapsed.end(), s), collapsed.end());
    if (c) collapsed.push_back (s);
    layoutChildren();
    repaint();
}

void EditorWindowA::setPanelSizes (int l, int r, int d)
{
    leftW = juce::jlimit (240, 420, l);
    rackW = juce::jlimit (360, 560, r);
    dockH = juce::jlimit (minimumDock, 300, d);
    // the centre keeps room for the slicer (620 px) and its 12 px margins
    const int over = leftW + rackW + 4 + 24 + 620 - getWidth();
    if (getWidth() > 0 && over > 0)
    {
        if (dragging == Divider::rack) rackW = juce::jmax (360, rackW - over);
        else leftW = juce::jmax (240, leftW - over);
    }
    layoutChildren();
    repaint();
}

UiButton* EditorWindowA::button (const std::string& t)
{
    for (auto* b : { &undo, &redo, &save, &saveAs, &render, &exportButton, &close, &placement, &openOriginal, &locateOriginal, &revealOriginal, &storage, &addSection.saveButton(), &addSection.showButton(), &addSection.undoButton(), &addSection.clearButton(), &playSlice, &addSlice, &removeSlice, &slicesToVirtual,
                     &scrollBack, &scrollFwd, &zoomOut, &zoomFit, &zoomIn, &zoomSelection, &zoomSamples })
        if (b->getText().rfind (t, 0) == 0 || b->getText().find (t) != std::string::npos) return b;
    return nullptr;
}

SegmentedControl* EditorWindowA::segmented (const std::string& first)
{
    const std::pair<SegmentedControl*, const char*> all[] = { { &viewTabs, "Waveform" }, { &lanes, "Stereo" }, { &sliceMethod, "Transients" }, { &pitchMode, "Repitch" },
                                                              { &ab, "A \xc2\xb7 Processed" }, { &keysPlay, "Sample" }, { &noteNames, "C3 = 60" } };
    for (auto [s, n] : all) if (first == n) return s;
    return nullptr;
}

Toggle* EditorWindowA::toggle (const std::string& label)
{
    if (label == "Snap to zero crossings") return &snap;
    if (label == "Transients") return &transients;
    return nullptr;
}

std::vector<std::pair<std::string, std::string>> EditorWindowA::unavailable() const
{
    std::vector<std::pair<std::string, std::string>> out;
    auto addButton = [&] (const UiButton& b) { if (! b.isAvailable()) out.push_back ({ "button: " + b.getText(), b.unavailableReason() }); };
    for (auto* b : { &undo, &redo, &save, &saveAs, &render, &exportButton, &close, &addSection.saveButton(), &playSlice, &addSlice, &removeSlice, &slicesToVirtual })
        addButton (*b);
    auto addSeg = [&] (const SegmentedControl& s, const std::vector<std::string>& names, const std::string& where)
    {
        for (int i = 0; i < (int) names.size(); ++i)
            if (! s.isAvailable (i)) out.push_back ({ where + ": " + names[(std::size_t) i], s.reasonFor (i) });
    };
    addSeg (viewTabs, { "Waveform", "Spectrogram" }, "view");
    addSeg (pitchMode, { "Repitch", "Keep length", "Keep formants" }, "5a Pitch mode");
    addSeg (ab, { "A \xc2\xb7 Processed", "B \xc2\xb7 Original" }, "audition");
    if (! timeHead.unavailableReason().empty()) out.push_back ({ "5b Time stretch (stage)", timeHead.unavailableReason() });
    for (int i : { 0, 1, 2, 4 }) out.push_back ({ std::string ("5b Time stretch mode: ") + timeModes[i], i < 3 ? kStretch : kTimeRepitch });
    if (model.timeMode == 3 && model.timeRefused) out.push_back ({ "5b Time stretch mode: akaizer", kAkaizer });
    if (! akaiOn()) out.push_back ({ "5b Tempo (from, to)", kTempoOff });
    if (! transients.isAvailable()) out.push_back ({ "5b Transients", kStretch });
    for (const auto& e : model.effects) if (! e.unavailable.empty()) out.push_back ({ "6 Effects: " + e.name, e.unavailable });
    for (const auto* v : { &model.stagesBefore, &model.stagesAfter })
        for (const auto& s : *v) if (! s.unavailable.empty()) out.push_back ({ "stage " + s.number + " " + s.name, s.unavailable });
    if (! tile.isAvailable()) out.push_back ({ "WAV drag tile", renderRefusal() });
    return out;
}

// ------------------------------------------------------------------------------------------ painting
void EditorWindowA::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto geo = geometry();
    g.fillAll (C.base);
    paintTitleAndToolbar (g, geo);
    paintLeft (g, geo);
    paintCentre (g, geo);
    paintVariations (g, geo);
    paintRack (g, geo);
    paintDock (g, geo);
}

void EditorWindowA::paintTitleAndToolbar (juce::Graphics& g, const Geometry& geo)
{
    const auto& C = Theme::colours();
    // .titlebar: #202329, a 1 px #15171B line below; traffic lights 13 px, 8 apart, at 14, 11
    g.setColour (juce::Colour (0xFF202329));
    g.fillRect (geo.titleBar);
    g.setColour (juce::Colour (0xFF15171B));
    g.fillRect (geo.titleBar.withTop (geo.titleBar.getBottom() - 1));
    const juce::Colour lights[] = { juce::Colour (0xFFFF5F57), juce::Colour (0xFFFEBC2E), juce::Colour (0xFF28C840) };
    if (drawTitleBar)
    {
    for (int i = 0; i < 3; ++i) { g.setColour (lights[i]); g.fillEllipse (14.f + i * 21.f, 11.f, 13.f, 13.f); }
    }
    if (drawTitleBar)
    {
        const std::string t = "Sample Editor \xe2\x80\x94 **" + model.sampleName + "** " + model.titleDetail;
        const float w = richWidth (t, 15, Weight::semibold, Weight::bold);
        rich (g, t, geo.titleBar.getCentreX() - w / 2, baselineIn (0, kTitle - 1, 15), 15, Weight::semibold, C.ink2, Weight::bold, C.ink);
    }
    // .tb: panel, 2 px base line below; padding 0 16, gap 14
    g.setColour (C.panel);
    g.fillRect (geo.toolbar.withHeight (geo.toolbar.getHeight() - 2));
    const float cy = geo.toolbar.getY() + (geo.toolbar.getHeight() - 2) / 2;
    markIcon (g, { 16, cy - 10, 32, 20 }, C.sel);
    float x = 16 + 32 + 14;
    const float nameH = lineHeight (20), ofH = lineHeight (15), top = cy - (nameH + ofH) / 2;
    // .ident (flex 0 1 auto, min-width 0) shrinks with an ellipsis before anything else; below 100 px the
    // lock chip keeps only its icon (its words are the tooltip-free text of the chip, shown in full when there is room)
    const std::string what = model.newEdit ? "New edit of " : "Virtual sample of ";
    const std::string of = what + "**" + model.sourceFile + "**";
    const float identNatural = std::max (measureText (model.sampleName, 20, Weight::bold), richWidth (of, 15, Weight::regular, Weight::bold));
    float lw = 11 + 17 + 7 + measureText (model.lockText, 15, Weight::semibold) + 11;
    const float room = (float) (editOrBreak.isVisible() ? editOrBreak.getX() : undo.getX()) - 14 - x;
    float identW = std::min (identNatural, room - 14 - lw - 14);
    const bool chipText = identW >= 100 || identW >= identNatural;
    if (! chipText) { lw = 11 + 17 + 11; identW = std::min (identNatural, room - 14 - lw - 14); }
    {
        juce::Graphics::ScopedSaveState clipIdent (g);
        g.reduceClipRegion (juce::Rectangle<float> (x, geo.toolbar.getY(), juce::jmax (0.f, identW), geo.toolbar.getHeight()).toNearestInt());
        g.setColour (C.ink);
        g.setFont (Theme::font (20, Weight::bold));
        g.drawText (juce::String::fromUTF8 (model.sampleName.c_str()), juce::Rectangle<float> (x, top, identW, nameH), juce::Justification::centredLeft, true);
        if (identW >= identNatural) rich (g, of, x, baselineIn (top + nameH, ofH, 15), 15, Weight::regular, C.ink2, Weight::bold, C.ink);
        else
        {
            g.setColour (C.ink2);
            g.setFont (Theme::font (15));
            g.drawText (juce::String::fromUTF8 ((what + model.sourceFile).c_str()), juce::Rectangle<float> (x, top + nameH, identW, ofH), juce::Justification::centredLeft, true);
        }
    }
    x += juce::jmax (0.f, identW) + 14;
    // .lockchip: 30 px, radius 15, padding 0 11, gap 7, the lock icon 17 px, 15 px semibold
    juce::Rectangle<float> chip (x, cy - 15, lw, 30);
    chipBounds = chip;
    g.setColour (C.chipCategoryBg);
    g.fillRoundedRectangle (chip, 15.f);
    lockIcon (g, { x + 11, cy - 8.5f, 17, 17 }, C.chipCategoryInk);
    if (chipText) drawText (g, model.lockText, { x + 35, cy - 15, lw - 35, 30 }, 15, Weight::semibold, C.chipCategoryInk);
}

void EditorWindowA::paintLeft (juce::Graphics& g, const Geometry& geo)
{
    const auto& C = Theme::colours();
    auto h3 = [&] (float top, float left, float right, const std::string& title, const std::string& r, bool isCollapsedNow, float px = 17)
    {
        const float base = baselineIn (top, 22.1f, 17);
        float x = left;
        if (isCollapsedNow)   // not in the mockup (nothing is collapsed there): a chevron marks a collapsed section
        {
            juce::Path chev;
            chev.startNewSubPath (x + 1, base - 11); chev.lineTo (x + 6, base - 6); chev.lineTo (x + 1, base - 1);
            g.setColour (C.ink2);
            g.strokePath (chev, juce::PathStrokeType (2.f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            x += 13;
        }
        baseText (g, title, x, base, px, Weight::bold, C.ink);
        if (! r.empty()) baseText (g, r, right - measureText (r, 14, Weight::medium), base, 14, Weight::medium, C.ink2);
    };
    // History card (with the saved recipe versions)
    g.setColour (C.panel);
    g.fillRect (geo.history);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (geo.history.toNearestInt());
        h3 (geo.history.getY() + 12, 14, geo.history.getRight() - 14, "History", "one step per action", isCollapsed ("History"));
        const auto vh = geo.versionsHeader;
        g.setColour (C.line);
        g.fillRect (vh.getX(), vh.getY(), vh.getWidth(), 1.f);
        const float base = baselineIn (vh.getY() + 8, 20.1f, 15.5f);
        float x = vh.getX();
        if (isCollapsed ("Recipe versions"))
        {
            juce::Path chev;
            chev.startNewSubPath (x + 1, base - 10); chev.lineTo (x + 6, base - 5); chev.lineTo (x + 1, base);
            g.setColour (C.ink2);
            g.strokePath (chev, juce::PathStrokeType (2.f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            x += 13;
        }
        baseText (g, "Recipe versions", x, base, 15.5f, Weight::bold, C.ink);
        const std::string r = "saved with \xe2\x8c\x98S";
        if (const float at = vh.getRight() - measureText (r, 14, Weight::medium); at >= x + measureText ("Recipe versions", 15.5f, Weight::bold) + 8)   // not over the title in a narrow column
            baseText (g, r, at, base, 14, Weight::medium, C.ink2);
    }
    // Save & Add: the title here (it collapses the section), the rest is the section's own
    const auto nv = geo.newVariation;
    g.setColour (C.panel);
    g.fillRect (nv);
    h3 (nv.getY() + 12, 14, nv.getRight() - 14, "Save & Add", "", isCollapsed ("Save & Add"));
}

// "This file has 2 edited versions: A, B": each name opens that version. Names that do not fit are behind "and N more".
EditorWindowA::VariationLine EditorWindowA::variationLine (const Geometry& geo) const
{
    VariationLine l;
    const auto n = model.variations.size();
    if (n == 0) return l;
    l.head = "This file has " + std::to_string (n) + (n == 1 ? " edited version:" : " edited versions:");
    const auto r = geo.variations;
    float x = r.getX() + 11 + measureText (l.head, 15, Weight::regular) + 8;
    const float moreW = measureText ("and " + std::to_string (n) + " more", 15, Weight::semibold), right = r.getRight() - 11;
    for (std::size_t i = 0; i < n; ++i)
    {
        const float w = measureText (model.variations[i].name, 15, Weight::semibold), limit = i + 1 < n ? right - moreW - 14 : right;
        const float fits = i == 0 ? juce::jmin (w, limit - x) : w;                  // one long name is cut, not left out
        if (x + fits > limit) break;
        l.names.push_back ({ x, r.getY(), fits, r.getHeight() });
        x += fits + 14;
    }
    if (l.names.size() < n) l.more = { x, r.getY(), moreW, r.getHeight() };
    return l;
}

juce::Rectangle<float> EditorWindowA::variationBounds (int i) const
{
    const auto l = variationLine (geometry());
    return i >= 0 && i < (int) l.names.size() ? l.names[(std::size_t) i] : juce::Rectangle<float>();
}

void EditorWindowA::paintVariations (juce::Graphics& g, const Geometry& geo)
{
    if (! geo.sourceLine.isEmpty()) { g.setColour (Theme::colours().panel); g.fillRect (geo.sourceLine); }
    if (model.variations.empty()) return;
    const auto& C = Theme::colours();
    g.setColour (C.panel);
    g.fillRect (geo.centre.withTop (geo.variations.getY() - 6).withBottom (geo.whead.getY()));
    const auto l = variationLine (geo);
    g.setColour (juce::Colour (0xFF2F2A47));
    g.fillRoundedRectangle (geo.variations, 7.f);
    g.setColour (C.violet.withAlpha (0.6f));
    g.drawRoundedRectangle (geo.variations.reduced (0.5f), 7.f, 1.f);
    drawText (g, l.head, geo.variations.withTrimmedLeft (11), 15, Weight::regular, C.ink);
    auto link = [&] (const std::string& t, juce::Rectangle<float> r)
    {
        g.setColour (C.ink);
        g.setFont (Theme::font (15, Weight::semibold));
        g.drawText (juce::String::fromUTF8 (t.c_str()), r, juce::Justification::centredLeft, true);
        g.fillRect (r.getX(), r.getCentreY() + 9, r.getWidth(), 1.f);
    };
    for (std::size_t i = 0; i < l.names.size(); ++i) link (model.variations[i].name, l.names[i]);
    if (! l.more.isEmpty()) link ("and " + std::to_string (model.variations.size() - l.names.size()) + " more", l.more);
}

void EditorWindowA::showAllVariations()
{
    juce::PopupMenu m;
    for (std::size_t i = 0; i < model.variations.size(); ++i) m.addItem ((int) i + 1, juce::String::fromUTF8 (model.variations[i].name.c_str()));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (variationLine (geometry()).more.toNearestInt())),
                     [safe = juce::Component::SafePointer<EditorWindowA> (this), all = model.variations] (int r)
                     { if (safe != nullptr && r > 0 && safe->onOpenVariation) safe->onOpenVariation (all[(std::size_t) r - 1].id); });
}

void EditorWindowA::paintCentre (juce::Graphics& g, const Geometry& geo)
{
    const auto& C = Theme::colours();
    g.setColour (C.panel);
    g.fillRect (geo.centre);
    const int rate = model.pcm ? model.pcm->sampleRate : 44100;
    auto sec = [&] (std::int64_t f) { return fixed ((double) f / rate, 3) + " s"; };
    auto ms = [&] (std::int64_t f) { return std::to_string ((long long) std::llround ((double) f / rate * 1000)) + " ms"; };
    // .whead .r: the region, right-aligned
    {
        // .r (margin-left auto, nowrap): shortened when the head row is narrow, never drawn over the toggle
        const std::string tail = "**" + fmtInt (model.regionEnd - model.regionStart) + "** frames \xc2\xb7 **" + sec (model.regionEnd - model.regionStart) + "**";
        const float room = geo.cx + geo.cw - ((float) snap.getRight() + 10);
        for (const auto& t : { "Region **" + regionBars (model.regionStart, model.regionEnd) + "** \xc2\xb7 " + tail, tail })
        {
            const float w = richWidth (t, 15, Weight::regular, Weight::bold);
            if (w > room) continue;
            rich (g, t, geo.cx + geo.cw - w, baselineIn (geo.whead.getY(), 48, 15), 15, Weight::regular, C.ink2, Weight::bold, C.ink);
            break;
        }
    }
    // .ruler: bars and beats at the source tempo; a bar line in #6A7382 with the bar number (15 px bold) and its
    // time (13.5 px, ink3); beats as "2.2" (14 px, ink2); a 1 px line below
    {
        const auto r = geo.ruler;
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (r.toNearestInt());
        g.setColour (C.line);
        g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1.f);
        if (model.sourceBpm > 0 && model.pcm)
        {
            const double from = wave.viewStart(), to = wave.viewEnd(), beat = 60.0 / model.sourceBpm * rate;
            // beat labels need 40 px between beats; a bar's time needs room before the next label
            const float beatPx = (float) (beat / (to - from)) * r.getWidth();
            const bool beatLabels = beatPx >= 40;
            const float room = beatLabels ? beatPx : 4 * beatPx;   // to the next label
            for (auto b = (std::int64_t) std::ceil (from / beat); (double) b * beat < to; ++b)
            {
                const double f = (double) b * beat;
                const auto bar = b / 4 + 1, bt = b % 4 + 1;
                if (bt != 1 && ! beatLabels) continue;
                const float x = r.getX() + (float) ((f - from) / (to - from)) * r.getWidth();
                g.setColour (bt == 1 ? C.rulerBar : C.line);
                g.fillRect (std::floor (x), r.getY(), 1.f, r.getHeight() - 1);
                if (bt == 1)
                {
                    // measured in the mockup at 2x: bar and beat labels share one baseline, 5 px + the 14 px ascent
                    const float base = r.getY() + 5 + Theme::font (14).getAscent();
                    const float x2 = std::floor (x) + 6 + baseText (g, std::to_string (bar), std::floor (x) + 6, base, 15, Weight::bold, C.ink) + 6;
                    const double t = f / rate;
                    const int mm = (int) std::floor (t / 60);
                    const double ss = t - mm * 60;
                    const std::string time = std::to_string (mm) + ":" + (ss < 10 ? "0" : "") + fixed (ss, 3);
                    if (x2 + measureText (time, 13.5f, Weight::medium) + 4 <= std::floor (x) + room)   // never into the next label
                        baseText (g, time, x2, base, 13.5f, Weight::medium, C.ink3);
                }
                else baseText (g, std::to_string (bar) + "." + std::to_string (bt), std::floor (x) + 6, r.getY() + 5 + Theme::font (14).getAscent(), 14, Weight::regular, C.ink2);
            }
        }
    }
    // strip: the sample view (left) and the slicer
    const float sy = geo.strip.getY() + 10, sx = geo.sx, sw = geo.sw;
    const int sel = model.selectedSlice;
    const bool hasSel = sel >= 0 && sel < (int) model.slices.size();
    if (geo.insetW > 0)
    {
        juce::Graphics::ScopedSaveState clipInset (g);
        g.reduceClipRegion (juce::Rectangle<float> (geo.cx, sy, geo.insetW, 160).toNearestInt());
        const float base = baselineIn (sy, 20.1f, 15.5f);
        const float x = geo.cx + baseText (g, "Sample view", geo.cx, base, 15.5f, Weight::bold, C.ink) + 8;
        if (hasSel) baseText (g, "slice " + std::to_string (sel + 1) + " start \xc2\xb7 from PCM", x, base, 14, Weight::regular, C.ink2);
        if (hasSel && model.pcm)
        {
            std::vector<const float*> ptr;
            for (const auto& c : model.pcm->channels) ptr.push_back (c.data());
            const auto f = model.slices[(std::size_t) sel];
            const bool zc = dsp::isZeroCrossing ({ ptr.data(), (int) ptr.size(), model.pcm->frames() }, f, dsp::Slope::any);
            const std::string t = zc ? "Snapped to zero crossing at **frame " + fmtInt (f) + "**" : "Slice start at **frame " + fmtInt (f) + "** (not a zero crossing)";
            rich (g, t, geo.cx, baselineIn (sy + 139.8f, 18.2f, 14), 14, Weight::regular, C.ink2, Weight::bold, C.sel);
        }
    }
    {
        const float base = baselineIn (sy, 34, 17);
        baseText (g, sliceCount (model.slices.size()), sx, base, 17, Weight::bold, C.ink);
        const float x = (float) sliceMethod.getRight() + 10;
        const int method = sliceMethod.getSelected();
        if (method == 0)
        {
            baseText (g, "Sensitivity", x, baselineIn (sy, 34, 15), 15, Weight::regular, C.ink2);
            baseText (g, std::to_string (model.sensitivity), (float) sensitivity.getRight() - 12 + 10, baselineIn (sy, 34, 15), 15, Weight::bold, C.ink);
        }
        else if (method == 1) baseText (g, model.sourceBpm > 0 ? "Eighth notes at " + fixed (model.sourceBpm, 1) + " BPM" : std::string ("Needs the sample's tempo"), x, baselineIn (sy, 34, 15), 15, Weight::regular, C.ink2);
        else if (showCustomLabel) baseText (g, "Custom", equalLabelX, baselineIn (sy, 34, 15), 15, Weight::regular, C.ink2);
        const std::string l = sensitivityChangesNothing() ? sameNote : "lengths in ms";
        if (showLengthsNote) baseText (g, l, sx + sw - measureText (l, 14, Weight::regular), baselineIn (sy, 34, 15), 14, Weight::regular, C.ink2);
    }
    for (int i = cellPage(); i < (int) model.slices.size() && i < cellPage() + 16; ++i)
    {
        // .cells span: raised, radius 6, padding 0 7; the number (14.5 px bold) on rgba(0,0,0,.3), the length right
        const auto r = cellBounds (i);
        const bool on = i == sel, playing = i == model.playingSlice;
        g.setColour (on ? C.sel : C.raised);
        g.fillRoundedRectangle (r, 6.f);
        if (playing) { g.setColour (C.amber); g.drawRoundedRectangle (r.reduced (1.f), 5.f, 2.f); }
        const std::string n = std::to_string (i + 1);
        const float bw = std::max (24.f, measureText (n, 14.5f, Weight::bold) + 8), bh = lineHeight (14.5f) + 2;
        juce::Rectangle<float> b (r.getX() + 7, r.getCentreY() - bh / 2, bw, bh);
        g.setColour (juce::Colours::black.withAlpha (on ? 0.16f : 0.3f));
        g.fillRoundedRectangle (b, 4.f);
        drawText (g, n, b, 14.5f, Weight::bold, on ? C.selInk : C.ink, juce::Justification::centred);
        const auto end = i + 1 < (int) model.slices.size() ? model.slices[(std::size_t) i + 1] : model.regionEnd;
        const std::string len = std::to_string ((long long) std::llround ((double) (end - model.slices[(std::size_t) i]) / rate * 1000));
        drawText (g, len, r.reduced (7, 0), 14.5f, on ? Weight::bold : Weight::regular, on ? C.selInk : C.ink2, juce::Justification::centredRight);
    }
    // .zbar: a 1 px line above; "Zoom", frames per pixel, the selection at the right
    {
        const auto z = geo.zbar;
        g.setColour (C.line);
        g.fillRect (z.getX(), z.getY(), z.getWidth(), 1.f);
        const float base = baselineIn (z.getY() + 1, 45, 15);
        baseText (g, "Zoom", zoomTextX, base, 15, Weight::regular, C.ink2);
        // the frames per pixel and the selection; when they do not both fit, frames per pixel goes first
        const long long fpp = std::llround ((wave.viewEnd() - wave.viewStart()) / juce::jmax (1, wave.getWidth()));
        const std::string f = "\xc2\xb7 **" + fmtInt (fpp) + "** frames per pixel";
        std::string t;
        if (hasSel)
        {
            const auto a = model.slices[(std::size_t) sel], b = sel + 1 < (int) model.slices.size() ? model.slices[(std::size_t) sel + 1] : model.regionEnd;
            t = "Selection **" + fmtInt (a) + " \xe2\x80\x93 " + fmtInt (b) + "** \xc2\xb7 slice " + std::to_string (sel + 1) + " \xc2\xb7 " + ms (b - a);
        }
        const float fw = richWidth (f, 15, Weight::regular, Weight::bold), tw = t.empty() ? 0.f : richWidth (t, 15, Weight::regular, Weight::bold);
        const float right = geo.cx + geo.cw;
        const bool showF = zoomInfoX + fw + (t.empty() ? 0.f : 16 + tw) <= right, showT = ! t.empty() && zoomInfoX + tw <= right;
        if (showF) rich (g, f, zoomInfoX, base, 15, Weight::regular, C.ink2, Weight::bold, C.ink);
        if (showT) rich (g, t, right - tw, base, 15, Weight::regular, C.ink2, Weight::bold, C.ink);
    }
}

void EditorWindowA::paintRack (juce::Graphics& g, const Geometry& geo)
{
    const auto& C = Theme::colours();
    g.setColour (C.panel);
    g.fillRect (geo.rack);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (geo.rack.toNearestInt());
    {
        const float base = baselineIn (geo.rack.getY() + 10 - rackScroll, 22.1f, 17);
        baseText (g, "Processing", geo.rx, base, 17, Weight::bold, C.ink);
        const std::string r = "fixed order \xc2\xb7 effects reorder";
        baseText (g, r, geo.rx + geo.rw - measureText (r, 14, Weight::medium), base, 14, Weight::medium, C.ink2);
    }
    auto stageRow = [&] (const StageRow& s, juce::Rectangle<float> r)
    {
        // .st: 33 px, radius 7, raised; a 5 px colour bar; badge, name (15.5 bold), value (15, ink2), status
        // .st.off: transparent with a 1 px dashed line border. Unavailable (not in the mockup): dimmed, "Unavailable".
        const bool unavailableNow = ! s.unavailable.empty();
        if (unavailableNow) g.beginTransparencyLayer (0.62f);
        if (s.on && ! unavailableNow) { g.setColour (C.raised); g.fillRoundedRectangle (r, 7.f); }
        else dashedRoundRect (g, r, 7.f, C.line);
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path p;
            p.addRoundedRectangle (r, 7.f);
            g.reduceClipRegion (p);
            g.setColour (s.colour);
            g.fillRect (r.withWidth (5));
        }
        float x = r.getX() + 5 + 9;
        const float cy = r.getCentreY();
        const float bw = std::max (26.f, measureText (s.number, 14, Weight::bold) + 10);
        g.setColour (C.raised);
        g.fillRoundedRectangle (x, cy - 11, bw, 22, 5.f);
        drawText (g, s.number, { x, cy - 11, bw, 22 }, 14, Weight::bold, C.ink, juce::Justification::centred);
        x += bw + 9;
        const float base = baselineIn (r.getY(), r.getHeight(), 15.5f);
        x += baseText (g, s.name, x, base, 15.5f, Weight::bold, C.ink) + 9;
        const std::string word = unavailableNow ? "Unavailable" : s.on ? "On" : "Off";
        const float statusW = measureText (word, 14, Weight::bold) + 6 + 13;
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (juce::Rectangle<float> (x, r.getY(), r.getRight() - 10 - statusW - 9 - x, r.getHeight()).toNearestInt());
            const float valueRoom = r.getRight() - 10 - statusW - 9 - x;
            std::string value = s.value;
            if (measureText (value, 15, Weight::regular) > valueRoom)      // shortened with an ellipsis, not cut through a digit
            {
                auto t = juce::String::fromUTF8 (value.c_str());
                while (t.isNotEmpty() && measureText (value, 15, Weight::regular) > valueRoom) { t = t.dropLastCharacters (1); value = t.trimEnd().toStdString() + "\xe2\x80\xa6"; }
            }
            baseText (g, value, x, base, 15, Weight::regular, C.ink2);
        }
        statusAt (g, r.getRight() - 10, cy, word, s.on && ! unavailableNow, s.on && ! unavailableNow ? C.ink : C.ink2, s.on && ! unavailableNow ? C.sel : C.ink3);
        if (unavailableNow) g.endTransparencyLayer();
    };
    for (const auto& it : rackLayout (geo))
    {
        const auto r = it.bounds;
        if (it.kind == RackItem::stage)
        {
            stageRow (it.index >= 100 ? model.stagesAfter[(std::size_t) it.index - 100] : model.stagesBefore[(std::size_t) it.index], r);
            continue;
        }
        if (it.kind == RackItem::params) continue;   // PB: ParameterBody paints itself
        // .mod: raised, radius 8; the header is a child component
        g.setColour (C.raised);
        g.fillRoundedRectangle (r, 8.f);
        const float bx = r.getX() + 10, bw = r.getWidth() - 20, by = r.getY() + kModHead + 8;
        if (it.kind == RackItem::pitch && ! isCollapsed ("Pitch"))
        {
            // .pv: two .big boxes (well, 1 px line, radius 7, padding 4 10): label 14 px, value 21 px bold; Semitones in gold
            const std::string st = (model.semitones > 0 ? "+" : "") + minus (std::to_string (model.semitones)) + " st";
            const std::string ct = minus (fixed (model.cents, 0)) + " ct";
            for (int k = 0; k < 2; ++k)
            {
                const auto b = pitchBoxBounds (k);
                g.setColour (C.well);
                g.fillRoundedRectangle (b, 7.f);
                g.setColour (k == 0 ? C.gold : C.line);
                g.drawRoundedRectangle (b.reduced (0.5f), 7.f, 1.f);
                drawText (g, k == 0 ? "Semitones" : "Cents", { b.getX() + 11, b.getY() + 5, b.getWidth() - 22, 18.2f }, 14, Weight::semibold, C.ink2);
                drawText (g, k == 0 ? st : ct, { b.getX() + 11, b.getY() + 5 + 18.2f, b.getWidth() - 22, lineHeight (21) }, 21, Weight::bold, C.ink);
            }
            const double speed = std::pow (2.0, (model.semitones + model.cents / 100.0) / 12.0);
            const std::string root = KeyboardView::noteName (model.keys.root, model.keys.c3is60);
            rich (g, "Root **" + root + "** \xc2\xb7 MIDI " + std::to_string (model.keys.root) + " \xc2\xb7 " + model.rootSource + " \xc2\xb7 speed **\xc3\x97" + fixed (speed, 3) + "**",
                  bx, baselineIn (by + 55.5f + 7 + 34 + 7, 21, 15), 15, Weight::regular, C.ink2, Weight::bold, C.ink);
        }
        if (it.kind == RackItem::time && ! isCollapsed ("Time stretch"))
        {
            // .modes: 3 x 2 cells of 32 px (well, 1 px line, radius 6, 15 px semibold); the selected one in amber.
            // Unavailable modes are dimmed; a recipe asking for one shows it in the warning colours.
            for (int i = 0; i < 6; ++i)
            {
                const auto c = modeBounds (i);
                const bool on = i == model.timeMode, available = i == 5 || (i == 3 && ! (on && model.timeRefused));
                juce::Colour bg = C.well, border = C.line, ink = C.ink2;
                Weight w = Weight::semibold;
                if (on && available) { bg = C.amber; border = C.amber; ink = C.moduleInk; w = Weight::bold; }
                if (on && ! available) { bg = C.warnBg; border = C.warnBorder; ink = C.warnInk; w = Weight::bold; }
                if (! on && ! available) ink = C.ink3.withAlpha (0.55f);
                g.setColour (bg);
                g.fillRoundedRectangle (c, 6.f);
                g.setColour (border);
                g.drawRoundedRectangle (c.reduced (0.5f), 6.f, 1.f);
                drawText (g, timeModes[i], c, 15, w, ink, juce::Justification::centred);
            }
            if (akaiOn()) continue;      // its boxes are a child (timeControls)
            // .bpm: Tempo, from -> to BPM (dimmed: no stretch that renders is on), the Transients toggle at the right (a child)
            const float rowY = by + 68 + 7;
            g.beginTransparencyLayer (0.4f);
            // the row is a flex row that overflows in the mockup: the two values (min-width 0) shrink by the
            // overflow in proportion to their widths, their text right-aligned and running past the left padding
            const std::string vals[2] = { fixed (model.tempoFrom, 1), fixed (model.tempoTo, 1) };
            float vws[2] = { measureText (vals[0], 19, Weight::semibold) + 22, measureText (vals[1], 19, Weight::semibold) + 22 };
            const bool words = bw >= 340;      // in a narrow rack the two words go, so that the values stay whole
            const float natural = (words ? measureText ("Tempo", 14, Weight::semibold) + measureText ("BPM", 15, Weight::regular) + 16 : 0.f) + vws[0] + measureText ("\xe2\x86\x92", 15, Weight::regular) + vws[1]
                                  + (float) transients.preferredWidth() + 3 * 8;
            if (const float over = natural - bw; over > 0)
            {
                const float sum = vws[0] + vws[1];
                for (auto& v : vws) v -= over * v / sum;
            }
            float x = bx;
            if (words) x += baseText (g, "Tempo", x, baselineIn (rowY, 34, 14), 14, Weight::semibold, C.ink2) + 8;
            for (int k = 0; k < 2; ++k)
            {
                const std::string& v = vals[k];
                const float vw = vws[k];
                valueBox (g, { x, rowY, vw, 34 }, k == 1, C.sel);
                drawText (g, v, { x, rowY, vw - 11, 34 }, 19, Weight::semibold, C.ink, juce::Justification::centredRight);
                x += vw + 8;
                if (k == 0) x += baseText (g, "\xe2\x86\x92", x, baselineIn (rowY, 34, 15), 15, Weight::regular, C.ink) + 8;
            }
            if (words) baseText (g, "BPM", x, baselineIn (rowY, 34, 15), 15, Weight::regular, C.ink);
            g.endTransparencyLayer();
            // .res: what the renderer does with this stage
            const float ry = rowY + 34 + 7;
            const bool requested = model.timeMode != 5;
            rich (g, requested ? "**Not rendered:** renderer 0.3.0 has no such stretch" : "Off. Choose **Classic Akai** to change the tempo.",
                  bx, baselineIn (ry, 21, 15), 15, Weight::regular, C.ink2, Weight::bold, requested ? C.warnInk : C.ink);
            const std::string until = "The others are not available yet (S-5).";
            baseText (g, until, bx, baselineIn (ry + 21, 21, 15), 15, Weight::regular, C.ink2);
        }
        if (it.kind == RackItem::effects && ! isCollapsed ("Effects"))
        {
            for (int i = 0; i < (int) model.effects.size(); ++i)
            {
                // .fx: 42 px on the well, radius 7, padding 0 8, gap 8: grip, a 6 px colour bar, name and detail, status
                const auto& e = model.effects[(std::size_t) i];
                const auto r2 = effectBounds (i);
                const bool unavailableNow = ! e.unavailable.empty();
                const bool dim = e.state == StageState::bypassed || unavailableNow;
                if (dim) g.beginTransparencyLayer (0.62f);
                g.setColour (C.well);
                g.fillRoundedRectangle (r2, 7.f);
                float x = r2.getX() + 8;
                // .grip "⋮⋮" (16 px, letter-spacing -2): measured in the mockup at 2x as two columns of three
                // 2 px dots, 14 px apart, 5.4 px apart vertically, 28 px wide in all
                g.setColour (C.ink3);
                for (int col = 0; col < 2; ++col)
                    for (int row = -1; row <= 1; ++row) g.fillRect (x + 7.f + col * 14.f, r2.getCentreY() - 1.85f + row * 5.4f, 2.f, 2.f);
                x += 28 + 8;
                g.setColour (e.colour);
                g.fillRoundedRectangle (x, r2.getY() + 8, 6, r2.getHeight() - 16, 3.f);
                x += 6 + 8;
                const float th = lineHeight (15.5f) * 1.2f / 1.302f, dh = lineHeight (14) * 1.2f / 1.302f, ty = r2.getCentreY() - (th + dh) / 2;
                drawText (g, e.name, { x, ty, r2.getRight() - x - 100, th }, 15.5f, Weight::bold, C.ink);
                const std::string word = unavailableNow ? "Unavailable" : statusWord (e.state);
                const float textW = r2.getRight() - 8 - (measureText (word, 14, Weight::bold) + 6 + 13) - 8 - x;
                g.setColour (C.ink2);
                g.setFont (Theme::font (14));
                const auto remark = e.width && ! unavailableNow && openEffect() != i ? widthRemark() : std::string();      // D-63: the body, when open, says it in full
                g.drawText (juce::String::fromUTF8 ((e.detail + (remark.empty() ? "" : " \xc2\xb7 " + remark)).c_str()), juce::Rectangle<float> (x, ty + th, textW, dh), juce::Justification::centredLeft, true);
                const bool on = e.state == StageState::on && ! unavailableNow;
                statusAt (g, r2.getRight() - 8, r2.getCentreY(), word, on, C.ink, on ? C.sel : C.ink3);
                if (dim) g.endTransparencyLayer();
            }
        }
    }
}

void EditorWindowA::paintDock (juce::Graphics& g, const Geometry& geo)
{
    const auto& C = Theme::colours();
    g.setColour (C.panel);
    g.fillRect (geo.dockTransport);
    g.fillRect (geo.dockKeys);
    const auto k = geo.dockKeys;
    const float kx = k.getX() + 14;
    if (showKeysLabel) baseText (g, "Keys play", kx, baselineIn (k.getY() + 9, 32, 15), 15, Weight::regular, C.ink2);
    // .info: Playing <note · vel> +n st · root C3 (MIDI 60, set by you) · zone C2–C4
    if (! model.keysOn.empty())
    {
        juce::Graphics::ScopedSaveState clipInfo (g);
        g.reduceClipRegion (k.reduced (14, 0).toNearestInt());
        const float top = k.getY() + 9 + 32 + 3, base = baselineIn (top, lineHeight (15), 15);
        float x = kx + baseText (g, "Playing ", kx, base, 15, Weight::regular, C.ink2);
        const int n = model.keysOn.back();   // every held key is lit; the line names the one pressed last
        const std::string note = KeyboardView::noteName (n, model.keys.c3is60) + " \xc2\xb7 vel " + std::to_string (model.playingVelocity);
        const float nw = measureText (note, 15, Weight::bold) + 14;
        g.setColour (C.sel);
        g.fillRoundedRectangle (x, top - 1, nw, lineHeight (15) + 2, 5.f);
        baseText (g, note, x + 7, base, 15, Weight::bold, C.selInk);
        x += nw + measureText (" ", 15, Weight::regular);
        const int iv = n - model.keys.root;
        std::string t = (iv >= 0 ? "+" : "\xe2\x88\x92") + std::to_string (std::abs (iv)) + " st \xc2\xb7 root **" + KeyboardView::noteName (model.keys.root, model.keys.c3is60)
                        + "** (MIDI " + std::to_string (model.keys.root) + ", " + model.rootSource + ")";
        // Keys play Slices (P-11): the key plays a slice as it is, not transposed
        if (keysPlaySlices())
            t = iv >= 0 && iv < (int) model.slices.size() ? "slice **" + std::to_string (iv + 1) + "** of " + std::to_string (model.slices.size()) + " \xc2\xb7 from root **"
                                                                + KeyboardView::noteName (model.keys.root, model.keys.c3is60) + "**"
                                                          : std::string ("no slice on this key");
        else if (model.keys.zone)
        {
            const std::string zone = "zone **" + KeyboardView::noteName (model.keys.zone->first, model.keys.c3is60) + "\xe2\x80\x93"
                                     + KeyboardView::noteName (model.keys.zone->second, model.keys.c3is60) + "**";
            if (n < model.keys.zone->first || n > model.keys.zone->second) t = "outside the " + zone + ": nothing plays";
            else t += " \xc2\xb7 " + zone;
        }
        rich (g, t, x, base, 15, Weight::regular, C.ink2, Weight::bold, C.ink);
    }
}

// ------------------------------------------------------------------------------------------ mouse
EditorWindowA::Divider EditorWindowA::dividerAt (juce::Point<float> p) const
{
    const auto g = geometry();
    if (p.y > g.left.getY() && std::abs (p.x - (g.left.getRight() + 1)) <= 4) return Divider::left;
    if (p.y > g.rack.getY() && std::abs (p.x - (g.rack.getX() - 1)) <= 4) return Divider::rack;
    if (! laidOutLow() && p.x > g.centre.getX() && p.x < g.centre.getRight() && std::abs (p.y - (g.dockTransport.getY() - 1)) <= 4) return Divider::dock;
    return Divider::none;
}

void EditorWindowA::mouseMove (const juce::MouseEvent& e)
{
    const auto d = dividerAt (e.position);
    setMouseCursor (d == Divider::dock ? juce::MouseCursor::UpDownResizeCursor : d != Divider::none ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void EditorWindowA::mouseDown (const juce::MouseEvent& e)
{
    dragging = dividerAt (e.position);
    dragStartSize = dragging == Divider::left ? sideWidths()[0] : dragging == Divider::rack ? sideWidths()[1] : dockH;
    pitchDrag = -1;
    effectDrag = -1;
    for (int k = 0; k < 2; ++k)
        if (pitchBoxBounds (k).contains (e.position)) { pitchDrag = k; pitchDragStart = k == 0 ? model.semitones : model.cents; }
    for (int i = 0; i < (int) model.effects.size(); ++i)
    {
        const auto r = effectBounds (i);
        if (r.contains (e.position) && e.position.x < r.getX() + 20) effectDrag = i;   // the grip
    }
}

void EditorWindowA::mouseDrag (const juce::MouseEvent& e)
{
    const int dx = e.getDistanceFromDragStartX(), dy = e.getDistanceFromDragStartY();
    if (dragging == Divider::left) { setPanelSizes (dragStartSize + dx, rackW, dockH); return; }
    if (dragging == Divider::rack) { setPanelSizes (leftW, dragStartSize - dx, dockH); return; }
    if (dragging == Divider::dock) { setPanelSizes (leftW, rackW, dragStartSize - dy); return; }
    if (pitchDrag >= 0)   // heard while dragged, as the boxes of the rack's bodies (D-59)
    {
        const int st = pitchDrag == 0 ? juce::jlimit (-48, 48, (int) std::lround (pitchDragStart - dy / 8.0)) : model.semitones;
        const double ct = pitchDrag == 1 ? juce::jlimit (-100.0, 100.0, std::round (pitchDragStart - dy / 2.0)) : model.cents;
        if (st == model.semitones && ct == model.cents) return;
        if (! pitchDragged) emit ({ "value-drag", 1 });
        pitchDragged = true;
        model.semitones = st;
        model.cents = ct;
        repaint();
        emit ({ "pitch", st, 0, fixed (ct, 0) });
    }
}

void EditorWindowA::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.position;
    if (dragging != Divider::none) { dragging = Divider::none; return; }
    if (pitchDrag >= 0)
    {
        pitchDrag = -1;
        if (std::exchange (pitchDragged, false)) emit ({ "value-drag", 0 });
        return;
    }
    if (effectDrag >= 0 && e.mouseWasDraggedSinceMouseDown())
    {
        for (int i = 0; i < (int) model.effects.size(); ++i)
            if (i != effectDrag && effectBounds (i).expanded (0, 3).contains (p))
            {
                auto moved = model.effects[(std::size_t) effectDrag];
                model.effects.erase (model.effects.begin() + effectDrag);
                model.effects.insert (model.effects.begin() + i, moved);
                emit ({ "effect-move", effectDrag, i });
                if (paramsOpen.rfind ("fx", 0) == 0) paramsOpen.clear();   // PB: the order changed under an open body
                break;
            }
        effectDrag = -1;
        refresh();
        return;
    }
    effectDrag = -1;
    if (! model.variations.empty())
    {
        const auto l = variationLine (geometry());
        for (std::size_t i = 0; i < l.names.size(); ++i)
            if (l.names[i].contains (p)) { if (onOpenVariation) onOpenVariation (model.variations[i].id); return; }
        if (l.more.contains (p)) { showAllVariations(); return; }
    }
    for (const auto* name : { "History", "Recipe versions", "Save & Add" })
        if (headerBounds (name).contains (p)) { setCollapsed (name, ! isCollapsed (name)); return; }
    for (int i = cellPage(); i < (int) model.slices.size() && i < cellPage() + 16; ++i)
        if (cellBounds (i).contains (p)) { selectSlice (i); return; }
    for (auto* v : { &model.stagesBefore, &model.stagesAfter })
        for (auto& s : *v)
            if (stageBounds (s.number).contains (p))
            {
                // PB: Fades and Gain open their body; their status (the right 120 px, as an effect's) switches them
                if ((s.number == "8" || s.number == "9") && p.x <= stageBounds (s.number).getRight() - 120)
                {
                    openParameters (paramsOpen == s.number ? std::string() : s.number);
                    return;
                }
                if (s.toggleable && s.unavailable.empty())
                {
                    s.on = ! s.on;
                    emit ({ "stage", s.on ? 1 : 0, 0, s.number });
                    repaint();
                }
                return;
            }
    for (int i = 0; i < 6; ++i)
        if (modeBounds (i).contains (p))
        {
            if ((i == 5 || i == 3) && ! (i == model.timeMode && i == 3 && model.timeRefused))
            {
                model.timeMode = i;
                model.timeRefused = false;
                layoutChildren();
                emit ({ "time-mode", i });
                showTime();
            }
            return;
        }
    for (int i = 0; i < (int) model.effects.size(); ++i)
    {
        const auto r = effectBounds (i);
        if (! r.contains (p)) continue;
        auto& fx = model.effects[(std::size_t) i];
        if (p.x > r.getRight() - 120 && fx.unavailable.empty())
        {
            fx.state = fx.state == StageState::on ? StageState::bypassed : StageState::on;
            emit ({ "effect", fx.state == StageState::on ? 1 : 0, i, fx.name });
            repaint();
        }
        else if (p.x >= r.getX() + 20 && p.x <= r.getRight() - 120 && fx.editable)   // PB: its body
        {
            const auto key = "fx" + std::to_string (i);
            openParameters (paramsOpen == key ? std::string() : key);
        }
        return;
    }
}

juce::PopupMenu EditorWindowA::addEffectMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Equaliser (tg.eq.biquad/1)");
    m.addItem (2, "Stereo width (tg.width/1)");
    m.addItem (7, "Filter (tg.svf/1)");
    if (shaperHasControls) m.addItem (8, "Transient shaper (tg.transient/1)");
    m.addItem (4, "Vintage sampler (tg.vintage/1: SP-1200, MPC60, S1000 styles)");
    m.addSeparator();
    m.addItem (3, "Compressor: not implemented", false);
    m.addItem (5, "Saturation: needs a reviewer decision", false);
    if (! shaperHasControls) m.addItem (6, "Transient shaper: no controls in this version", false);
    return m;
}

void EditorWindowA::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (int k = 0; k < 2; ++k)
        if (pitchBoxBounds (k).contains (e.position))
        {
            if (k == 0) model.semitones = 0; else model.cents = 0;
            emit ({ "pitch", model.semitones, 0, fixed (model.cents, 0) });
            repaint();
        }
}

void EditorWindowA::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    const auto p = e.getEventRelativeTo (this).position;
    if (! geometry().rack.contains (p)) return;
    rackScroll -= d.deltaY * 120;
    layoutChildren();
    repaint();
}

bool EditorWindowA::keyPressed (const juce::KeyPress& k)
{
    const auto cmd = juce::ModifierKeys::commandModifier;
    if (k == juce::KeyPress ('z', cmd, 0)) { if (undo.isAvailable() && undo.onClick) undo.onClick(); return true; }
    if (k == juce::KeyPress ('z', cmd | juce::ModifierKeys::shiftModifier, 0)) { if (redo.isAvailable() && redo.onClick) redo.onClick(); return true; }
    if (k == juce::KeyPress ('s', cmd | juce::ModifierKeys::shiftModifier, 0)) { if (saveAs.isAvailable() && saveAs.onClick) saveAs.onClick(); return true; }
    if (k == juce::KeyPress ('s', cmd, 0)) { if (save.isAvailable() && save.onClick) save.onClick(); return true; }
    if (k == juce::KeyPress ('r', cmd, 0)) { if (render.isAvailable() && render.onClick) render.onClick(); return true; }
    if (onBreakView && k == juce::KeyPress ('b', cmd, 0)) { if (cover == nullptr) onBreakView(); return true; }
    // P-11: the computer keyboard plays notes (no modifier: Command, Control and Option keys stay shortcuts)
    const auto mods = k.getModifiers();
    if (! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())
    {
        if (const int step = qwertyOctaveStep (k.getKeyCode()); step != 0)
        {
            const int base = qwertyBase() + 12 * step;
            if (base >= 0 && base <= 120) qwertyOctave += step;
            return true;
        }
        if (const int n = qwertyNote (k.getKeyCode(), qwertyBase()); n >= 0)
        {
            if (qwertyHeld.count (k.getKeyCode()) == 0)   // the key's auto-repeat plays nothing more
            {
                qwertyHeld[k.getKeyCode()] = n;
                playNote (n, 100);
            }
            return true;
        }
    }
    return false;
}

bool EditorWindowA::keyStateChanged (bool)
{
    if (onKeysChanged) onKeysChanged();
    for (auto it = qwertyHeld.begin(); it != qwertyHeld.end();)
        if (! keyIsDown (it->first))
        {
            const int n = it->second;
            it = qwertyHeld.erase (it);
            releaseNote (n);
        }
        else ++it;
    return false;
}

void EditorWindowA::focusLost (FocusChangeType)
{
    // a key released while the window had no focus never reaches it: no note may stay on
    while (! qwertyHeld.empty())
    {
        const int n = qwertyHeld.begin()->second;
        qwertyHeld.erase (qwertyHeld.begin());
        releaseNote (n);
    }
}

int EditorWindowA::qwertyBase() const { return juce::jlimit (0, 120, (model.keys.root / 12) * 12 + 12 * qwertyOctave); }

void EditorWindowA::playNote (int note, int velocity)
{
    if (note < 0 || note > 127) return;
    // every held key stays lit (the keys are polyphonic in the integrated app); the last pressed is last
    model.keysOn.erase (std::remove (model.keysOn.begin(), model.keysOn.end(), note), model.keysOn.end());
    model.keysOn.push_back (note);
    model.playingVelocity = juce::jlimit (1, 127, velocity);
    heldVelocity[note] = model.playingVelocity;
    keyboard.setNotesOn (model.keysOn);
    emit ({ "note-on", note, model.playingVelocity });
    repaint();
}

void EditorWindowA::setMidiInput (std::string device, int channel, std::vector<bool> activity)
{
    model.midiDevice = std::move (device);
    model.midiChannel = channel;
    model.midiActivity = std::move (activity);
    midi.setState (model.midiDevice, model.midiChannel, model.midiActivity);
    layoutChildren();
}

void EditorWindowA::releaseNote (int note)
{
    const auto at = std::find (model.keysOn.begin(), model.keysOn.end(), note);
    heldVelocity.erase (note);
    if (at != model.keysOn.end())
    {
        model.keysOn.erase (at);
        // the information line names the key pressed last of those still held, with its velocity
        if (! model.keysOn.empty())
            if (const auto v = heldVelocity.find (model.keysOn.back()); v != heldVelocity.end()) model.playingVelocity = v->second;
        keyboard.setNotesOn (model.keysOn);
        repaint();
    }
    emit ({ "note-off", note });
}

std::string EditorWindowA::reasonAt (juce::Point<float> p) const
{
    if (chipBounds.contains (p)) return model.lockText + (model.lockTooltip.empty() ? "" : ". " + model.lockTooltip);
    for (int i = 0; i < 5; ++i) if (modeBounds (i).contains (p)) return i < 3 ? kStretch : i == 3 ? (model.timeMode == 3 && model.timeRefused ? kAkaizer : kAkai) : kTimeRepitch;
    for (const auto& it : rackLayout (geometry()))
        if (it.kind == RackItem::time && ! isCollapsed ("Time stretch") && juce::Rectangle<float> (it.bounds.getX(), it.bounds.getY() + kModHead + 8 + 68 + 7, it.bounds.getWidth(), 34 + 7 + 42).contains (p))
            return akaiOn() ? std::string() : kTempoOff;
    for (int i = 0; i < (int) model.effects.size(); ++i)
        if (effectBounds (i).contains (p))
        {
            const auto& fx = model.effects[(std::size_t) i];
            if (fx.editable && p.x >= effectBounds (i).getX() + 20 && p.x <= effectBounds (i).getRight() - 120)
                return fx.vintage ? (fx.unavailable.empty() ? "Click to set the style, drive and mix." : fx.unavailable + " Click to choose a measured style.")
                       : fx.width ? "Click to set the width." : fx.filter ? "Click to set the filter." : fx.shaper ? "Click to set attack, sustain and speed." : "Click to set the bands.";
            return fx.unavailable.empty() ? fx.withoutControls : fx.unavailable;
        }
    for (const auto* v : { &model.stagesBefore, &model.stagesAfter })
        for (const auto& s : *v)
            if (stageBounds (s.number).contains (p))
            {
                if (s.unavailable.empty() && (s.number == "8" || s.number == "9") && p.x <= stageBounds (s.number).getRight() - 120)
                    return s.number == "8" ? "Click to set the fade lengths and curves." : "Click to set the gain.";
                return s.unavailable;
            }
    return {};
}

juce::String EditorWindowA::getTooltip() { return juce::String::fromUTF8 (reasonAt (getMouseXYRelative().toFloat()).c_str()); }

// ------------------------------------------------------------------------------------------ PB: parameters
int EditorWindowA::openEffect() const
{
    if (paramsOpen.rfind ("fx", 0) != 0) return -1;
    const int i = std::atoi (paramsOpen.c_str() + 2);
    return i >= 0 && i < (int) model.effects.size() && model.effects[(std::size_t) i].editable ? i : -1;
}

float EditorWindowA::parametersHeight() const
{
    if (paramsOpen == "8") return 8 + 55.5f + 7 + 18 + 2 + 32 + 4 + 32 + 8;   // the two lengths; Curve and Tension; In; Out
    if (paramsOpen == "9") return 8 + 55.5f + 8;
    const int fx = openEffect();
    if (fx < 0) return 0;
    const auto& e = model.effects[(std::size_t) fx];
    if (e.width) return 8 + 55.5f + 8 + (noticeHeight() > 0 ? noticeHeight() + 8 : 0.f);
    if (e.vintage) return 8 + 34 + 7 + 55.5f + 8;                              // the style, then Drive and Mix
    if (e.filter) return 8 + 34 + 7 + 55.5f + 8 + (e.state == StageState::on ? 0.f : 7 + 40.f);      // the shape and slope, Cut-off and Resonance, how to switch it on
    if (e.shaper) return 8 + 55.5f + 8 + (e.shaper->attack == 0 && e.shaper->sustain == 0 ? 7 + 20.f : 0.f);
    return 8 + (float) e.bands.size() * 38 + 34 + 8;                          // a row per band, then + Add band
}

juce::Rectangle<float> EditorWindowA::parameterBounds() const
{
    if (paramsOpen.empty()) return {};
    if (const int fx = openEffect(); fx >= 0)
    {
        if (isCollapsed ("Effects")) return {};
        const auto r = effectBounds (fx);
        return { r.getX(), r.getBottom() + 5, r.getWidth(), parametersHeight() };
    }
    for (const auto& it : rackLayout (geometry()))
        if (it.kind == RackItem::params) return it.bounds;
    return {};
}

void EditorWindowA::openParameters (const std::string& which)
{
    paramsOpen = which;
    if (paramsOpen.rfind ("fx", 0) == 0)
    {
        if (openEffect() < 0) paramsOpen.clear();
        else setCollapsed ("Effects", false);
    }
    else if (! paramsOpen.empty() && paramsOpen != "8" && paramsOpen != "9") paramsOpen.clear();
    layoutChildren();
    // the rack scrolls to show the whole body (and its row)
    if (const auto b = parameterBounds(); ! b.isEmpty())
    {
        const auto rack = geometry().rack;
        const float top = b.getY() - kStageH - kRackGap - 8, bottom = b.getBottom() + 8;
        if (bottom > rack.getBottom()) rackScroll += bottom - rack.getBottom();
        else if (top < rack.getY()) rackScroll -= rack.getY() - top;
        layoutChildren();
    }
    repaint();
}

void EditorWindowA::buildParameters()
{
    using Cell = ParameterBody::Cell;
    std::vector<Cell> cells;
    const float W = (float) paramBody.getWidth();
    const double rate = model.pcm ? model.pcm->sampleRate : 0.0;
    const std::int64_t longest = model.outputFrames > 0 ? model.outputFrames : (model.pcm ? model.pcm->frames() : 0);
    juce::Colour bar = Theme::colours().coral;
    bool stageStyle = true;
    auto label = [] (std::string id, std::string text, juce::Rectangle<float> b, bool strong = false)
    {
        Cell c;
        c.type = Cell::Type::label;
        c.id = std::move (id);
        c.text = std::move (text);
        c.bounds = b;
        c.selected = strong;
        return c;
    };
    auto stageColour = [this] (const std::string& n)
    {
        for (const auto* v : { &model.stagesBefore, &model.stagesAfter })
            for (const auto& st : *v) if (st.number == n) return st.colour;
        return Theme::colours().coral;
    };
    if (paramsOpen == "8")
    {
        bar = stageColour ("8");
        const float x0 = 15, right = W - 10, bw = (right - x0 - 8) / 2;
        for (int k = 0; k < 2; ++k)
        {
            const bool in = k == 0;
            const auto f = in ? model.fadeInValue : model.fadeOutValue;
            Cell c;
            c.type = Cell::Type::big;
            c.id = in ? "fade-in" : "fade-out";
            c.label = std::string (in ? "Fade in" : "Fade out") + " \xc2\xb7 " + fmtInt (f.frames) + " fr";
            c.value = (double) f.frames;
            c.bounds = { x0 + (float) k * (bw + 8), 8, bw, 55.5f };
            c.format = [rate] (double v) { return fadeText (v, rate); };
            // a square-root scale: fine near zero, a second within a few hundred pixels; whole frames, 0 to the output's length
            c.drag = [rate, longest] (double from, float dy)
            {
                double frames = from - dy;
                if (rate > 0)
                {
                    const double root = std::sqrt (std::max (0.0, from) * 1000.0 / rate) - dy * 0.25;
                    frames = std::max (0.0, root) * std::max (0.0, root) * rate / 1000.0;
                }
                return (double) juce::jlimit<std::int64_t> (0, std::max<std::int64_t> (0, longest), (std::int64_t) std::llround (frames));
            };
            c.parse = [rate] (const std::string& t) -> std::optional<double>
            {
                const auto v = typedNumber (t, { "frames", "frame", "fr", "ms", "s" });
                if (! v) return std::nullopt;
                const auto& [x, unit] = *v;
                if (unit == "frames" || unit == "frame" || unit == "fr" || rate <= 0) return (double) std::llround (x);
                return (double) std::llround (x * (unit == "s" ? 1000.0 : 1.0) * rate / 1000.0);
            };
            c.what = "a length (ms, s or fr)";
            c.commit = [this, in] (double v) { emit ({ in ? "fade-in" : "fade-out", (std::int64_t) std::llround (v), 0, {} }); };
            c.tooltip = "Drag up or down, or click to type a length in ms, s or fr. A fade is in output frames, at most the rendered length ("
                        + fmtInt (longest) + " fr).";
            cells.push_back (std::move (c));
        }
        // Curve and Tension, a row for each fade
        const float rowX = x0 + 40, iconW = 40, iconsW = 5 * iconW + 4 * 4, tx = rowX + iconsW + 8, tw = right - tx;
        float y = 8 + 55.5f + 7;
        cells.push_back (label ("curve-head", "Curve", { rowX, y, iconsW, 18 }));
        cells.push_back (label ("tension-head", "Tension", { tx, y, tw, 18 }));
        y += 18 + 2;
        for (int k = 0; k < 2; ++k)
        {
            const bool in = k == 0;
            const auto f = in ? model.fadeInValue : model.fadeOutValue;
            const std::string side = in ? "in" : "out", event = in ? "fade-in" : "fade-out";
            cells.push_back (label ("row-" + side, in ? "In" : "Out", { x0, y, 40, 32 }, true));
            const int chosen = curveIndex (f.curve);
            for (int j = 0; j < 5; ++j)
            {
                Cell c;
                c.type = Cell::Type::icon;
                c.id = "curve-" + side + "-" + std::to_string (j);
                c.curve = j;
                c.falling = ! in;
                c.selected = j == chosen;
                c.shape = (j == 3 || j == 4) && j == chosen ? f.shape.value_or (0.0) : 0.0;
                c.bounds = { rowX + (float) j * (iconW + 4), y, iconW, 32 };
                c.tooltip = std::string (curveTitles[j]) + (in ? " fade-in" : " fade-out");
                c.click = [this, event, frames = f.frames, j] { emit ({ event, frames, 0, curveIds[j] }); };
                cells.push_back (std::move (c));
            }
            Cell t;
            t.type = Cell::Type::value;
            t.id = "tension-" + side;
            t.value = f.shape.value_or (0.0);
            t.bounds = { tx, y, tw, 32 };
            t.unavailable = chosen == 3 || chosen == 4 ? std::string() : kTension;
            t.format = [] (double v) { return signedFixed (v, 2); };
            t.drag = [] (double from, float dy) { return juce::jlimit (fadeShapeRange.lo, fadeShapeRange.hi, std::round ((from - dy * 0.01) * 100) / 100); };
            t.parse = [] (const std::string& x) -> std::optional<double> { const auto v = typedNumber (x, {}); return v ? std::optional<double> (v->first) : std::nullopt; };
            t.what = "a tension (-1 to 1)";
            t.commit = [this, event, frames = f.frames, curve = std::string (curveIds[chosen])] (double v) { emit ({ event, frames, 0, curve + " " + num (v) }); };
            t.tooltip = "The curve's tension, \xe2\x88\x92" "1 to +1 (recipe schema): drag up or down, or click to type.";
            cells.push_back (std::move (t));
            y += 32 + 4;
        }
    }
    else if (paramsOpen == "9")
    {
        bar = stageColour ("9");
        const float x0 = 15, right = W - 10, bw = (right - x0 - 8) / 2;
        Cell c;
        c.type = Cell::Type::big;
        c.id = "gain";
        c.label = "Gain";
        c.value = model.gainDb;
        c.bounds = { x0, 8, bw, 55.5f };
        c.format = [] (double v) { return signedFixed (v, 1) + " dB"; };
        c.drag = [] (double from, float dy) { return juce::jlimit (gainDbRange.lo, gainDbRange.hi, std::round ((from - dy * 0.1) * 10) / 10); };
        c.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "db" }); return v ? std::optional<double> (v->first) : std::nullopt; };
        c.what = "a gain in dB";
        c.commit = [this] (double v) { emit ({ "gain", 0, 0, num (v) }); };
        c.tooltip = "Drag up or down (0.1 dB a pixel), or click to type a gain in dB.";
        cells.push_back (std::move (c));
        const float lx = x0 + bw + 8;
        cells.push_back (label ("range", "From \xe2\x88\x92" "96 to +48 dB", { lx, 8 + 5, right - lx, 22 }));
        cells.push_back (label ("hint", "Drag, or click to type", { lx, 8 + 5 + 24, right - lx, 22 }));
    }
    else if (const int fx = openEffect(); fx >= 0)
    {
        const auto& e = model.effects[(std::size_t) fx];
        bar = e.colour;
        stageStyle = false;
        const float x0 = 14, right = W - 10;
        if (e.vintage)
        {
            // the style (a menu; the styles renderer 0.3.0 does not define are dimmed there), Drive and Mix
            static const char* const machines[] = { "sp1200", "mpc60", "s1000", "s950", "amiga" };
            static const char* const styleNames[] = { "SP-1200 style", "MPC60 style", "S1000 style", "S950 style", "Amiga style" };
            const auto vs = *e.vintage;
            int current = 0;
            for (int i = 0; i < 5; ++i) if (vs.machine == machines[i]) current = i;
            auto send = [this, fx] (const std::string& machine, double drive, double mix) { emit ({ "vintage", 0, fx, machine + " " + num (drive) + " " + num (mix) }); };
            Cell st;
            st.type = Cell::Type::button;
            st.id = "vintage-style";
            st.text = std::string (styleNames[current]) + " \xe2\x96\xbe";
            // owner decision 42 b (D-58): said beside the control, not only in its tooltip
            Cell nr;
            nr.type = Cell::Type::badge;
            nr.id = "vintage-not-reviewed";
            nr.text = "not reviewed";
            nr.tooltip = "Measured by its developers (DSP-SPECIFICATIONS 12); not yet independently reviewed.";
            const float badgeW = measureText (nr.text, 14, Weight::semibold) + 20;
            nr.bounds = { right - badgeW, 8 + 5, badgeW, 24 };
            cells.push_back (std::move (nr));
            st.bounds = { x0, 8, right - x0 - badgeW - 8, 34 };
            st.parse = [] (const std::string& t) -> std::optional<double>
            {
                const auto n = lowerAscii (trimmed (t));
                for (int i = 0; i < 5; ++i) if (n == machines[i] || n == lowerAscii (styleNames[i])) return (double) i;
                return std::nullopt;
            };
            st.what = "a vintage style";
            st.commit = [send, vs] (double v) { send (machines[juce::jlimit (0, 4, (int) v)], vs.drive, vs.mix); };
            st.click = [this, vs, current, send]
            {
                juce::PopupMenu m;
                for (int i = 0; i < 5; ++i)
                    m.addItem (i + 1, i < 3 ? styleNames[i] : std::string (styleNames[i]) + ": its rate needs a decision first", i < 3, i == current);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&paramBody),
                                 [safe = juce::Component::SafePointer<EditorWindowA> (this), vs, send] (int r)
                                 {
                                     if (safe != nullptr && r > 0) send (machines[r - 1], vs.drive, vs.mix);
                                 });
            };
            st.tooltip = "The style: the published word length and rate of the machine it is named after, with our own filters; "
                         "hardware-inspired, no emulation claimed (D-41). Measured by its developers (DSP-SPECIFICATIONS 12); "
                         "not yet independently reviewed.";
            cells.push_back (std::move (st));
            const float bw = (right - x0 - 8) / 2, y = 8 + 34 + 7;
            Cell d;
            d.type = Cell::Type::big;
            d.id = "vintage-drive";
            d.label = "Drive";
            d.value = vs.drive;
            d.bounds = { x0, y, bw, 55.5f };
            d.format = [] (double v) { return fixed (v, 2); };
            d.drag = [] (double from, float dy) { return juce::jlimit (0.0, 1.0, std::round ((from - dy * 0.01) * 100) / 100); };
            d.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, {}); return v ? std::optional<double> (v->first) : std::nullopt; };
            d.what = "a drive (0 to 1)";
            d.commit = [send, vs] (double v) { send (vs.machine, v, vs.mix); };
            d.tooltip = "Drive, 0 to 1 (recipe schema): drag (0.01 a pixel) or click to type.";
            cells.push_back (std::move (d));
            Cell mx;
            mx.type = Cell::Type::big;
            mx.id = "vintage-mix";
            mx.label = "Mix";
            mx.value = vs.mix * 100;
            mx.bounds = { x0 + bw + 8, y, bw, 55.5f };
            mx.format = [] (double v) { return fixed (v, std::abs (v - std::round (v)) > 1e-9 ? 1 : 0) + " %"; };
            mx.drag = [] (double from, float dy) { return juce::jlimit (0.0, 100.0, std::round (from - dy)); };
            mx.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "%" }); return v ? std::optional<double> (v->first) : std::nullopt; };
            mx.what = "a mix in %";
            mx.commit = [send, vs] (double v) { send (vs.machine, vs.drive, v / 100); };
            mx.tooltip = "The processed share, 0 to 100 %: drag (1 % a pixel) or click to type.";
            cells.push_back (std::move (mx));
        }
        else if (e.filter)
        {
            const auto now = *e.filter;
            static const char* const shapes[] = { "lowpass", "highpass", "bandpass", "notch" };
            static const char* const shapeNames[] = { "Low-pass", "High-pass", "Band-pass", "Notch" };
            int current = 0;
            for (int i = 0; i < 4; ++i) if (now.shape == shapes[i]) current = i;
            const auto send = [this, fx] (const EffectRow::Filter& f) { emit ({ "filter", 0, fx, f.shape + " " + num (f.cutoff) + " " + num (f.resonance) + " " + std::to_string (f.slope) }); };
            const float slopes = 136, menuW = right - x0 - 7 - slopes, y2 = 8 + 34 + 7, bw = (right - x0 - 8) / 2;
            Cell m;
            m.type = Cell::Type::menu;
            m.id = "filter-shape";
            m.text = shapeNames[current];
            m.bounds = { x0, 8, menuW, 34 };
            m.parse = [] (const std::string& t) -> std::optional<double>
            {
                const auto n = lowerAscii (trimmed (t));
                for (int i = 0; i < 4; ++i) if (n == shapes[i] || n == lowerAscii (shapeNames[i])) return (double) i;
                return std::nullopt;
            };
            m.what = "a filter shape";
            m.commit = [send, now] (double v) { auto f = now; f.shape = shapes[juce::jlimit (0, 3, (int) v)]; send (f); };
            m.click = [this, now, current, send]
            {
                juce::PopupMenu menu;
                for (int i = 0; i < 4; ++i) menu.addItem (i + 1, shapeNames[i], true, i == current);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&paramBody),
                                    [safe = juce::Component::SafePointer<EditorWindowA> (this), now, send] (int r) { if (safe != nullptr && r > 0) { auto f = now; f.shape = shapes[r - 1]; send (f); } });
            };
            m.tooltip = "What the filter lets through: the sound below the cut-off, above it, around it, or all but around it (tg.svf/1).";
            cells.push_back (std::move (m));
            const bool poles = current >= 2;                              // SPEC-SVF-1, section 2: for these two 12 and 24 are 2 and 4 poles, not slopes
            for (int i = 0; i < 2; ++i)
            {
                Cell s;
                s.type = Cell::Type::segment;
                s.id = i == 0 ? "filter-12" : "filter-24";
                s.text = poles ? (i == 0 ? "2-pole" : "4-pole") : (i == 0 ? "12 dB" : "24 dB");
                s.first = i == 0;
                s.last = i == 1;
                s.selected = now.slope == (i == 0 ? 12 : 24);
                s.bounds = { right - slopes + (float) i * slopes / 2, 8, slopes / 2, 34 };
                s.click = [send, now, i] { auto f = now; f.slope = i == 0 ? 12 : 24; if (f.slope != now.slope) send (f); };
                s.tooltip = poles ? "2 poles: wide and gentle. 4 poles: steeper." : "How steep the filter is, for each octave beyond the cut-off.";
                cells.push_back (std::move (s));
            }
            const double top = highestCutoff (rate);
            Cell f;
            f.type = Cell::Type::big;
            f.id = "filter-cutoff";
            f.label = "Cut-off";
            f.value = now.cutoff;
            f.bounds = { x0, y2, bw, 55.5f };
            f.format = [] (double v) { return cutoffText (v); };
            f.drag = [top] (double from, float dy)
            {
                double v = juce::jlimit (cutoffRange.lo, top, from * std::pow (2.0, -dy / 48.0));       // an octave every 48 px, as the equaliser
                v = v < 100 ? std::round (v * 10) / 10 : v < 1000 ? std::round (v) : std::round (v / 10) * 10;
                return juce::jlimit (cutoffRange.lo, top, v);
            };
            f.parse = [] (const std::string& t) -> std::optional<double>
            {
                auto plain = t;
                plain.erase (std::remove (plain.begin(), plain.end(), ','), plain.end());                // "1,000 Hz", as it is shown
                const auto v = typedNumber (plain, { "khz", "hz", "k" });
                if (! v) return std::nullopt;
                return v->first * (v->second == "khz" || v->second == "k" ? 1000.0 : 1.0);
            };
            f.what = "a frequency (Hz or kHz)";
            f.commit = [send, now] (double v) { auto x = now; x.cutoff = v; send (x); };
            f.tooltip = "The cut-off, 20 Hz to " + cutoffText (top) + " for this sample: drag (an octave every 48 px) or click to type.";
            cells.push_back (std::move (f));
            Cell r;
            r.type = Cell::Type::big;
            r.id = "filter-resonance";
            r.label = "Resonance";
            r.value = now.resonance * 100;
            r.bounds = { x0 + bw + 8, y2, bw, 55.5f };
            r.format = [] (double v) { return fixed (v, std::abs (v - std::round (v)) > 1e-9 ? 1 : 0) + " %"; };
            r.drag = [] (double from, float dy) { return juce::jlimit (0.0, 100.0, std::round (from - dy)); };
            r.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "%" }); return v ? std::optional<double> (v->first) : std::nullopt; };
            r.what = "a resonance in %";
            r.commit = [send, now] (double v) { auto x = now; x.resonance = v / 100; send (x); };
            r.tooltip = "The resonance raises what lies at the cut-off, up to 28.9 dB at 100 %. Drag (1 % a pixel) or click to type. The Peak line shows how loud the edit becomes.";
            cells.push_back (std::move (r));
            if (e.state != StageState::on)
            {
                Cell n;
                n.type = Cell::Type::hint;
                n.id = "filter-off";
                n.text = "A new filter is added switched off. Click\n**Bypassed** to switch it on.";
                n.bounds = { x0, y2 + 55.5f + 7, right - x0, 40 };
                cells.push_back (std::move (n));
            }
        }
        else if (e.shaper)
        {
            const auto now = *e.shaper;
            const auto send = [this, fx] (const EffectRow::Shaper& t) { emit ({ "transient", 0, fx, num (t.attack) + " " + num (t.sustain) + " " + num (t.speed) }); };
            const float unit = (right - x0 - 12 - 3 * 22) / 3.25f;        // look.css, .big: 1.2, 1.2 and 0.85 of what the three boxes' own 22 px leave
            float x = x0;
            for (int i = 0; i < 3; ++i)
            {
                Cell k;
                k.type = Cell::Type::big;
                k.id = i == 0 ? "shaper-attack" : i == 1 ? "shaper-sustain" : "shaper-speed";
                k.label = i == 0 ? "Attack" : i == 1 ? "Sustain" : "Speed";
                k.value = i == 0 ? now.attack : i == 1 ? now.sustain : now.speed * 100;
                const float w = 22 + unit * (i < 2 ? 1.2f : 0.85f);
                k.bounds = { x, 8, w, 55.5f };
                x += w + 6;
                if (i < 2)
                {
                    k.format = [] (double v) { return signedFixed (v, 1) + " dB"; };
                    k.drag = [] (double from, float dy) { return juce::jlimit (shaperDbRange.lo, shaperDbRange.hi, std::round ((from - dy * 0.1) * 10) / 10); };
                    k.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "db" }); return v ? std::optional<double> (v->first) : std::nullopt; };
                    k.what = "a change in dB";
                    k.tooltip = std::string (i == 0 ? "The beginning of each hit" : "What comes after the beginning of each hit") + ", \xe2\x88\x92" "12 to +12 dB: drag (0.1 dB a pixel) or click to type.";
                }
                else
                {
                    k.format = [] (double v) { return fixed (v, std::abs (v - std::round (v)) > 1e-9 ? 1 : 0) + " %"; };
                    k.drag = [] (double from, float dy) { return juce::jlimit (0.0, 100.0, std::round (from - dy)); };
                    k.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "%" }); return v ? std::optional<double> (v->first) : std::nullopt; };
                    k.what = "a speed in %";
                    k.tooltip = "How fast it follows the sound. Held tones below 30 Hz can be changed at fast settings.";
                }
                k.commit = [send, now, i] (double v) { auto t = now; (i == 0 ? t.attack : i == 1 ? t.sustain : t.speed) = i == 2 ? v / 100 : v; send (t); };
                cells.push_back (std::move (k));
            }
            if (now.attack == 0 && now.sustain == 0)
            {
                Cell n;
                n.type = Cell::Type::hint;
                n.id = "shaper-neutral";
                n.text = "At 0.0 dB the sound is unchanged.";
                n.bounds = { x0, 8 + 55.5f + 7, right - x0, 20 };
                cells.push_back (std::move (n));
            }
        }
        else if (e.width)
        {
            const float bw = (right - x0 - 8) / 2;
            Cell c;
            c.type = Cell::Type::big;
            c.id = "width";
            c.label = "Width";
            c.value = *e.width * 100;
            c.bounds = { x0, 8, bw, 55.5f };
            c.format = [] (double v) { return fixed (v, std::abs (v - std::round (v)) > 1e-9 ? 1 : 0) + " %"; };
            c.drag = [] (double from, float dy) { return juce::jlimit (widthRange.lo * 100, widthRange.hi * 100, std::round (from - dy)); };
            c.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "%" }); return v ? std::optional<double> (v->first) : std::nullopt; };
            c.what = "a width in %";
            c.commit = [this, fx] (double v) { emit ({ "width", 0, fx, num (v / 100) }); };
            c.tooltip = "Drag up or down (1 % a pixel), or click to type a width in %.";
            cells.push_back (std::move (c));
            const float lx = x0 + bw + 8;
            cells.push_back (label ("range", "0 % mono \xc2\xb7 100 % as is", { lx, 8 + 5, right - lx, 22 }));
            cells.push_back (label ("hint", "200 % doubles the side", { lx, 8 + 5 + 24, right - lx, 22 }));
            if (const auto notice = widthNotice(); ! notice.empty())
            {
                Cell n;
                n.type = Cell::Type::note;
                n.id = "width-notice";
                for (const auto& l : noticeLines (notice, geometry().rw - 20)) n.text += (n.text.empty() ? "" : "\n") + l;
                n.bounds = { x0, 8 + 55.5f + 8, right - x0, noticeHeight() };
                cells.push_back (std::move (n));
            }
        }
        else
        {
            // a row per band: kind, frequency, gain, Q, remove; in proportion to the body's width
            const float gaps = 4 * 4, unit = (right - x0 - gaps) / (90 + 78 + 72 + 58 + 26);
            const float wk = 90 * unit, wf = 78 * unit, wg = 72 * unit, wq = 58 * unit, wr = 26 * unit;
            const double nyquist = rate > 0 ? rate / 2 : eqFreqRange.hi;
            const double highest = std::min (eqFreqRange.hi, nyquist - (nyquist >= 1000 ? 10.0 : 1.0));
            auto send = [this, fx] (int band, recipe::EqBand b)
            {
                emit ({ "eq-band", band, fx, std::string (recipe::toString (b.kind)) + " " + num (b.freqHz) + " " + num (isPass (b.kind) ? 0.0 : b.gainDb) + " " + num (b.q) });
            };
            float y = 8;
            for (int j = 0; j < (int) e.bands.size(); ++j)
            {
                const auto b = e.bands[(std::size_t) j];
                const std::string id = "band-" + std::to_string (j) + "-";
                float x = x0;
                Cell k;
                k.type = Cell::Type::button;
                k.id = id + "kind";
                k.text = std::string (kindTitles[kindIndex (b.kind)]) + " \xe2\x96\xbe";
                k.bounds = { x, y, wk, 34 };
                k.parse = [] (const std::string& t) -> std::optional<double>
                {
                    const auto n = lowerAscii (trimmed (t));
                    for (int i = 0; i < 5; ++i)
                        if (n == recipe::toString (kinds[i]) || n == lowerAscii (kindTitles[i])) return (double) i;
                    return std::nullopt;
                };
                k.what = "a band kind";
                k.commit = [send, j, b] (double v) { auto x = b; x.kind = kinds[juce::jlimit (0, 4, (int) v)]; send (j, x); };
                k.click = [this, j, b, send]
                {
                    juce::PopupMenu m;
                    for (int i = 0; i < 5; ++i) m.addItem (i + 1, kindTitles[i], true, kinds[i] == b.kind);
                    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&paramBody),
                                     [safe = juce::Component::SafePointer<EditorWindowA> (this), j, b, send] (int r)
                                     {
                                         if (safe == nullptr || r <= 0) return;
                                         auto x = b;
                                         x.kind = kinds[r - 1];
                                         send (j, x);
                                     });
                };
                k.tooltip = "The band's kind: peak, low or high shelf, high- or low-pass (tg.eq.biquad/1).";
                cells.push_back (std::move (k));
                x += wk + 4;
                Cell f;
                f.type = Cell::Type::value;
                f.id = id + "freq";
                f.value = b.freqHz;
                f.bounds = { x, y, wf, 34 };
                f.format = freqText;
                f.drag = [highest] (double from, float dy)
                {
                    double v = juce::jlimit (eqFreqRange.lo, highest, from * std::pow (2.0, -dy / 48.0));   // an octave every 48 px
                    v = v < 100 ? std::round (v * 10) / 10 : v < 1000 ? std::round (v) : std::round (v / 10) * 10;
                    return juce::jlimit (eqFreqRange.lo, highest, v);
                };
                f.parse = [] (const std::string& t) -> std::optional<double>
                {
                    const auto v = typedNumber (t, { "khz", "hz", "k" });
                    if (! v) return std::nullopt;
                    return v->first * (v->second == "khz" || v->second == "k" ? 1000.0 : 1.0);
                };
                f.what = "a frequency (Hz or kHz)";
                f.commit = [send, j, b] (double v) { auto x = b; x.freqHz = v; send (j, x); };
                f.tooltip = "The band's frequency, 10 Hz to 30 kHz and below half the sample rate: drag (an octave every 48 px) or click to type.";
                cells.push_back (std::move (f));
                x += wf + 4;
                Cell gn;
                gn.type = Cell::Type::value;
                gn.id = id + "gain";
                gn.value = b.gainDb;
                gn.bounds = { x, y, wg, 34 };
                gn.unavailable = isPass (b.kind) ? kPassGain : std::string();
                gn.format = [] (double v) { return signedFixed (v, 1) + " dB"; };
                gn.drag = [] (double from, float dy) { return juce::jlimit (eqGainRange.lo, eqGainRange.hi, std::round ((from - dy * 0.1) * 10) / 10); };
                gn.parse = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "db" }); return v ? std::optional<double> (v->first) : std::nullopt; };
                gn.what = "a gain in dB";
                gn.commit = [send, j, b] (double v) { auto x = b; x.gainDb = v; send (j, x); };
                gn.tooltip = "The band's gain, \xe2\x88\x92" "36 to +36 dB: drag (0.1 dB a pixel) or click to type.";
                cells.push_back (std::move (gn));
                x += wg + 4;
                Cell q;
                q.type = Cell::Type::value;
                q.id = id + "q";
                q.value = b.q;
                q.bounds = { x, y, wq, 34 };
                q.format = [] (double v) { return "Q " + fixed (v, v < 10 ? 2 : 1); };
                q.drag = [] (double from, float dy) { return juce::jlimit (eqQRange.lo, eqQRange.hi, std::round (from * std::pow (2.0, -dy / 80.0) * 100) / 100); };
                q.parse = [] (const std::string& t) -> std::optional<double>
                {
                    auto x = lowerAscii (trimmed (t));
                    if (! x.empty() && x[0] == 'q') x = x.substr (1);
                    const auto v = typedNumber (x, {});
                    return v ? std::optional<double> (v->first) : std::nullopt;
                };
                q.what = "a Q";
                q.commit = [send, j, b] (double v) { auto x = b; x.q = v; send (j, x); };
                q.tooltip = "The band's Q, 0.05 to 40: drag or click to type.";
                cells.push_back (std::move (q));
                x += wq + 4;
                Cell rm;
                rm.type = Cell::Type::button;
                rm.id = id + "remove";
                rm.text = "\xe2\x88\x92";
                rm.bounds = { x, y, wr, 34 };
                rm.click = [this, fx, j] { emit ({ "eq-band-remove", j, fx, {} }); };
                rm.tooltip = "Remove this band.";
                cells.push_back (std::move (rm));
                y += 38;
            }
            Cell add;
            add.type = Cell::Type::add;
            add.id = "band-add";
            add.text = "+ Add band";
            add.bounds = { x0, y, right - x0, 34 };
            add.unavailable = e.bands.size() >= eqMaxBands ? kMaxBands : std::string();
            add.click = [send, n = (int) e.bands.size()] { send (n, recipe::EqBand {}); };   // the recipe's band: peak, 1 kHz, 0 dB, Q 0.707
            add.tooltip = "Add a band (peak, 1 kHz, 0 dB, Q 0.707).";
            cells.push_back (std::move (add));
        }
    }
    paramBody.setCells (std::move (cells), bar, stageStyle);
}

void EditorWindowA::showTime()
{
    const auto rack = geometry().rack;
    for (const auto& it : rackLayout (geometry()))
        if (it.kind == RackItem::time && akaiOn() && ! isCollapsed ("Time stretch"))
        {
            // the bottom first; when the rack is lower than the module, its top stays
            rackScroll += std::min (std::max (0.f, it.bounds.getBottom() + 8 - rack.getBottom()), std::max (0.f, it.bounds.getY() - 8 - rack.getY()));
            break;
        }
    layoutChildren();
    repaint();
}

void EditorWindowA::buildTime()
{
    using Cell = ParameterBody::Cell;
    std::vector<Cell> cells;
    const float x0 = 14, right = (float) timeControls.getWidth() - 10, bw = (right - x0 - 8) / 2, third = (right - x0 - 16) / 3;
    auto set = [this] (const std::string& what, double v) { emit ({ "time-set", 0, 0, what + " " + num (v) }); };
    static const char* const names[] = { "Classic", "Revised", "Hard" };
    static const char* const tips[] = { "Each cycle fades into the next over two thirds of its length.",
                                        "Each cycle starts, within a twentieth of its length, where its wave fits the last one best. Steady tones are often smoother.",
                                        "The cycles are put end to end: every join can click." };
    float y = 8;
    for (int i = 0; i < 3; ++i)
    {
        Cell c;
        c.type = Cell::Type::button;
        c.id = "time-mode-" + std::to_string (i);
        c.text = names[i];
        c.selected = i == model.akaiMode;
        c.bounds = { x0 + (float) i * (third + 8), y, third, 34 };
        c.click = [set, i] { set ("mode", i); };
        c.tooltip = tips[i];
        cells.push_back (std::move (c));
    }
    auto box = [&] (const char* id, const char* title, double value, int column)
    {
        Cell c;
        c.type = Cell::Type::big;
        c.id = id;
        c.label = title;
        c.value = value;
        c.bounds = { x0 + (float) column * (bw + 8), y, bw, 55.5f };
        return c;
    };
    auto tempo = [] (double v) { return v > 0 ? fixed (v, 1) + " BPM" : std::string ("\xe2\x80\x94"); };
    auto readTempo = [] (const std::string& t) -> std::optional<double> { const auto v = typedNumber (t, { "bpm" }); return v ? std::optional<double> (v->first) : std::nullopt; };
    y += 34 + 7;
    {
        // a drag stays where the length stays between a quarter and four times
        const double T = model.timeRatio > 0 ? model.timeRatio : 1;
        auto range = [] (double a, double b) { return std::make_pair (std::max (tempoRange.lo, a), std::max (std::max (tempoRange.lo, a), std::min (tempoRange.hi, b))); };
        auto f = box ("time-from", "Tempo from", model.tempoFrom, 0);
        const auto rf = model.tempoFrom > 0 ? range (model.tempoFrom * stretchRange.lo / T, model.tempoFrom * stretchRange.hi / T) : range (tempoRange.lo, tempoRange.hi);
        f.format = tempo;
        f.drag = [rf] (double from, float dy) { return juce::jlimit (rf.first, rf.second, std::round ((from - dy * 0.25) * 10) / 10); };
        f.parse = readTempo;
        f.what = "a tempo in BPM";
        f.commit = [set] (double v) { set ("from", v); };
        f.tooltip = "The tempo the sound has: drag, or click to type.";
        cells.push_back (std::move (f));
        auto t = box ("time-to", "Tempo to", model.tempoTo, 1);
        const auto rt = range (model.tempoTo * T / stretchRange.hi, model.tempoTo * T / stretchRange.lo);
        t.format = tempo;
        t.drag = [rt] (double from, float dy) { return juce::jlimit (rt.first, rt.second, std::round ((from - dy * 0.25) * 10) / 10); };
        t.parse = readTempo;
        t.what = "a tempo in BPM";
        t.commit = [set] (double v) { set ("to", v); };
        t.unavailable = model.tempoFrom > 0 ? std::string() : "Type the tempo the sound has now first (the box on the left), or set the length.";
        t.tooltip = "The tempo to hear it at: drag, or click to type.";
        cells.push_back (std::move (t));
    }
    y += 55.5f + 7;
    {
        auto l = box ("time-ratio", "Length", model.timeRatio, 0);
        l.format = [] (double v) { return "\xc3\x97" + fixed (v, 3); };
        l.drag = [] (double from, float dy) { return juce::jlimit (stretchRange.lo, stretchRange.hi, std::round (from * std::pow (2.0, -dy / 96.0) * 1000) / 1000); };
        l.parse = [] (const std::string& text) -> std::optional<double>
        {
            auto s = lowerAscii (trimmed (text));
            if (s.rfind ("\xc3\x97", 0) == 0) s = s.substr (2);
            else if (s.rfind ("x", 0) == 0) s = s.substr (1);
            const auto v = typedNumber (s, { "%" });
            return v ? std::optional<double> (v->second == "%" ? v->first / 100 : v->first) : std::nullopt;
        };
        l.what = "a length (\xc3\x97" "0.25 to \xc3\x97" "4, or in %)";
        l.commit = [set] (double v) { set ("ratio", v); };
        l.tooltip = "How long the sound gets, against the cropped sound after Repitch: \xc3\x97" "0.5 is half as long (double the tempo), \xc3\x97" "2 is twice as long (half the tempo). "
                    "\xc3\x97" "0.25 to \xc3\x97" "4: drag, or click to type. Above \xc3\x97" "1 the end can have gaps.";
        cells.push_back (std::move (l));
        auto c = box ("time-cycle", "Cycle", (double) model.akaiCycle, 1);
        c.format = [] (double v) { return fmtInt ((std::int64_t) std::llround (v)); };
        c.drag = [] (double from, float dy) { return juce::jlimit (cycleRange.lo, cycleRange.hi, std::round (from * std::pow (2.0, -dy / 64.0))); };
        c.parse = [] (const std::string& text) -> std::optional<double>
        {
            std::string s;
            for (char ch : text) if (ch != ',') s += ch;             // as it is shown: 1,000
            const auto v = typedNumber (s, { "samples" });
            return v && v->first == std::floor (v->first) ? std::optional<double> (v->first) : std::nullopt;
        };
        c.what = "a cycle length (20 to 2,000 samples)";
        c.commit = [set] (double v) { set ("cycle", v); };
        c.tooltip = "The length of a cycle, 20 to 2,000 samples, counted at 44.1 kHz. At other sample rates it lasts as long: 1,000 is always about 23 ms (2,177 samples at 96 kHz). "
                    "Very short cycles also move the pitch, bass first. Drag, or click to type.";
        cells.push_back (std::move (c));
    }
    y += 55.5f + 7;
    Cell s;
    s.type = Cell::Type::label;
    s.id = "time-seconds";
    s.selected = true;
    s.text = fixed (model.secondsBefore, 3) + " s \xe2\x86\x92 " + fixed (model.secondsAfter, 3) + " s";
    const float half = measureText (s.text, 15, Weight::bold) + 12;
    s.bounds = { x0, y, half, 21 };
    cells.push_back (std::move (s));
    Cell n;                                                          // Review 09: the limit is said where it applies, not only on hover
    n.type = Cell::Type::label;
    n.id = "time-note";
    n.text = "Pitch can change";
    n.bounds = { x0 + half, y, right - x0 - half, 21 };
    cells.push_back (std::move (n));
    timeControls.setCells (std::move (cells), Theme::colours().amber, false);
}

juce::Rectangle<float> EditorWindowA::refusalBounds (const Geometry& g) const
{
    const auto banner = bannerText();
    if (banner.empty()) return {};
    const float w = g.main.getWidth() - 24;
    const float textW = measureText (banner, 15, Weight::semibold);
    const int lines = juce::jlimit (1, 4, (int) std::ceil (textW / juce::jmax (1.f, w - 24)));
    return { g.main.getX() + 12, g.main.getY() + 40, w, 16 + (float) lines * lineHeight (15) };
}

void EditorWindowA::showRefusal (const std::vector<std::string>& reasons)
{
    std::string t;
    for (const auto& r : reasons) t += (t.empty() ? "" : "; ") + r;
    refusalText = t;
    hint = false;
    refusalRecipe = model.recipeId;
    const int gen = ++refusalGeneration;
    repaint();
    if (! t.empty() && juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        juce::Timer::callAfterDelay (10000, [safe = juce::Component::SafePointer<EditorWindowA> (this), gen]
        {
            if (safe != nullptr && safe->refusalGeneration == gen) { safe->refusalText.clear(); safe->repaint(); }
        });
}

void EditorWindowA::paintOverChildren (juce::Graphics& g)
{
    if (cover != nullptr) return;
    // PB: a refused edit's reason over the top of the waveform, in the warning colours (the warning chip's), 15 px
    const auto r = refusalBounds (geometry());
    if (r.isEmpty()) return;
    const auto& C = Theme::colours();
    g.setColour (C.warnBg);
    g.fillRoundedRectangle (r, 7.f);
    g.setColour (C.warnBorder);
    g.drawRoundedRectangle (r.reduced (0.5f), 7.f, 1.f);
    g.setColour (C.warnInk);
    g.setFont (Theme::font (15, Weight::semibold));
    g.drawFittedText (juce::String::fromUTF8 (bannerText().c_str()), r.reduced (12, 8).toNearestInt(), juce::Justification::centredLeft,
                      juce::jmax (1, (int) std::lround ((r.getHeight() - 16) / lineHeight (15))), 1.0f);
}

} // namespace sv::editor::gui
