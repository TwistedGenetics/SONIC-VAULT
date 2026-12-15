#include "Inspector.h"
#include "Organisation.h"
#include "SimilarPanel.h"
#include "LayoutMath.h"
#include "Widgets.h"
#include "sv/core/Util.h"
#include "sv/library/NameParser.h"

namespace sv::gui {

static const char* inspectorTabs[] = { "Info", "Analysis", "Similar", "Recipe" };

namespace {
std::optional<int> parseNote (const juce::String& text, bool c4)
{
    const auto s = text.trim();
    if (s.isEmpty()) return std::nullopt;
    if (s.containsOnly ("0123456789")) return juce::jlimit (0, 127, s.getIntValue());
    static const int pcs[] = { 9, 11, 0, 2, 4, 5, 7 };
    const auto c = juce::CharacterFunctions::toUpperCase (s[0]);
    if (c < 'A' || c > 'G') return std::nullopt;
    int pc = pcs[c - 'A'], i = 1;
    if (i < s.length() && s[i] == '#') { pc = (pc + 1) % 12; ++i; }
    else if (i < s.length() && s[i] == 'b') { pc = (pc + 11) % 12; ++i; }
    const auto rest = s.substring (i).trim();
    if (rest.isEmpty() || ! (rest.containsOnly ("-0123456789"))) return std::nullopt;
    return juce::jlimit (0, 127, (rest.getIntValue() + (c4 ? 1 : 2)) * 12 + pc);
}

std::string sourceLabel (const std::string& s)
{
    if (s == "user_override" || s == "user_confirmed") return "set by you";
    if (s == "filename") return "from name";
    if (s == "folder") return "from folder";
    if (s == "embedded") return "from file";
    if (s == "dsp") return "measured";
    return s;
}
} // namespace

// The scrolling content of the Info and Analysis tabs.
/** Metadata menu discoverability (final Phase 1 cycle): a compact, always-visible control beside an
    editable classification field that opens the same menu as a right-click on the field's name
    (Clear, Reset, Undo, Redo). Three dots in the text colour; a raised well on hover and focus. */
class FieldMenuButton final : public juce::Button
{
public:
    explicit FieldMenuButton (const juce::String& fieldName) : juce::Button ("Actions for " + fieldName)
    {
        setTooltip ("Clear, reset, undo or redo " + fieldName.toLowerCase() + " (also on right-click)");
        setTitle ("Actions for " + fieldName);
        setWantsKeyboardFocus (true);
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto& t = theme();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        if (over || down || hasKeyboardFocus (false))
        {
            g.setColour (t.colour (down ? C::line : C::raised));
            g.fillRoundedRectangle (r, 5.0f);
        }
        if (hasKeyboardFocus (false)) { g.setColour (t.colour (C::focus)); g.drawRoundedRectangle (r, 5.0f, 1.5f); }
        g.setColour (t.colour (over ? C::ink : C::ink2));
        const float cx = r.getCentreX(), cy = r.getCentreY(), d = 3.4f, gap = 6.0f;
        for (int k = -1; k <= 1; ++k) g.fillEllipse (cx + (float) k * gap - d / 2, cy - d / 2, d, d);
    }
};

class InfoContent final : public juce::Component, public juce::TooltipClient
{
public:
    explicit InfoContent (AppModel& m) : model (m)
    {
        const auto& t = theme();
        for (auto* e : { &root, &tempo, &key, &tags, &notes })
        {
            e->setFont (t.font (F::body));
            e->setColour (juce::TextEditor::backgroundColourId, t.colour (C::well));
            e->setColour (juce::TextEditor::outlineColourId, t.colour (C::line));
            e->setColour (juce::TextEditor::focusedOutlineColourId, t.colour (C::focus));
            e->setColour (juce::TextEditor::textColourId, t.colour (C::ink));
            e->setColour (juce::CaretComponent::caretColourId, t.colour (C::sel));
            e->setIndents (8, 4);
            e->setJustification (juce::Justification::centredLeft);
            addAndMakeVisible (*e);
            e->onReturnKey = [this, e] { commit (*e); };
            e->onFocusLost = [this, e] { commit (*e); };
        }
        notes.setMultiLine (true, true);
        notes.setReturnKeyStartsNewLine (true);
        notes.setJustification (juce::Justification::topLeft);
        root.setTextToShowWhenEmpty ("none", t.colour (C::ink3));
        tempo.setTextToShowWhenEmpty ("none", t.colour (C::ink3));
        key.setTextToShowWhenEmpty ("e.g. F# minor", t.colour (C::ink3));
        tags.setTextToShowWhenEmpty ("add tags, separated by commas", t.colour (C::ink3));
        notes.setTextToShowWhenEmpty ("notes", t.colour (C::ink3));
        for (auto& [field, b] : fieldButtons)
        {
            addAndMakeVisible (*b);
            const std::string f = field;
            b->onClick = [this, f] { if (auto* btn = buttonFor (f)) showFieldMenu (f, btn); };
        }
        category.setColour (juce::ComboBox::backgroundColourId, t.colour (C::well));
        category.setColour (juce::ComboBox::outlineColourId, t.colour (C::line));
        category.setColour (juce::ComboBox::textColourId, t.colour (C::ink));
        category.setColour (juce::ComboBox::arrowColourId, t.colour (C::ink2));
        for (auto& term : model.categoryChoices()) categoryIds.push_back (term.taxonId);
        // SV-R24: "Automatic" (reset), "No category" (cleared by you), or a category (set by you).
        category.onChange = [this]
        {
            if (updating || ! sampleId) return;
            const int sel = category.getSelectedId();
            using M = library::UserFieldState::Mode;
            const auto mode = d.fieldMode.count ("category") ? d.fieldMode.at ("category") : M::automatic;
            if (sel == categoryAutomaticId) { if (mode != M::automatic) model.resetField (*sampleId, "category"); return; }
            if (sel == categoryNoneId) { if (mode != M::cleared) model.clearField (*sampleId, "category"); return; }
            const int i = sel - 1;
            if (i >= 0 && i < (int) categoryIds.size() && (mode != M::manual || categoryIds[(size_t) i] != d.primaryTaxon))
                model.setPrimaryCategory (*sampleId, categoryIds[(size_t) i]);
        };
        addAndMakeVisible (category);

        // D-26 (approved): the content type, editable; "Automatic" follows the analysis.
        for (auto* c : { &typeBox })
        {
            c->setColour (juce::ComboBox::backgroundColourId, t.colour (C::well));
            c->setColour (juce::ComboBox::outlineColourId, t.colour (C::line));
            c->setColour (juce::ComboBox::textColourId, t.colour (C::ink));
            c->setColour (juce::ComboBox::arrowColourId, t.colour (C::ink2));
        }
        typeBox.onChange = [this]
        {
            if (updating || ! sampleId) return;
            const int i = typeBox.getSelectedId();
            if (i <= 0) return;
            std::optional<std::string> type;
            if (i >= 2 && i - 2 < (int) std::size (typeIds)) type = typeIds[i - 2];
            if (type != (d.contentTypeUser ? std::optional<std::string> (d.contentType) : std::nullopt))
                model.setUserContentType (*sampleId, type);
        };
        addAndMakeVisible (typeBox);
    }

