#pragma once
// Save & Add in the sample editor (D-59 section 5, D-61; the approved mock-up version 3, steps 8 to 11): the section that took the place
// of "Save as new variation". A name, where to put it, one button, and what became of it, with the draggable tile below.
// It only shows and reports: the host plans, saves and knows the folders (EditorHost in the app). No database, no recipe here.
#include "EditorGui.h"
#include <map>
#include <optional>
#include <utility>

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

/** The chooser of the place for the edit (D-61, D-62): the tree as Groups shows it (dividers, folders one below the other, chevrons, own icons and
    colours), the places used last above it, Collections and Pack projects as sections that open and close, a search, and a plus on every row
    that can hold folders. It chooses and plans only: a new folder is a name here until the edit is saved, and "Select destination" hands the
    choice to the section. Escape, Cancel, the cross or a click beside it change nothing. It lies over the editor. */
class DestinationPicker : public juce::Component, public juce::TooltipClient, private juce::ScrollBar::Listener
{
public:
    struct Row
    {
        enum class Kind { heading, section, place, create, createDivider, message } kind = Kind::place;
        std::string text, detail;
        std::int64_t node = 0;                      // place: this node. create: the one the folder is made in. section: a number of its own, below 0
        DrawIcon icon;
        int depth = 0;                              // 0: beside the tree (used last, headings, sections); 1: at the top of a tree; what is inside follows, deeper
        bool divider = false;                       // holds folders only and cannot be chosen; at depth 1 drawn as Groups draws a divider
        bool canAdd = false;                        // a folder can be made in it: it has a plus
        bool open = true;                           // when the list opens; from then on the person's
        std::string path;                           // in full, the row itself included
        std::optional<juce::Colour> colour;         // a divider's own
        int match = 0;                              // how well it has the words searched for; 0: only on the way to one that has
        int planned = 0;                            // set here: the nth of the new folders, not made yet
        bool hasChildren = false;                   // set here
    };
    /** A place: a node, or new folders one inside the other below `parent` (0: the first is a new divider). Neither: nothing. */
    struct Choice
    {
        std::int64_t node = 0, parent = 0;
        std::vector<std::string> names;
        bool none() const { return node == 0 && names.empty(); }
    };
    DestinationPicker();
    ~DestinationPicker() override;
    /** The rows for what is typed ("" at first): every row, those in closed folders too, each before what is inside it. */
    std::function<std::vector<Row> (const std::string& search)> rowsFor;
    std::function<Choice()> current;                // what is chosen when the list opens
    /** Why such folders cannot be made; empty when they can. */
    std::function<std::string (std::int64_t parent, const std::vector<std::string>& names)> refuse;
    std::function<void (std::int64_t node, const std::string& name, const std::string& path)> onPlace;
    /** parent 0: names begins with a new divider; else new folders in that node, each inside the one before. Nothing is made yet. */
    std::function<void (std::int64_t parent, std::vector<std::string> names)> onCreate;
    std::function<void()> onClosed;
    DrawIcon folderIcon, dividerIcon;               // of what is only planned

