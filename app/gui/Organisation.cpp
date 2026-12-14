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
#include <cmath>
#include <map>
#include <set>

namespace sv::gui {

namespace {
constexpr int dlgW = 1180, dlgH = 800, headerH = 56, footerH = 64, rightW = 400;
constexpr int padX = 22, padTop = 18, labelW = 120, colGap = 14, fieldH = 34, ruleGap = 8, rulePitch = fieldH + ruleGap;
constexpr int fieldW1 = 170, fieldW2 = 150, removeW = 34;
const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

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
    juce::Colour fill = primaryStyle ? t.colour (C::sel) : t.colour (C::raised);
    if (remove) fill = juce::Colours::transparentBlack;
    if (on && down) fill = primaryStyle ? fill.darker (0.15f) : t.colour (C::line);
    else if (on && over) fill = primaryStyle ? fill.brighter (0.08f) : remove ? t.colour (C::raised) : fill.brighter (0.06f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 7);
    g.setColour (primaryStyle ? t.colour (C::sel) : t.colour (C::line));
    g.drawRoundedRectangle (r, 7, 1);
    const auto ink = ! on ? t.colour (C::ink3) : primaryStyle ? t.colour (C::selInk) : t.colour (C::ink);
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

// ---- preview -----------------------------------------------------------------------------------------
SmartPreview computeSmartPreview (db::Database& db, const search::SmartQuery& q, std::size_t rows)
{
    SmartPreview p;
    const auto vocab = library::Vocabulary::load (db);
    search::Engine engine (db, vocab);
    const auto compiled = search::compile (q, db, vocab);
    if (! compiled.ok()) { p.problem = compiled.problems.front(); return p; }
    std::map<std::int64_t, std::string> offlineLibraries;
    for (auto& l : library::listLibraries (db))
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

SmartFolderEditor::SmartFolderEditor (AppModel& m, Setup s) : model (m), setup (std::move (s)), base (setup.query), colour (setup.colour)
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
    libraries = library::listLibraries (model.database());

    styleEditor (name, true);
    name.setText (utf8 (setup.name), false);
    name.onTextChange = [this] { error.clear(); repaint(); };
    name.onReturnKey = [this] { commit(); };
    addAndMakeVisible (name);

    // Where it goes: the top level, or a group, folder or song project (the kinds that can hold one).
    styleCombo (parent);
    parent.addItem ("Top level", 1);
    parentIds.push_back (std::nullopt);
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
            parent.addItem (utf8 (text), (int) parentIds.size());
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
    editor->onClose = [editor] { juce::MessageManager::callAsync ([editor] { delete editor; }); };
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
        const auto& vocab = model.vocabulary();
        const auto parsed = search::parseQueryText (vocab, text);
        auto slugOf = [&] (std::int64_t id) { for (auto& term : vocab.all()) if (term.taxonId == id) return term.slug; return std::string(); };
        s.query.text = parsed.query.text;
        for (auto id : parsed.query.categories) if (auto slug = slugOf (id); ! slug.empty()) s.query.categories.push_back (slug);
        for (auto id : parsed.query.genres) if (auto slug = slugOf (id); ! slug.empty()) s.query.genres.push_back (slug);
        s.query.bpmMin = parsed.query.bpmMin;
        s.query.bpmMax = parsed.query.bpmMax;
        s.query.pitchClass = parsed.query.pitchClass;
        s.query.minRating = parsed.query.minRating;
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
    // Interim until the colour and icon popover (screen 03) is built: the approved token colours.
    const auto& t = theme();
    const std::pair<const char*, C> swatches[] = { { "Teal", C::sel }, { "Amber", C::amber }, { "Coral", C::coral }, { "Violet", C::violet }, { "Sky", C::sky }, { "Gold", C::gold } };
    juce::PopupMenu menu;
    menu.addSectionHeader ("Colour");
    menu.addItem (1, "No colour", true, ! colour.has_value());
    for (int i = 0; i < 6; ++i)
    {
        const auto hex = "#" + t.colour (swatches[i].second).toDisplayString (false).toStdString();
        menu.addColouredItem (i + 2, swatches[i].first, t.colour (swatches[i].second), true, colour && juce::String (*colour).equalsIgnoreCase (juce::String (hex)));
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&colourButton), [this, swatches] (int r)
    {
        if (r <= 0) return;
        if (r == 1) { colour.reset(); colourButton.iconTint.reset(); }
        else
        {
            const auto c = theme().colour (swatches[r - 2].second);
            colour = "#" + c.toDisplayString (false).toStdString();
            colourButton.iconTint = c;
        }
        colourButton.repaint();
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
    model.startBackgroundJob ([file = model.databaseFile(), q, gen, mine, self]
    {
        SmartPreview p;
        try
        {
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            p = computeSmartPreview (*conn, q);
        }
        catch (const std::exception& e) { p.problem = std::string ("the count could not be made (") + e.what() + ")"; }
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
        if (! model.updateSmartFolder (*setup.existing, n, where, q, colour, why)) { error = why; repaint(); return; }
    }
    else
    {
        auto id = model.createSmartFolder (n, where, q, colour, why);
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

void SmartFolderEditor::resized()
{
    const auto d = dialogBounds();
    const int lx = d.getX() + padX, fx = lx + labelW + colGap;
    const int leftRight = d.getRight() - rightW - padX;
    const int y0 = d.getY() + headerH + padTop;
    name.setBounds (fx, y0, leftRight - fx, fieldH);
    parent.setBounds (fx, y0 + fieldH + 12, 290, fieldH);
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
    const juce::String note = q.match == search::SmartQuery::Match::any
        ? "A smart folder is a saved search shown in the sidebar. With \"any\", it holds every sample that matches at least one rule, and updates as your libraries change."
        : "A smart folder is a saved search shown in the sidebar. It always gives the same results as this search, and updates as your libraries change.";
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
        g.drawText ("counting\xE2\x80\xA6", juce::Rectangle<float> (rx + textWidth (t.fontPx (28, Weight::bold), big) + 10, y, 120, 34), juce::Justification::centredLeft);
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