    void setTab (int t) { tab = t; for (auto* c : getChildren()) c->setVisible (tab == 0 && sampleId.has_value()); layout(); repaint(); }

    void setSample (std::optional<std::int64_t> id)
    {
        sampleId = id;
        if (id) d = model.detail (*id);
        updating = true;
        const auto naming = model.c4IsMiddleC() ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
        if (! root.hasKeyboardFocus (true)) root.setText (d.row.rootMidi ? juce::String (midiNoteName (*d.row.rootMidi, naming)) : juce::String(), false);
        {
            // SV-R34: with a pitch class but no established octave the field stays empty (no root
            // note) and says which note the evidence gives: "F#, octave not known". A cleared root
            // note shows "none".
            using M = library::UserFieldState::Mode;
            static const char* pcNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const auto rm = d.fieldMode.count ("root_note") ? d.fieldMode.at ("root_note") : M::automatic;
            root.setTextToShowWhenEmpty (! d.row.rootMidi && d.pitchClass && rm == M::automatic
                                             ? juce::String (pcNames[((*d.pitchClass % 12) + 12) % 12]) + ", octave not known" : juce::String ("none"),
                                         theme().colour (C::ink3));
        }
        if (! tempo.hasKeyboardFocus (true)) tempo.setText (d.row.bpm ? juce::String (*d.row.bpm, *d.row.bpm == std::floor (*d.row.bpm) ? 0 : 1) : juce::String(), false);
        if (! key.hasKeyboardFocus (true)) key.setText (d.row.key ? juce::String (*d.row.key) : juce::String(), false);
        if (! tags.hasKeyboardFocus (true)) { juce::StringArray a; for (auto& s : d.tags) a.add (s); tags.setText (a.joinIntoString (", "), false); }
        if (! notes.hasKeyboardFocus (true)) notes.setText (d.notes, false);
        {
            using M = library::UserFieldState::Mode;
            const auto mode = d.fieldMode.count ("category") ? d.fieldMode.at ("category") : M::automatic;
            category.clear (juce::dontSendNotification);
            const auto autoText = d.automaticText.count ("category") ? d.automaticText.at ("category") : std::string();
            category.addItem ("Automatic: " + (autoText.empty() ? juce::String (library::isMusicContent (d.contentType) ? "none (music)" : "none")
                                                                : juce::String (autoText.substr (0, autoText.find (',')))), categoryAutomaticId);
            category.addItem ("No category", categoryNoneId);
            category.addSeparator();
            int id = 1;
            for (auto& term : model.categoryChoices()) category.addItem (juce::String::repeatedString ("   ", term.depth) + term.name, id++);
            int sel = categoryAutomaticId;
            if (mode == M::cleared) sel = categoryNoneId;
            else if (mode == M::manual) for (size_t i = 0; i < categoryIds.size(); ++i) if (categoryIds[i] == d.primaryTaxon) sel = (int) i + 1;
            category.setSelectedId (sel, juce::dontSendNotification);
        }
        typeBox.clear (juce::dontSendNotification);
        typeBox.addItem ("Automatic: " + typeName (d.contentTypeUser ? std::string() : d.contentType)
                             + (! d.contentTypeUser && d.contentType != "unknown" && ! d.contentType.empty() && d.contentTypeConfidence < 0.55 ? " (uncertain)" : ""), 1);
        for (int k = 0; k < (int) std::size (typeIds); ++k) typeBox.addItem (typeName (typeIds[k]), k + 2);
        int ts = 1;
        if (d.contentTypeUser) for (int k = 0; k < (int) std::size (typeIds); ++k) if (d.contentType == typeIds[k]) ts = k + 2;
        typeBox.setSelectedId (ts, juce::dontSendNotification);
        updating = false;
        setTab (tab);
    }

