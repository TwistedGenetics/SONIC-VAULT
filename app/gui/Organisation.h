#pragma once
// Library organisation dialogues (Stream B, D-34 and D-42; design/organisation/png). This file belongs to
// Stream B (GUI implementation plan §1). Screen 05: the smart folder editor, with the All or Any choice
// the owner decided for smart folders (D-38).
#include "AppModel.h"
#include "Theme.h"
#include "sv/search/SmartQuery.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <optional>
#include <vector>

namespace sv::gui {

/** The approved button (`.btn` in design/organisation/src/org.css): raised fill, 1 px line border, 7 px
    corners, 15 px semibold text, an optional 16 px icon; `primary` is the teal action button. */
class OrgButton final : public juce::Button
{
public:
    OrgButton (const juce::String& text, std::string iconKey = {}, bool primary = false);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    int idealWidth() const;
    bool remove = false;          // the rule row's remove button: a 34 px square with an × (screen 05)
    std::optional<juce::Colour> iconTint;   // the colour button shows the chosen colour
private:
    std::string icon;
    bool primaryStyle;
};

/** Live result of a smart folder's rules: the number of samples, how many are on offline libraries,
    and the first rows in the folder's order (screen 05's right-hand column). */
struct SmartPreview
{
    std::int64_t count = 0, offline = 0;
    std::vector<std::string> offlineLibraries;
    std::vector<search::Row> first;
    std::string problem;              // a rule that cannot be applied in this database
};
SmartPreview computeSmartPreview (db::Database& db, const search::SmartQuery& q, std::size_t rows = 8);

/** Screen 05: a dialogue over the main window (scrim, 1180 x 800, as drawn). Name, where it goes, colour;
    the rules (category, tempo, root note, genre, minimum rating, words, where); whether a sample must
    match all of them or any of them (D-38); the same rules as the search bar's chips; a live count and
    preview computed off the message thread (SV-R26). Creating or saving goes through the Organiser:
    each change is one undo step; nothing is copied or moved. */
class SmartFolderEditor final : public juce::Component, private juce::Timer, private juce::FocusChangeListener
{
public:
    struct Setup
    {
        std::optional<std::int64_t> existing;      // edit this smart folder; nothing = a new one
        std::optional<std::int64_t> parent;        // where a new one goes (nothing = the top level)
        std::string name;
        search::SmartQuery query;
        std::optional<std::string> colour;
    };
    SmartFolderEditor (AppModel& model, Setup setup);
    ~SmartFolderEditor() override;

    /** Opens the editor over `owner` (the main window's content), sized to it. */
    static SmartFolderEditor* show (juce::Component& owner, AppModel& model, Setup setup);
    /** A new smart folder in `parent`, its rules taken from the current search (or one empty rule). */
    static Setup forNew (AppModel& model, std::optional<std::int64_t> parent);
    /** The editor for an existing smart folder (its stored rules), or nothing when it cannot be read. */
    static std::optional<Setup> forExisting (AppModel& model, std::int64_t node);

    /** The rules as the controls show them. */
    search::SmartQuery query() const;
    void setMatch (search::SmartQuery::Match m);
    /** Screenshots: compute the preview at once on the message thread, and draw the name field as focused. */
    void setSynchronousPreview (bool on) { synchronous = on; refreshPreview(); }
    void setNameFocusDrawn (bool on) { nameFocusDrawn = on; repaint(); }
    /** Adds a rule row by its field's name ("Category", "Tempo", "Root note", "Genre", "Rating", "Words",
        "Where"), as the Add rule menu does (screenshots draw a "Where: All libraries" row). */
    void addRuleRow (const juce::String& field);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void()> onClose;

private:
    enum class Field { category, tempo, note, genre, rating, words, where };
    struct Rule;
    class StarField;

    void timerCallback() override;
    void globalFocusChanged (juce::Component*) override { repaint(); }   // the field frames show the focus
    void addRule (Field f);
    void setRuleField (Rule& r, Field f);
    void loadRules (const search::SmartQuery& q);
    void rulesChanged();
    void refreshPreview();
    void layoutRules();
    void addRulesFromCurrentSearch();
    void chooseColour();
    void commit();
    void close();
    juce::Rectangle<int> dialogBounds() const;
    juce::Rectangle<float> fieldFrame (const juce::Component& c) const;

    AppModel& model;
    Setup setup;
    search::SmartQuery base;                       // rules this editor does not show are kept as they were
    std::vector<std::unique_ptr<Rule>> rules;
    juce::TextEditor name;
    juce::ComboBox parent, match;
    std::vector<std::optional<std::int64_t>> parentIds;
    OrgButton colourButton { juce::String::fromUTF8 ("Colour and icon\xE2\x80\xA6"), "ui.smart" };
    OrgButton addRuleButton { "Add rule", "ui.plus" }, fromSearchButton { "Add rule from current search" };
    OrgButton openAsSearch { "Open as search", "ui.search" }, cancel { "Cancel" }, create { "Create smart folder", {}, true };
    std::optional<std::string> colour;
    std::vector<std::pair<std::string, std::string>> categories, genres;   // slug, label
    std::vector<library::LibraryRow> libraries;
    SmartPreview preview;
    bool previewPending = true, synchronous = false, nameFocusDrawn = false;
    std::shared_ptr<std::atomic<int>> generation = std::make_shared<std::atomic<int>> (0);
    std::string error;
    int rulesTop = 0, rulesBottom = 0;
};

} // namespace sv::gui
