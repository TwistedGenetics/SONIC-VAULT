#pragma once
// Save & Add in the sample editor (D-59 section 5, D-61; the approved mock-up version 3, steps 8 to 11): the section that took the place
// of "Save as new variation". A name, where to put it, one button, and what became of it, with the draggable tile below.
// It only shows and reports: the host plans, saves and knows the folders (EditorHost in the app). No database, no recipe here.
#include "EditorGui.h"

namespace sv::editor::gui {

/** Draws the picture of a folder, collection or project in a box; the host has the icons. Empty: a plain folder outline is drawn. */
using DrawIcon = std::function<void (juce::Graphics&, juce::Rectangle<float>)>;
void drawFolderOutline (juce::Graphics&, juce::Rectangle<float>, juce::Colour);

class SaveAndAddSection : public juce::Component
{
public:
    /** Where the edit goes. */
    struct Place { std::string name, path; bool isNew = false; DrawIcon icon; };
    struct State
    {
        std::optional<Place> place;                 // nothing: saved without a folder
        std::string note;                           // what pressing the button will do
        std::string unavailable;                    // why nothing can be saved now; the button is dimmed and this is shown
        /** What the last press did, until something is changed. */
        struct Done { std::string text; bool error = false, show = false, undo = false; };
        std::optional<Done> done;
    };
    explicit SaveAndAddSection (WavTile& tile);
    void setState (State s);
    const State& state() const { return shown; }
    /** The name field; setting it does not call onName. */
    void setName (const std::string& name);
    std::string name() const { return nameField.getText().toStdString(); }
    juce::TextEditor& nameEditor() { return nameField; }

    std::function<void (const std::string&)> onName;
    std::function<void()> onChoose, onClear, onSave, onShow, onUndo;

    UiButton& saveButton() { return save; }
    const UiButton& saveButton() const { return save; }
    UiButton& showButton() { return show; }
    UiButton& undoButton() { return undo; }
    UiButton& clearButton() { return clear; }
    /** The field "Add to", in this component: a click asks for the list. */
    juce::Component& placeField() { return field; }
    /** The height it needs, the tile included. */
    static constexpr int neededHeight = 400;

    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Field final : juce::Component, juce::SettableTooltipClient
    {
        std::function<void()> onClick;
        std::function<void (juce::Graphics&)> draw;
        Field();
        void paint (juce::Graphics& g) override { if (draw) draw (g); }
        void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && onClick) onClick(); }
        bool keyPressed (const juce::KeyPress&) override;
        void focusGained (FocusChangeType) override { repaint(); }
        void focusLost (FocusChangeType) override { repaint(); }
    };
    void paintField (juce::Graphics&);
    juce::Rectangle<float> noteArea() const;
    State shown;
    WavTile& tile;
    juce::TextEditor nameField;
    Field field;
    UiButton save { "Save as new sample", UiButton::Style::primary }, clear { "Clear", UiButton::Style::small };
    UiButton show { "Show it there", UiButton::Style::small }, undo { "Undo", UiButton::Style::small };
};

/** The searchable list of places (Groups with their dividers and nested folders, collections, pack projects, the ones used last), and the
    making of a folder from there. It lies over the editor; Escape or a click beside it closes it and changes nothing. */
class DestinationPicker : public juce::Component
{
public:
    struct Row
    {
        enum class Kind { heading, place, create, createDivider, message } kind = Kind::place;
        std::string text, detail;
        std::int64_t node = 0;                      // place: the one to add to. create: the divider the folder is made in
        DrawIcon icon;
    };
    DestinationPicker();
    ~DestinationPicker() override;
    /** The rows for what is typed ("" at first). */
    std::function<std::vector<Row> (const std::string& search)> rowsFor;
    std::function<void (std::int64_t node, const std::string& name, const std::string& path)> onPlace;
    /** parent 0: names holds a new divider and the folder in it; else one new folder in that divider. */
    std::function<void (std::int64_t parent, std::vector<std::string> names)> onCreate;
    std::function<void()> onClosed;

    void dismiss() { asking.reset(); close(); }
    void open();                                    // from the top, nothing typed, the keyboard on the search field
    const std::vector<Row>& rows() const { return list; }
    juce::TextEditor& searchField() { return search; }
    /** The name step (a new folder without a name typed yet): its fields. */
    bool asksForName() const { return asking != nullptr; }
    juce::TextEditor& folderNameField() { return folderName; }
    juce::TextEditor& dividerNameField() { return dividerName; }
    UiButton& createButton() { return create; }
    /** Row i's bounds here, whether or not it is scrolled into view (for tests: scrollTo first). */
    juce::Rectangle<int> rowBounds (int i) const;
    void scrollTo (int i);
    void choose (int i);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    static constexpr int rowHeight = 46, headingHeight = 30, preferredWidth = 400, preferredHeight = 470;
private:
    struct Keys final : juce::KeyListener { DestinationPicker* owner = nullptr; bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return owner->keyPressed (k); } } keys;
    struct Outside final : juce::MouseListener      // a press anywhere else closes it
    {
        DestinationPicker* owner = nullptr;
        void mouseDown (const juce::MouseEvent& e) override { if (e.eventComponent != owner && ! owner->isParentOf (e.eventComponent)) owner->dismiss(); }
    } outside;
    void read();
    void ask (const Row& row);
    void checkNames();
    void finishName();
    void close();
    void step (int by);
    static bool selectable (const Row& r) { return r.kind != Row::Kind::heading && r.kind != Row::Kind::message; }
    static int heightOf (const Row& r) { return selectable (r) ? rowHeight : headingHeight; }
    int listTop() const { return 62; }
    int contentHeight() const;
    int rowAt (juce::Point<int>) const;
    std::vector<Row> list;
    std::vector<int> tops;                          // each row's top in the list
    int hot = -1, scroll = 0;
    std::unique_ptr<Row> asking;
    juce::TextEditor search, folderName, dividerName;
    UiButton create { "Create", UiButton::Style::primary }, cancel { "Back" };
};

} // namespace sv::editor::gui