    void layout()
    {
        const auto& t = theme();
        const float w = (float) getWidth();
        float y = 0;
        if (! sampleId) { setSize (getWidth(), 200); return; }
        const auto hf = t.font (F::heading, Weight::bold);
        headingHeight = juce::jmax (24, wrappedHeight (juce::String (d.row.filename), hf, w));
        y += (float) headingHeight + 4 + 20 + 12;
        if (tab == 1)
        {
            y += (float) std::max<std::size_t> (1, d.measurements.size()) * 26.0f + 10;
            if (! d.stages.empty()) y += 34 + (float) d.stages.size() * 26.0f + 10;
            if (! d.suggestions.empty()) y += 34 + (float) d.suggestions.size() * 46.0f + 10;   // Stream D (D-51)
            setSize (getWidth(), (int) y);
            return;
        }
        if (tab != 0) { setSize (getWidth(), (int) y + 120); return; }
        if (! d.categoryEvidence.empty() || ! d.categoryResult.empty()) y += 10 + 24 + (float) d.categoryEvidence.size() * t.size (S::evidenceRowHeight) + 40 + 10;
        if (! d.tempoEvidence.empty()) y += 10 + 24 + (float) d.tempoEvidence.size() * t.size (S::evidenceRowHeight) + 40 + 10;
        // SV-R30: the warning box grows to fit its text at any inspector width (it used to be cut to two lines).
        warningHeight = d.warning ? std::max (44.0f, (float) wrappedWords (juce::String (*d.warning), t.font (F::evidence), w - 20) + 12) : 0.0f;
        if (d.warning) y += warningHeight + 10;
        kvTop = y;
        const float label = 120, ew = w - label;
        const int rowH = 40;
        auto place = [&] (juce::Component& c, int h) { c.setBounds ((int) label, (int) y + 4, (int) ew, std::min (h, 40) == 40 ? 32 : h - 8); y += (float) h; };
        // A classification field with its menu control at the right (32 x 32, 4 px from the field).
        constexpr int menuW = 32, menuGap = 4;
        auto placeWithMenu = [&] (juce::Component& c, const char* field)
        {
            c.setBounds ((int) label, (int) y + 4, (int) ew - menuW - menuGap, 32);
            if (auto* b = buttonFor (field)) b->setBounds ((int) label + (int) ew - menuW, (int) y + 4, menuW, 32);
            y += (float) rowH;
        };
        y += 28;                        // Format (text)
        placeWithMenu (category, "category");
        placeWithMenu (typeBox, "content_type");
        placeWithMenu (root, "root_note");
        placeWithMenu (tempo, "bpm");
        placeWithMenu (key, "key");
        y += 30;                        // Rating + favourite (painted)
        place (tags, rowH);
        place (notes, 70);
        y += 8 + 44;                    // Location
        setSize (getWidth(), (int) y + 10);
    }

    static int wrappedWords (const juce::String& s, const juce::Font& f, float w)
    {
        juce::AttributedString a;
        a.append (s, f);
        a.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl;
        tl.createLayout (a, w);
        return (int) std::ceil (tl.getHeight());
    }
    static int wrappedHeight (const juce::String& s, const juce::Font& f, float w)
    {
        juce::AttributedString a;
        a.append (s, f);
        a.setWordWrap (juce::AttributedString::byChar);
        juce::TextLayout tl;
        tl.createLayout (a, w);
        return (int) std::ceil (tl.getHeight());
    }

