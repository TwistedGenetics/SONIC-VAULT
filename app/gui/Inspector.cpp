#include "Inspector.h"
#include "NoteEntry.h"
#include "Organisation.h"
#include "SearchCombo.h"
#include "SimilarPanel.h"
#include "LayoutMath.h"
#include "StallMonitor.h"
#include "Widgets.h"
#include "sv/core/Util.h"
#include "sv/library/NameParser.h"

namespace sv::gui {

static const char* inspectorTabs[] = { "Info", "Analysis", "Similar", "Recipe" };

namespace {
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
            e->onEscapeKey = [this, e] { edited = nullptr; rootProblem.clear(); showStored (*e); layout(); repaint(); };
            e->onTextChange = [this, e] { if (! updating) edited = e; if (e == &root && ! rootProblem.empty()) { rootProblem.clear(); layout(); repaint(); } };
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
        category.recentWanted = [] (int id) { return id < categoryAutomaticId; };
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

    juce::String shownName() const { return sampleId ? juce::String (d.row.filename) : juce::String(); }
    void setSample (std::optional<std::int64_t> id)
    {
        // SV-BETA-018: text typed for one sample and not yet confirmed belongs to that sample. When the selection moves
        // on while the field still has the focus, it is saved there, and the field then shows the new sample.
        const bool other = id != sampleId;
        const auto leaving = sampleId;
        const auto pending = edited;
        const auto pendingText = pending != nullptr ? pending->getText().trim() : juce::String();
        const Detail before = other && pending != nullptr ? d : Detail();
        if (other) { edited = nullptr; rootProblem.clear(); }
        sampleId = id;
        if (id) d = model.detail (*id);
        updating = true;
        auto keep = [other] (const juce::TextEditor& e) { return ! other && e.hasKeyboardFocus (true); };
        const auto naming = model.c4IsMiddleC() ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
        if (! keep (root) && rootProblem.empty()) root.setText (d.row.rootMidi ? juce::String (midiNoteName (*d.row.rootMidi, naming)) : juce::String(), false);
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
        if (! keep (tempo)) tempo.setText (d.row.bpm ? juce::String (*d.row.bpm, *d.row.bpm == std::floor (*d.row.bpm) ? 0 : 1) : juce::String(), false);
        if (! keep (key)) key.setText (d.row.key ? juce::String (*d.row.key) : juce::String(), false);
        if (! keep (tags)) { juce::StringArray a; for (auto& s : d.tags) a.add (s); tags.setText (a.joinIntoString (", "), false); }
        if (! keep (notes)) notes.setText (d.notes, false);
        {
            using M = library::UserFieldState::Mode;
            const auto mode = d.fieldMode.count ("category") ? d.fieldMode.at ("category") : M::automatic;
            const auto autoText = d.automaticText.count ("category") ? d.automaticText.at ("category") : std::string();
            // SV-BETA-017: a list to type in; an entry is found by its name or its short word ("fx").
            std::vector<menusearch::Entry> list {
                { categoryAutomaticId, "Automatic: " + (autoText.empty() ? std::string (library::isMusicContent (d.contentType) ? "none (music)" : "none") : autoText.substr (0, autoText.find (','))), 0, {}, false },
                { categoryNoneId, "No category", 0, {}, false } };
            int entry = 1;
            for (auto& term : model.categoryChoices())
                list.push_back ({ entry, term.name, term.depth, { term.slug.substr (term.slug.rfind ('.') + 1) }, entry++ == 1 });
            category.setEntries (std::move (list));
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
        if (other && pending != nullptr && leaving) commitText (*pending, pendingText, *leaving, before);
    }

    /** SV-BETA-008: a row's height: label and value, then what it is based on, wrapped, never cut. */
    float reviewRowHeight (const Detail::ReviewRow& r) const { return 24.0f + (float) wrappedWords (juce::String::fromUTF8 (metaOf (r).c_str()), theme().font (F::secondary), (float) getWidth() - 24) + 8.0f; }
    static std::string metaOf (const Detail::ReviewRow& r) { return r.meta + (r.rejected ? "; rejected by you" : ""); }
    float reviewBoxHeight (const std::vector<Detail::ReviewRow>& rows) const
    {
        float h = 10 + 24 + 6;
        for (const auto& r : rows) h += reviewRowHeight (r);
        return h;
    }
    /** Self-test: each button as painted (field, "Accept" or "Reject", row label). */
    struct ReviewButton { juce::Rectangle<float> area; bool accept = true; Detail::ReviewRow row; };
    const std::vector<ReviewButton>& buttons() const { return reviewButtons; }
    juce::TextEditor& rootField() { return root; }
    SearchCombo& categoryBox() { return category; }
    const std::string& rootMessage() const { return rootProblem; }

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
            if (d.measurements.empty()) y += 26;
            for (auto& [k, v] : d.measurements) y += pairHeight (v);
            y += 10;
            if (! d.stages.empty()) { y += 34 + 10; for (auto& [k, v] : d.stages) y += pairHeight (v); }
            if (! d.suggestions.empty()) { y += 34 + 10; for (const auto& sg : d.suggestions) y += suggestionHeight (sg); }   // Stream D (D-51)
            setSize (getWidth(), (int) y);
            return;
        }
        if (tab != 0) { setSize (getWidth(), (int) y + 120); return; }
        if (! d.categoryEvidence.empty() || ! d.categoryResult.empty()) y += 10 + 24 + (float) d.categoryEvidence.size() * t.size (S::evidenceRowHeight) + 40 + 10;
        if (! d.tempoEvidence.empty()) y += 10 + 24 + (float) d.tempoEvidence.size() * t.size (S::evidenceRowHeight) + 40 + 10;
        if (! d.rootReview.empty()) y += reviewBoxHeight (d.rootReview) + 10;
        if (! d.suggestionReview.empty()) y += reviewBoxHeight (d.suggestionReview) + 10;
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
        formatHeight = std::max (28.0f, (float) wrappedWords (juce::String::fromUTF8 (d.formatText.c_str()), t.font (F::body), ew) + 6);
        y += formatHeight;              // Format (text)
        placeWithMenu (category, "category");
        placeWithMenu (typeBox, "content_type");
        placeWithMenu (root, "root_note");
        rootProblemHeight = rootProblem.empty() ? 0.0f : (float) wrappedWords (juce::String (rootProblem), t.font (F::secondary), ew) + 8.0f;
        y += rootProblemHeight;
        placeWithMenu (tempo, "bpm");
        placeWithMenu (key, "key");
        y += 30;                        // Rating + favourite (painted)
        place (tags, rowH);
        place (notes, 70);
        locationHeight = std::max (40.0f, (float) wrappedHeight (juce::String::fromUTF8 (d.absolutePath.c_str()), t.font (F::secondary), ew) + 4);
        y += 8 + locationHeight + 4;    // Location
        setSize (getWidth(), (int) y + 10);
    }