    void dismiss() { asking.reset(); close(); }
    /** open(), below this part of the editor's window: inside the window, and inside the display where the window is larger than that. */
    void openBelow (juce::Rectangle<int> field);
    /** A self-test that stands for a smaller display (SV_SELFTEST_DISPLAY) sets the part of it that windows can use; else the system's. */
    static std::optional<juce::Rectangle<int>> displayForSelfTest;
    void open();                                    // nothing typed, the keyboard on the search field, the present place in view
    /** Asks for the name of a new folder in that node; named, it is the place at once, and Back closes the list. */
    void askIn (std::int64_t node);
    /** What is shown now, without what lies in closed folders. */
    const std::vector<Row>& rows() const { return list; }
    juce::TextEditor& searchField() { return search; }
    /** The name step: its fields. */
    bool asksForName() const { return asking != nullptr; }
    juce::TextEditor& folderNameField() { return folderName; }
    juce::TextEditor& dividerNameField() { return dividerName; }
    UiButton& createButton() { return create; }
    UiButton& selectButton() { return select; }
    UiButton& cancelButton() { return leave; }
    /** The highlighted destination, in full; empty when nothing is chosen. */
    const std::string& chosenPath() const { return chosen.path; }
    bool isChosen (const Row& r) const;
    int cursor() const { return hot; }
    /** Row i's bounds here, whether or not it is scrolled into view (for tests: scrollTo first), and those of its plus and its chevron. */
    juce::Rectangle<int> rowBounds (int i) const;
    juce::Rectangle<int> plusBounds (int i) const;
    juce::Rectangle<int> chevronBounds (int i) const;
    juce::Rectangle<int> listArea() const;
    bool isOpen (const Row& r) const;
    void scrollTo (int i);
    /** As a click on row i: a folder is chosen, a divider or section opens or closes, "New..." asks for a name. */
    void choose (int i);
    void addIn (int i);                             // as a click on its plus
    void accept();                                  // as "Select destination"

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;
    void visibilityChanged() override;
    void parentSizeChanged() override;
    static constexpr int preferredWidth = 460, preferredHeight = 640;
private:
    struct Keys final : juce::KeyListener { DestinationPicker* owner = nullptr; bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return owner->keyPressed (k); } } keys;
    struct Outside final : juce::MouseListener      // a press anywhere else closes it
    {
        DestinationPicker* owner = nullptr;
        void mouseDown (const juce::MouseEvent& e) override { if (e.eventComponent != owner && ! owner->isParentOf (e.eventComponent)) owner->dismiss(); }
    } outside;
    /** Unseen, over all of the window the chooser lies in, right behind it: a press beside the chooser closes it and presses nothing else (D-63). */
    struct Shade final : juce::Component { Shade() { setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); setAccessible (false); } } shade;
    /** The sections (Collections, Pack projects) the person opened or closed in any editor, until the app is quit (D-63, R06-06). Not stored. */
    static std::map<std::int64_t, bool>& sectionsOpened();
    struct Asking { bool divider = false, atOnce = false; std::int64_t parent = 0; std::vector<std::string> before; std::string where; };
    struct Chosen { std::int64_t node = 0; int planned = 0; std::string name, path; };
    enum class Part { none, row, chevron, plus, cross };
    void read();                                    // the rows, from the host, for what is typed
    void insertPlanned();
    void show();                                    // those not in closed folders
    void typed();
    void mark (const Row& r);                       // chooses it, if it can hold samples
    void toggle (int i);
    void reveal (int indexInAll);
    void ask (Asking a, const std::string& name);
    void checkNames();
    void finishName();
    bool plan (std::int64_t parent, std::vector<std::string> names, bool atOnce);
    void back();
    void close();
    void step (int by);
    void keepInView (float wanted);
    void scrollBarMoved (juce::ScrollBar*, double start) override { if (scroll != (float) start) { scroll = (float) start; repaint(); } }
    static bool selectable (const Row& r) { return r.kind != Row::Kind::heading && r.kind != Row::Kind::message; }
    static bool holds (const Row& r) { return r.kind == Row::Kind::place && ! r.divider; }
    static int heightOf (const Row& r);
    float indentOf (const Row& r) const;
    int contentHeight() const;
    int rowAt (juce::Point<int>) const;
    std::pair<int, Part> partAt (juce::Point<int>) const;
    juce::Rectangle<int> crossBounds() const { return { getWidth() - 42, 8, 30, 30 }; }
    juce::Rectangle<int> footer() const { return getLocalBounds().removeFromBottom (footerHeight); }
    void paintRow (juce::Graphics&, int i);
    void paintFooter (juce::Graphics&);
    bool searching() const { return search.getText().trim().isNotEmpty(); }
    static constexpr int titleHeight = 44, listTop = titleHeight + 48, footerHeight = 116, barWidth = 12;
    std::vector<Row> all, list;                     // as the host gave them with what is planned; and what is shown
    std::vector<int> from, tops;                    // each shown row's index in `all`, and its top in the list
    std::map<std::int64_t, bool> opened;            // what is open or closed here otherwise than the host said: not stored, Groups keeps its own
    juce::String readFor;                           // what was typed when `all` was read
    std::int64_t planParent = 0;
    std::vector<std::string> planNames;             // new folders, one inside the other: names, until the edit is saved
    Chosen chosen, before;                          // before: what was chosen when the search began
    bool wasSearching = false, picked = false;
    int hot = -1;                                   // the row of the keyboard
    std::pair<int, Part> over { -1, Part::none }, pressed { -1, Part::none };
    float scroll = 0;
    std::unique_ptr<Asking> asking;
    std::string problem;                            // why the name typed cannot be used
    juce::ScrollBar bar { true };
    juce::TextEditor search, folderName, dividerName;
    UiButton create { "Create", UiButton::Style::primary }, cancel { "Back" };
    UiButton select { "Select destination", UiButton::Style::primary }, leave { "Cancel" };
};

} // namespace sv::editor::gui