    void paint (juce::Graphics& g) override
    {
        const auto& t = theme();
        const float w = (float) getWidth();
        if (! sampleId)
        {
            g.setColour (t.colour (C::ink2));
            g.setFont (t.font (F::body));
            g.drawFittedText ("Select a sample to see what is known about it.", getLocalBounds().withHeight (60), juce::Justification::centredLeft, 2);
            return;
        }
        float y = 0;
        {
            juce::AttributedString a;
            a.append (juce::String (d.row.filename), t.font (F::heading, Weight::bold), t.colour (C::ink));
            a.setWordWrap (juce::AttributedString::byChar);
            juce::TextLayout tl;
            tl.createLayout (a, w);
            tl.draw (g, { 0, y, w, (float) headingHeight });
            y += (float) headingHeight + 4;
        }
        g.setColour (t.colour (C::ink2));
        g.setFont (t.font (F::secondary));
        g.drawText (juce::String (d.breadcrumb), juce::Rectangle<float> (0, y, w, 20), juce::Justification::centredLeft, true);
        y += 20 + 12;

        if (tab == 1)
        {
            for (auto& [k, v] : d.measurements)
            {
                g.setColour (t.colour (C::ink2)); g.setFont (t.font (F::body));
                g.drawText (juce::String (k), juce::Rectangle<float> (0, y, 150, 26), juce::Justification::centredLeft);
                g.setColour (t.colour (C::ink));
                g.drawText (juce::String (v), juce::Rectangle<float> (150, y, w - 150, 26), juce::Justification::centredLeft, true);
                y += 26;
            }
            if (d.measurements.empty()) { g.setColour (t.colour (C::ink2)); g.drawText ("Not analysed yet.", juce::Rectangle<float> (0, y, w, 26), juce::Justification::centredLeft); y += 26; }
            if (! d.stages.empty())
            {
                // SV-R22: which method produced each result, and whether it is current.
                y += 10;
                g.setColour (t.colour (C::ink3));
                g.setFont (t.font (F::secondary, Weight::semibold));
                g.drawText ("Measured with", juce::Rectangle<float> (0, y, w, 24), juce::Justification::centredLeft);
                y += 34;
                for (auto& [k, v] : d.stages)
                {
                    g.setColour (t.colour (C::ink2)); g.setFont (t.font (F::body));
                    g.drawText (juce::String (k), juce::Rectangle<float> (0, y, 150, 26), juce::Justification::centredLeft, true);
                    const bool stale = v.rfind ("outdated", 0) == 0 || v.rfind ("queued", 0) == 0 || v.rfind ("failed", 0) == 0;
                    g.setColour (stale ? t.colour (C::amber) : t.colour (C::ink));
                    g.drawText (juce::String (v), juce::Rectangle<float> (150, y, w - 150, 26), juce::Justification::centredLeft, true);
                    y += 26;
                }
            }
            if (! d.suggestions.empty())
            {
                // Stream D (D-51): values suggested by the analysis, with the method and its raw score. They are
                // never applied; yours and the automatic values above are unchanged.
                y += 10;
                g.setColour (t.colour (C::ink3));
                g.setFont (t.font (F::secondary, Weight::semibold));
                g.drawText ("Suggested from the audio (not applied)", juce::Rectangle<float> (0, y, w, 24), juce::Justification::centredLeft);
                y += 34;
                for (const auto& sg : d.suggestions)
                {
                    g.setColour (t.colour (C::ink2)); g.setFont (t.font (F::body));
                    g.drawText (juce::String (sg.label), juce::Rectangle<float> (0, y, 150, 24), juce::Justification::centredLeft, true);
                    g.setColour (t.colour (C::ink));
                    g.drawText (juce::String (sg.value), juce::Rectangle<float> (150, y, w - 150, 24), juce::Justification::centredLeft, true);
                    g.setColour (sg.stale ? t.colour (C::amber) : t.colour (C::ink2)); g.setFont (t.font (F::secondary));
                    g.drawText (juce::String (sg.meta), juce::Rectangle<float> (150, y + 22, w - 150, 20), juce::Justification::centredLeft, true);
                    y += 46;
                }
            }
            return;
        }
        if (tab == 2 || tab == 3)
        {
            g.setColour (t.colour (C::ink2));
            g.setFont (t.font (F::body));
            g.drawFittedText (tab == 2 ? "Select a sample to see its duplicates and similar sounds."   // the Similar tab's panel normally covers this
                                       : juce::String::fromUTF8 ("Originals have no recipe. Edited versions (virtual samples, each with its own recipe) are made in the sample editor: "
                                                                 "Edit \xE2\x80\xBA Open in Sample Editor (\xE2\x8C\x98" "E)."),
                              juce::Rectangle<int> (0, (int) y, (int) w, 100), juce::Justification::topLeft, 5);
            return;
        }

        auto evidenceBox = [&] (const char* title, const std::vector<Evidence>& rows, const std::string& result, const std::string& right, juce::Colour rightColour)
        {
            const float rh = t.size (S::evidenceRowHeight);
            const float h = 10 + 24 + (float) rows.size() * rh + 40;
            auto box = juce::Rectangle<float> (0, y, w, h);
            g.setColour (t.colour (C::well));
            g.fillRoundedRectangle (box, t.size (S::evidenceRadius));
            auto in = box.reduced (12, 10);
            g.setColour (t.colour (C::ink3));
            g.setFont (t.font (F::secondary, Weight::semibold));
            g.drawText (title, in.removeFromTop (22), juce::Justification::centredLeft);
            in.removeFromTop (2);
            for (auto& e : rows)
            {
                auto r = in.removeFromTop (rh);
                g.setColour (t.colour (C::ink));
                g.setFont (t.font (F::evidence));
                g.drawText (juce::String (e.label), r.removeFromLeft (t.size (S::evidenceLabelWidth)), juce::Justification::centredLeft);
                auto val = r.removeFromRight (t.size (S::evidenceValueWidth));
                g.setColour (t.colour (C::ink2));
                g.drawText (juce::String (e.value), val, juce::Justification::centredRight);
                auto bar = r.reduced (8, 0).withSizeKeepingCentre (r.getWidth() - 16, 8);
                g.setColour (t.colour (C::raised));
                g.fillRoundedRectangle (bar, 4);
                g.setColour (e.colour);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, e.confidence)), 4);
            }
            in.removeFromTop (6);
            g.setColour (t.colour (C::line));
            g.fillRect (in.getX(), in.getY(), in.getWidth(), 1.0f);
            auto res = in.withTrimmedTop (8);
            // SV-R17: the result never runs under the figure on the right (layout::resultRow).
            const juce::String resultText (result.empty() ? std::string ("not known") : result);
            const auto rf = t.font (F::result, Weight::bold), ff = t.font (F::body, Weight::bold);
            const auto row = layout::resultRow (res.getX(), res.getWidth(), 62.0f, textWidth (rf, resultText),
                                                right.empty() ? 0.0f : textWidth (ff, juce::String (right)) + 2.0f);
            g.setColour (t.colour (C::ink));
            g.setFont (t.font (F::body));
            g.drawText ("Result", juce::Rectangle<float> (row.label.x, res.getY(), row.label.w, res.getHeight()), juce::Justification::centredLeft);
            g.setFont (rf);
            g.drawFittedText (resultText, juce::Rectangle<float> (row.result.x, res.getY(), row.result.w, res.getHeight()).toNearestInt(),
                              juce::Justification::centredLeft, 1, 0.8f);
            g.setColour (rightColour);
            g.setFont (ff);
            g.drawText (juce::String (right), juce::Rectangle<float> (row.right.x, res.getY(), row.right.w, res.getHeight()), juce::Justification::centredRight);
            y += h + 10;
        };
        if (! d.categoryEvidence.empty() || ! d.categoryResult.empty())
            evidenceBox ("Category evidence", d.categoryEvidence, d.categoryResult,
                         d.categoryConfidence ? std::to_string ((int) std::lround (*d.categoryConfidence * 100)) + " %" : "", t.colour (C::sel));
        if (! d.tempoEvidence.empty())
            evidenceBox ("Tempo evidence", d.tempoEvidence, d.tempoResult, d.tempoAlternative, t.colour (C::ink2));
        if (d.warning)
        {
            auto box = juce::Rectangle<float> (0, y, w, warningHeight);
            g.setColour (t.colour (C::warnBg)); g.fillRoundedRectangle (box, 8);
            g.setColour (t.colour (C::warnBorder)); g.drawRoundedRectangle (box.reduced (0.5f), 8, 1);
            g.setColour (t.colour (C::warnInk)); g.setFont (t.font (F::evidence));
            // V-1 (approved): wrapped at full width, never squeezed; SV-R30: every line shown, as many as
            // the text needs at this width.
            juce::AttributedString a;
            a.append (juce::String (*d.warning), t.font (F::evidence), t.colour (C::warnInk));
            a.setWordWrap (juce::AttributedString::byWord);
            a.setJustification (juce::Justification::centredLeft);
            juce::TextLayout tl;
            tl.createLayout (a, w - 20);
            tl.draw (g, box.reduced (10, 6));
            y += warningHeight + 10;
        }
        // Key / value rows.
        y = kvTop;
        auto kv = [&] (const juce::String& k, float h, const std::string& source = {})
        {
            g.setColour (t.colour (C::ink2)); g.setFont (t.font (F::body));
            if (source.empty()) { g.drawText (k, juce::Rectangle<float> (0, y, 120, std::min (h, 40.0f)), juce::Justification::centredLeft); return; }
            g.drawText (k, juce::Rectangle<float> (0, y + 2, 120, 20), juce::Justification::centredLeft);
            g.setColour (t.colour (C::ink3)); g.setFont (t.font (F::label));
            g.drawText (juce::String (source), juce::Rectangle<float> (0, y + 21, 118, 16), juce::Justification::centredLeft);
        };
        kv ("Format", 28);
        g.setColour (t.colour (C::ink)); g.setFont (t.font (F::body));
        g.drawText (juce::String (d.formatText), juce::Rectangle<float> (120, y, w - 120, 28), juce::Justification::centredLeft, true);
        y += 28;
        auto src = [&] (const char* key) { auto it = d.attributeSource.find (key); return it == d.attributeSource.end() ? std::string() : sourceLabel (it->second); };
        // SV-R24: yours, "none" set by you, or automatic; a Reset link when the value is yours.
        resetAreas.clear();
        fieldRows.clear();
        auto provenance = [&] (const char* field, const std::string& automaticLabel) -> std::string
        {
            using M = library::UserFieldState::Mode;
            fieldRows[field] = { 0, y, 118, 40 };   // right-click: Clear, Reset, Undo, Redo
            const auto it = d.fieldMode.find (field);
            const auto mode = it == d.fieldMode.end() ? M::automatic : it->second;
            if (mode == M::automatic) return automaticLabel;
            const std::string label = mode == M::cleared ? "none, set by you" : "set by you";
            // "Reset" sits at the right of the field name's line, inside the label column.
            const float rw = textWidth (t.font (F::label, Weight::semibold), "Reset") + 2;
            resetAreas[field] = { 116 - rw, y + 2, rw, 20 };
            return label;
        };
        auto resetLink = [&] (const char* field)
        {
            const auto it = resetAreas.find (field);
            if (it == resetAreas.end()) return;
            g.setColour (t.colour (C::sel)); g.setFont (t.font (F::label, Weight::semibold));
            g.drawText ("Reset", it->second, juce::Justification::centredRight);
        };
        kv ("Category", 40, provenance ("category", d.categoryResult.empty() || d.categoryEvidence.empty() ? std::string()
                                                    : "from " + juce::String (d.categoryEvidence.front().label).toLowerCase().toStdString())); resetLink ("category"); y += 40;
        // SV-R33: confirmed (set by you), automatic, or automatic but uncertain (weak evidence, such
        // as length alone).
        kv ("Type", 40, provenance ("content_type", d.contentType.empty() ? std::string ("not yet classified")
                                                    : d.contentType != "unknown" && d.contentTypeConfidence < 0.55 ? std::string ("uncertain")
                                                    : std::string ("automatic"))); resetLink ("content_type"); y += 40;
        kv ("Root note", 40, provenance ("root_note", src ("root_note"))); resetLink ("root_note"); y += 40;
        kv ("Tempo", 40, provenance ("bpm", src ("bpm"))); resetLink ("bpm"); y += 40;
        kv ("Key", 40, provenance ("key", src ("key"))); resetLink ("key"); y += 40;
        kv ("Rating", 30);
        ratingArea = { 120, y + 8, 88, 14 };
        drawStars (g, ratingArea, d.row.rating, t.colour (C::gold), t.colour (C::gold));
        heartArea = { 230, y + 7, 16, 15 };
        drawHeart (g, heartArea, d.row.favourite, d.row.favourite ? t.colour (C::coral) : t.colour (C::ink2));
        g.setColour (t.colour (C::ink2)); g.setFont (t.font (F::secondary));
        g.drawText (d.row.favourite ? "Favourite" : "Add to favourites", juce::Rectangle<float> (252, y, w - 252, 30), juce::Justification::centredLeft);
        y += 30;
        kv ("Tags", 40); y += 40;
        kv ("Notes", 70); y += 70;
        y += 8;
        kv ("Location", 22);
        g.setColour (t.colour (C::ink)); g.setFont (t.font (F::secondary));
        g.drawFittedText (juce::String (d.absolutePath), juce::Rectangle<int> (120, (int) y + 2, (int) w - 120, 40), juce::Justification::topLeft, 2);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! sampleId || tab != 0 || ! e.mods.isPopupMenu()) return;
        for (auto& [field, area] : fieldRows)
            if (area.contains (e.position)) { showFieldMenu (field); return; }
    }

    /** SV-R24 (round 6): the four actions on a classification field, distinct and explicit. Clear sets
        "none, set by you"; Reset returns to the automatic value; Undo and Redo name the edit. */
    void showFieldMenu (const std::string& field, juce::Component* target = nullptr)
    {
        using M = library::UserFieldState::Mode;
        const auto it = d.fieldMode.find (field);
        const auto mode = it == d.fieldMode.end() ? M::automatic : it->second;
        const auto at = d.automaticText.find (field);
        const juce::String automatic = at == d.automaticText.end() || at->second.empty() ? juce::String ("no automatic value") : juce::String (at->second);
        juce::PopupMenu m;
        m.addItem (1, "Clear: set to none", mode != M::cleared);
        m.addItem (2, "Reset to automatic (" + automatic + ")", mode != M::automatic);
        m.addSeparator();
        m.addItem (3, model.canUndo() ? juce::String ("Undo " + model.undoLabel()) : juce::String ("Undo"), model.canUndo());
        m.addItem (4, model.canRedo() ? juce::String ("Redo " + model.redoLabel()) : juce::String ("Redo"), model.canRedo());
        const auto id = *sampleId;
        juce::Component::SafePointer<InfoContent> safe (this);
        m.showMenuAsync (target != nullptr ? juce::PopupMenu::Options().withTargetComponent (target) : juce::PopupMenu::Options(), [safe, id, field] (int r)
        {
            if (! safe || r == 0) return;
            auto& model = safe->model;
            if (r == 1) model.clearField (id, field);
            else if (r == 2) model.resetField (id, field);
            else if (r == 3) model.undo();
            else if (r == 4) model.redo();
        });
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! sampleId || tab != 0 || e.mods.isPopupMenu()) return;
        for (auto& [field, area] : resetAreas)
            if (area.expanded (3).contains (e.position)) { model.resetField (*sampleId, field); return; }
        if (ratingArea.expanded (2).contains (e.position))
        {
            const int stars = juce::jlimit (0, 5, (int) ((e.position.x - ratingArea.getX()) / (ratingArea.getHeight() + 1)) + 1);
            model.setRating (*sampleId, stars == d.row.rating ? 0 : stars);
        }
        else if (heartArea.expanded (4).contains (e.position)) model.toggleFavourite (*sampleId);
    }

    void resized() override { layout(); }

    juce::String getTooltip() override
    {
        const auto p = getMouseXYRelative().toFloat();
        for (auto& [field, area] : resetAreas)
            if (area.expanded (3).contains (p))
            {
                const auto it = d.automaticText.find (field);
                return "Reset to automatic: " + (it == d.automaticText.end() || it->second.empty() ? juce::String ("no automatic value") : juce::String (it->second));
            }
        for (auto& [field, area] : fieldRows)
            if (area.contains (p)) return "Right-click here, or use the three-dot control beside the field, for Clear (set to none), Reset to automatic, Undo and Redo";
        return {};
    }