    // D-57 section 5: a long value takes the lines it needs; nothing is cut off.
    float pairHeight (const std::string& v) const { return std::max (26.0f, (float) wrappedWords (juce::String::fromUTF8 (v.c_str()), theme().font (F::body), (float) getWidth() - 150) + 6); }
    float suggestionHeight (const Detail::SuggestionRow& sg) const
    { return pairHeight (sg.value) + (float) wrappedWords (juce::String::fromUTF8 (sg.meta.c_str()), theme().font (F::secondary), (float) getWidth() - 150) + 4; }
    static void drawWrapped (juce::Graphics& g, const std::string& s, const juce::Font& f, juce::Colour c, juce::Rectangle<float> r, juce::AttributedString::WordWrap wrap = juce::AttributedString::byWord)
    {
        juce::AttributedString a;
        a.append (juce::String::fromUTF8 (s.c_str()), f, c);
        a.setWordWrap (wrap);
        juce::TextLayout tl;
        tl.createLayout (a, r.getWidth());
        tl.draw (g, r);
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
                drawWrapped (g, v, t.font (F::body), t.colour (C::ink), { 150, y + 3, w - 150, pairHeight (v) });
                y += pairHeight (v);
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
                    drawWrapped (g, v, t.font (F::body), stale ? t.colour (C::amber) : t.colour (C::ink), { 150, y + 3, w - 150, pairHeight (v) });
                    y += pairHeight (v);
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
                    drawWrapped (g, sg.value, t.font (F::body), t.colour (C::ink), { 150, y + 2, w - 150, pairHeight (sg.value) });
                    drawWrapped (g, sg.meta, t.font (F::secondary), sg.stale ? t.colour (C::amber) : t.colour (C::ink2), { 150, y + pairHeight (sg.value) - 3, w - 150, suggestionHeight (sg) });
                    y += suggestionHeight (sg);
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
        // SV-BETA-008: evidence by source, each with what can be done about it.
        reviewButtons.clear();
        auto reviewBox = [&] (const char* title, const std::vector<Detail::ReviewRow>& rows)
        {
            if (rows.empty()) return;
            const float h = reviewBoxHeight (rows);
            g.setColour (t.colour (C::well));
            g.fillRoundedRectangle ({ 0, y, w, h }, t.size (S::evidenceRadius));
            g.setColour (t.colour (C::ink3)); g.setFont (t.font (F::secondary, Weight::semibold));
            g.drawText (title, juce::Rectangle<float> (12, y + 10, w - 24, 22), juce::Justification::centredLeft);
            float ry = y + 10 + 24;
            for (const auto& r : rows)
            {
                float right = w - 12;
                const auto bf = t.font (F::secondary, Weight::semibold);
                auto button = [&] (const char* text, bool accept)
                {
                    const float bw = textWidth (bf, text) + 14;
                    const juce::Rectangle<float> area (right - bw, ry, bw, 22);
                    g.setColour (t.colour (accept ? C::sel : C::line));
                    if (accept) g.fillRoundedRectangle (area, 5); else g.drawRoundedRectangle (area.reduced (0.5f), 5, 1);
                    g.setColour (t.colour (accept ? C::selInk : C::ink)); g.setFont (bf);
                    g.drawText (text, area, juce::Justification::centred);
                    reviewButtons.push_back ({ area, accept, r });
                    right -= bw + 6;
                };
                if (r.suggestion && ! r.rejected) button ("Reject", false);
                if (r.canAccept) button ("Accept", true);
                g.setColour (t.colour (C::ink2)); g.setFont (t.font (F::evidence));
                g.drawText (juce::String (r.label), juce::Rectangle<float> (12, ry, 76, 22), juce::Justification::centredLeft);
                g.setColour (t.colour (r.rejected ? C::ink3 : C::ink)); g.setFont (t.font (F::evidence, Weight::semibold));
                g.drawFittedText (juce::String::fromUTF8 (r.value.c_str()), juce::Rectangle<float> (88, ry, right - 90, 22).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
                juce::AttributedString a;
                a.append (juce::String::fromUTF8 (metaOf (r).c_str()), t.font (F::secondary), t.colour (C::ink2));
                a.setWordWrap (juce::AttributedString::byWord);
                juce::TextLayout tl;
                tl.createLayout (a, w - 24);
                tl.draw (g, { 12, ry + 24, w - 24, tl.getHeight() + 2 });
                ry += reviewRowHeight (r);
            }
            y += h + 10;
        };
        reviewBox ("Root note evidence", d.rootReview);
        reviewBox ("Suggested from the audio (not applied)", d.suggestionReview);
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
        drawWrapped (g, d.formatText, t.font (F::body), t.colour (C::ink), { 120, y + 4, w - 120, formatHeight });
        y += formatHeight;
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
        if (! rootProblem.empty())
        {
            juce::AttributedString a;
            a.append (juce::String (rootProblem), t.font (F::secondary), t.colour (C::amber));
            a.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout tl;
            tl.createLayout (a, w - 120);
            tl.draw (g, { 120, y, w - 120, rootProblemHeight });
            y += rootProblemHeight;
        }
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
        drawWrapped (g, d.absolutePath, t.font (F::secondary), t.colour (C::ink), { 120, y + 2, w - 120, locationHeight }, juce::AttributedString::byChar);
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
        for (const auto& b : reviewButtons)
            if (b.area.expanded (2).contains (e.position))
            {
                const auto row = b.row;                  // the list is made again by the edit
                const auto id = *sampleId;
                if (b.accept) { rootProblem.clear(); model.acceptReview (id, row); } else model.rejectReview (id, row);
                return;
            }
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
        edited = nullptr;
        const Detail now = d;                     // the edit loads the sample again
        commitText (e, e.getText().trim(), id, now);
    }

    /** The stored value in a field again (Escape). */
    void showStored (juce::TextEditor& e)
    {
        const auto naming = model.c4IsMiddleC() ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
        if (&e == &root) root.setText (d.row.rootMidi ? juce::String (midiNoteName (*d.row.rootMidi, naming)) : juce::String(), false);
        else if (&e == &tempo) tempo.setText (d.row.bpm ? juce::String (*d.row.bpm, *d.row.bpm == std::floor (*d.row.bpm) ? 0 : 1) : juce::String(), false);
        else if (&e == &key) key.setText (d.row.key ? juce::String (*d.row.key) : juce::String(), false);
        else if (&e == &tags) { juce::StringArray a; for (auto& s : d.tags) a.add (s); tags.setText (a.joinIntoString (", "), false); }
        else if (&e == &notes) notes.setText (d.notes, false);
    }

    /** Saves `text` for sample `id`, whose details were `d`. */
    void commitText (juce::TextEditor& e, const juce::String& text, std::int64_t id, const Detail& d)
    {
        if (&e == &root)
        {
            const auto current = d.row.rootMidi;
            const auto entry = noteentry::parse (text.toStdString(), model.c4IsMiddleC());
            if (! entry.problem.empty())
            {
                // SV-BETA-018: never refused in silence. The text stays, with the reason under it.
                if (sampleId == id) { rootProblem = entry.problem; layout(); repaint(); }
                return;
            }
            rootProblem.clear();
            if (entry.midi != current) model.setUserNumber (id, "root_note", entry.midi ? std::optional<double> (*entry.midi) : std::nullopt);
            else { layout(); repaint(); }
        }
        else if (&e == &tempo)
        {
            const std::optional<double> v = text.isEmpty() ? std::nullopt : std::optional<double> (text.getDoubleValue());
            if (v && (*v < 20 || *v > 400)) { if (sampleId == id) showStored (tempo); return; }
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
    SearchCombo category;                       // SV-BETA-017
    juce::ComboBox typeBox;
    juce::TextEditor* edited = nullptr;         // changed since the last save (SV-BETA-018)
    std::string rootProblem;                    // why the typed root note was not saved
    float rootProblemHeight = 0, formatHeight = 28, locationHeight = 40;
    mutable std::vector<ReviewButton> reviewButtons;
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
    // A newly opened node shows its own tab first (screens 01 and 07). A sample chosen in it shows that sample, in the tab
    // used last (the owner, D-61: the panel "will update if i click a sample"); the Folder tab pressed by hand stays till then.
    const auto node = nodeView->hasNode() ? model.source().nodeId : 0;
    if (node != shownNode) { shownNode = node; nodeTabOn = node > 0; }
    if (const auto last = model.lastChoice(); last.serial != seenChoice) { seenChoice = last.serial; nodeTabOn = last.folder && node > 0; }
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
    StallScope drawing ("draw the information");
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
            if (offset == 1 && i == 0) { showFolderTab(); return; }
            setTab (i - offset);
            return;
        }
}

juce::String Inspector::shownSampleName() const
{
    if (virtualView->isVisible()) return virtualView->shownName();
    return viewport.isVisible() ? content->shownName() : juce::String();
}

juce::TextEditor& Inspector::rootField() { return content->rootField(); }
SearchCombo& Inspector::categoryBox() { return content->categoryBox(); }
std::string Inspector::rootMessage() const { return content->rootMessage(); }
bool Inspector::pressReview (const std::string& label, bool accept)
{
    // As a click does, on the button as last painted.
    content->createComponentSnapshot (content->getLocalBounds(), true, 1.0f);
    for (const auto& b : content->buttons())
        if (b.accept == accept && b.row.label == label && content->getLocalBounds().toFloat().contains (b.area))
        {
            const auto row = b.row;
            if (const auto id = model.selectedId()) { if (accept) model.acceptReview (*id, row); else model.rejectReview (*id, row); return true; }
        }
    return false;
}

void Inspector::scrollToEnd()
{
    updateFromModel();
    viewport.setViewPosition (0, std::max (0, content->getHeight() - viewport.getHeight()));
}

} // namespace sv::gui