private:
    void commit (juce::TextEditor& e)
    {
        if (updating || ! sampleId) return;
        const auto id = *sampleId;
        const auto text = e.getText().trim();
        if (&e == &root)
        {
            const auto current = d.row.rootMidi;
            const auto parsed = parseNote (text, model.c4IsMiddleC());
            if (text.isNotEmpty() && ! parsed) { root.setText (current ? juce::String (midiNoteName (*current, model.c4IsMiddleC() ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC)) : "", false); return; }
            if (parsed != current) model.setUserNumber (id, "root_note", parsed ? std::optional<double> (*parsed) : std::nullopt);
        }
        else if (&e == &tempo)
        {
            const std::optional<double> v = text.isEmpty() ? std::nullopt : std::optional<double> (text.getDoubleValue());
            if (v && (*v < 20 || *v > 400)) { tempo.setText (d.row.bpm ? juce::String (*d.row.bpm) : "", false); return; }
            if (v != d.row.bpm) model.setUserNumber (id, "bpm", v);
        }
        else if (&e == &key)
        {
            const std::optional<std::string> v = text.isEmpty() ? std::nullopt : std::optional<std::string> (text.toStdString());
            if (v != d.row.key) model.setUserText (id, "key", v);
        }
        else if (&e == &tags)
        {
            std::vector<std::string> v;
            for (auto& s : juce::StringArray::fromTokens (text, ",", "")) if (s.trim().isNotEmpty()) v.push_back (s.trim().toStdString());
            if (v != d.tags) model.setTags (id, v);
        }
        else if (&e == &notes && text.toStdString() != d.notes) model.setNotes (id, text.toStdString());
    }

    AppModel& model;
    std::optional<std::int64_t> sampleId;
    Detail d;
    int tab = 0, headingHeight = 24;
    float kvTop = 0;
    bool updating = false;
    juce::Rectangle<float> ratingArea, heartArea;
    float warningHeight = 0;
    std::map<std::string, juce::Rectangle<float>> resetAreas;        // SV-R24: "Reset" links per field
    std::map<std::string, juce::Rectangle<float>> fieldRows;         // SV-R24: label areas with the field menu
    static constexpr int categoryAutomaticId = 100000, categoryNoneId = 100001;
    juce::TextEditor root, tempo, key, tags, notes;
    std::vector<std::pair<std::string, std::unique_ptr<FieldMenuButton>>> fieldButtons = [] {
        std::vector<std::pair<std::string, std::unique_ptr<FieldMenuButton>>> v;
        for (auto [f, n] : { std::pair<const char*, const char*> { "category", "Category" }, { "content_type", "Type" }, { "root_note", "Root note" },
                             { "bpm", "Tempo" }, { "key", "Key" } })
            v.emplace_back (f, std::make_unique<FieldMenuButton> (n));
        return v;
    }();
    FieldMenuButton* buttonFor (const std::string& f) { for (auto& [k, b] : fieldButtons) if (k == f) return b.get(); return nullptr; }
    juce::ComboBox category, typeBox;
    static constexpr const char* typeIds[] = { "one_shot", "loop", "break", "multisample", "track", "dj_mix", "long_recording", "unknown" };
    static juce::String typeName (const std::string& t)
    {
        if (t.empty()) return "not yet classified";
        if (t == "one_shot") return "One-shot";
        if (t == "dj_mix") return "DJ mix";
        if (t == "long_recording") return "Long recording";
        if (t == "multisample") return "Multisample";
        if (t == "unknown") return "Unknown";
        auto s = juce::String (t);
        return s.substring (0, 1).toUpperCase() + s.substring (1);
    }
    std::vector<std::int64_t> categoryIds;
};

Inspector::Inspector (AppModel& m) : model (m), content (std::make_unique<InfoContent> (m)), nodeView (std::make_unique<NodeInspector> (m)),
                                     virtualView (std::make_unique<VirtualInspector> (m)),
                                      similarView (std::make_unique<SimilarPanel> (m))
{
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, theme().colour (C::scrollThumb));
    addAndMakeVisible (viewport);
    addChildComponent (*nodeView);
    addChildComponent (*virtualView);
    addChildComponent (*similarView);
}

Inspector::~Inspector() = default;

// Stream B (component 9): with an organisation node shown, its tab comes first and Phase 1's four follow.
int Inspector::tabCount() const { return nodeView->hasNode() ? 5 : 4; }
juce::String Inspector::tabLabel (int i) const
{
    if (nodeView->hasNode()) return i == 0 ? nodeView->tabName() : juce::String (inspectorTabs[i - 1]);
    return inspectorTabs[i];
}

juce::Rectangle<float> Inspector::tabArea (int i) const
{
    const auto& t = theme();
    const auto f = t.font (F::body, Weight::medium);
    float x = t.size (S::inspectorPadding);
    for (int k = 0; k < i; ++k) x += textWidth (f, tabLabel (k)) + 16;
    return { x, 0, textWidth (f, tabLabel (i)), t.size (S::inspectorTabsHeight) };
}

void Inspector::resized()
{
    const auto& t = theme();
    viewport.setBounds (getLocalBounds().withTrimmedTop (t.px (S::inspectorTabsHeight) + 12).withTrimmedLeft (t.px (S::inspectorPadding)).withTrimmedRight (4));
    nodeView->setBounds (viewport.getBounds().withTrimmedRight (t.px (S::inspectorPadding) - 4));
    virtualView->setBounds (nodeView->getBounds());
    similarView->setBounds (viewport.getBounds());
    content->setSize (viewport.getWidth() - t.px (S::inspectorPadding) + 4, content->getHeight());
    content->layout();
}

void Inspector::updateFromModel()
{
    content->setSample (model.selectedId());
    content->setTab (tab);
    nodeView->update();
    // A newly opened node shows its own tab first (screens 01 and 07); selecting samples keeps the tab.
    const auto node = nodeView->hasNode() ? model.source().nodeId : 0;
    if (node != shownNode) { shownNode = node; nodeTabOn = node > 0; }
    if (! nodeView->hasNode()) nodeTabOn = false;
    nodeView->setVisible (nodeTabOn);
    // Stream B (D-51, AV-7): a selected virtual sample's Info tab is its own (Phase 1's is for catalogue samples).
    virtualView->update();
    const bool virtualInfo = ! nodeTabOn && tab == 0 && virtualView->hasVirtual();
    virtualView->setVisible (virtualInfo);
    // Stream E: the Similar tab shows its own panel; it follows the selection only while shown
    const bool similarOn = ! nodeTabOn && tab == 2;
    if (similarOn) similarView->setSample (model.selectedId());
    similarView->setVisible (similarOn);
    viewport.setVisible (! nodeTabOn && ! virtualInfo && ! similarOn);
    resized();
    repaint();
}

void Inspector::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    const float th = t.size (S::inspectorTabsHeight);
    g.setColour (t.colour (C::line));
    g.fillRect (0.0f, th - 1, (float) getWidth(), 1.0f);
    const int offset = nodeView->hasNode() ? 1 : 0;
    for (int i = 0; i < tabCount(); ++i)
    {
        auto r = tabArea (i);
        const bool on = offset == 1 && i == 0 ? nodeTabOn : ! nodeTabOn && i - offset == tab;
        g.setColour (on ? t.colour (C::ink) : t.colour (C::ink2));
        g.setFont (t.font (F::body, Weight::medium));
        g.drawText (tabLabel (i), r, juce::Justification::centred);
        if (on) { g.setColour (t.colour (C::sel)); g.fillRect (r.getX(), th - 3, r.getWidth(), 3.0f); }
    }
}

void Inspector::mouseUp (const juce::MouseEvent& e)
{
    const int offset = nodeView->hasNode() ? 1 : 0;
    for (int i = 0; i < tabCount(); ++i)
        if (tabArea (i).contains (e.position))
        {
            if (offset == 1 && i == 0) { nodeTabOn = true; updateFromModel(); return; }
            setTab (i - offset);
            return;
        }
}

void Inspector::scrollToEnd()
{
    updateFromModel();
    viewport.setViewPosition (0, std::max (0, content->getHeight() - viewport.getHeight()));
}

} // namespace sv::gui
