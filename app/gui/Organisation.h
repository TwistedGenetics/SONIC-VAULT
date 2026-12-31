#pragma once
// Library organisation dialogues (Stream B, D-34 and D-42; design/organisation/png). This file belongs to
// Stream B (GUI implementation plan §1). Screen 05: the smart folder editor, with the All or Any choice
// the owner decided for smart folders (D-38).
#include "AppModel.h"
#include "Theme.h"
#include "sv/search/SmartQuery.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include <filesystem>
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
    bool dangerStyle = false;               // `.btn.danger`: coral border and text on a dark red fill
    void focusGained (FocusChangeType how) override { byTab = how == focusChangedByTabKey; juce::Button::focusGained (how); }      // D-63
private:
    bool byTab = false;                     // the keyboard was moved here with Tab: the frame says so
    std::string icon;
    bool primaryStyle;
};

/** An in-window menu drawn as the approved screens draw menus (`.menu` in org.css: raised panel, 1 px line,
    9 px corners, 32 px items with a 16 px icon and a right-aligned shortcut, the selection colour under
    the pointer, separators, section labels, the one-click colour row, a note). In the window rather than
    a separate menu window, so it is drawn exactly as specified and appears in screenshots. Screen 02 (the
    context menu) and screen 06 (saved searches) use it. */
class OrgMenu final : public juce::Component
{
public:
    struct Item
    {
        enum class Kind { action, separator, label, colours, note };
        Kind kind = Kind::action;
        juce::String text, shortcut;
        std::string icon;
        bool enabled = true, submenu = false, danger = false;
        std::function<void()> action;                       // an action, or (submenu) what opens the submenu
        std::vector<std::optional<juce::Colour>> swatches;  // colours: nothing = "no colour"
        int current = -1;                                   // colours: the swatch with the ring
        std::function<void (int)> pick;                     // colours: a swatch chosen
        std::function<void()> custom;                       // colours: "Custom…"
    };
    explicit OrgMenu (std::vector<Item> items, int width = 330);
    /** Shows the menu over owner (covering it, so a click outside closes it) with its top-left at `at`,
        kept inside the owner. */
    static OrgMenu* show (juce::Component& owner, std::vector<Item> items, juce::Point<int> at, int width = 330);
    void setHighlighted (int index) { highlighted = index; repaint(); }
    /** Highlights the first action whose text starts with `text` (the items depend on the database's capabilities). */
    void setHighlighted (const juce::String& text)
    {
        for (int i = 0; i < (int) items.size(); ++i)
            if (items[(size_t) i].kind == Item::Kind::action && items[(size_t) i].text.startsWith (text)) { setHighlighted (i); return; }
    }
    /** The first action whose text starts with `text`; -1 when there is none. */
    int indexOfText (const juce::String& text) const
    {
        for (int i = 0; i < (int) items.size(); ++i) if (items[(size_t) i].kind == Item::Kind::action && items[(size_t) i].text.startsWith (text)) return i;
        return -1;
    }
    juce::Rectangle<int> panel() const { return panelBounds; }
    int itemTop (int index) const;
    std::function<void()> onDismiss;
    void close();

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    int itemHeight (const Item& item) const;
    int indexAt (juce::Point<float> p) const;
    int swatchAt (const Item& item, juce::Point<float> p, int top) const;
    void activate (int index, juce::Point<float> p);
    std::vector<Item> items;
    int width, actionHeight;                                // actionHeight: less in a window too low for all lines
    juce::Point<int> origin;
    juce::Rectangle<int> panelBounds;
    int highlighted = -1;
    bool closing = false;
};

/** A small dialogue in the approved dialogue style (`.dlg`: scrim, panel, 56 px header, 64 px footer):
    a message, an optional text field, and Cancel with one primary (or destructive) action. Used for the
    folder description and the delete confirmation of screen 02. */
class OrgDialog final : public juce::Component, private juce::Timer
{
public:
    struct Setup
    {
        juce::String title, message, confirm = "Save";
        bool danger = false, textField = false, multiLine = false;
        juce::String text;                     // the field's text
        std::string icon = "ui.folder";
        std::function<void (const juce::String&)> onConfirm;
        std::function<void()> onCancel;        // Cancel or Escape, once it is closed
    };
    static OrgDialog* show (juce::Component& owner, Setup setup);
    explicit OrgDialog (Setup setup);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseUp (const juce::MouseEvent&) override {}
    void close();
private:
    juce::Rectangle<int> box() const;
    void keepKeyboard();
    void timerCallback() override;        // SV-ENG-046
    bool covered = false;
    bool inFront() const;
    Setup setup;
    /** SV-ENG-046: takes no text from the moment another question lies over it. macOS gives typed text straight to the field that has the keyboard. */
    struct Field final : juce::TextEditor
    {
        bool isTextInputActive() const override { return ! isCurrentlyBlockedByAnotherModalComponent() && juce::TextEditor::isTextInputActive(); }
        void insertTextAtCaret (const juce::String& text) override { if (! isCurrentlyBlockedByAnotherModalComponent()) juce::TextEditor::insertTextAtCaret (text); }
        bool keyPressed (const juce::KeyPress& k) override { return ! isCurrentlyBlockedByAnotherModalComponent() && juce::TextEditor::keyPressed (k); }
    };
    Field field;
    OrgButton cancel { "Cancel" }, confirm;
};

/** Screen 03: the colour and icon popover of a group, folder, collection, smart folder or project. Colour
    swatches and a hex field; built-in icons in four tabs (Instruments, Categories, Genres, Interface) with
    a word under each; "Your icons" (Sonic Vault's stored canonical copies) and Import PNG… (screen 09); a
    real-size preview of the sidebar row; Remove icon and Done. Every choice applies at once as one undo
    step; nothing about the audio changes. */
class ColourIconPopover final : public juce::Component
{
public:
    /** Opens the popover over owner beside `anchor` (the sidebar row, in owner coordinates). */
    static ColourIconPopover* show (juce::Component& owner, AppModel& model, std::int64_t node, juce::Rectangle<int> anchor);
    /** For a node not made yet (the smart folder editor, screen 05 deviation 6, D-51): the same popover, but each
        choice is handed to `onChoice` (colour, icons row id) instead of being applied; the editor applies them
        with the node, in its one undo step. */
    static ColourIconPopover* showForNew (juce::Component& owner, AppModel& model, juce::Rectangle<int> anchor, std::string name, std::string kindWord,
                                          std::optional<std::string> colour, std::optional<std::int64_t> iconId,
                                          std::function<void (std::optional<std::string>, std::optional<std::int64_t>)> onChoice);
    ColourIconPopover (AppModel& model, std::int64_t node);
    ~ColourIconPopover() override;
    void setTab (int tab) { this->tab = tab; repaint(); }
    void setHoverIcon (const std::string& key) { hoverKey = key; repaint(); }
    void close();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    /** What the popover says about a good picture, beside "Your icons". */
    static juce::String pngAdviceText();
private:
    struct Cell { std::string key; juce::String word; juce::Rectangle<float> r; };
    struct UserIcon { std::int64_t id; std::string sha; juce::Image image; juce::Rectangle<float> r; };
    void reload();
    void layoutCells();
    void applyColour (std::optional<std::string> hex);
    void applyIcon (std::optional<std::int64_t> iconId);
    void setIconFromId (std::optional<std::int64_t> iconId);
    void importPng();
    juce::Rectangle<int> panel() const { return panelBounds; }
    AppModel& model;
    std::int64_t node;
    std::string kindWord, name;
    std::optional<std::string> colour;
    std::optional<virt::IconRef> icon;
    std::int64_t count = -1;
    int tab = 1;                                   // 0 instruments, 1 categories, 2 genres, 3 interface
    std::string hoverKey;
    std::vector<Cell> cells;
    std::vector<UserIcon> userIcons;
    std::vector<std::pair<std::optional<juce::Colour>, juce::Rectangle<float>>> swatches;
    std::vector<juce::Rectangle<float>> tabRects;
    juce::Rectangle<float> importRect;
    juce::TextEditor hex;
    OrgButton removeIcon { "Remove icon" }, done { "Done", {}, true };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> panelBounds, anchorRow;
    bool pending = false;                                              // showForNew
    std::function<void (std::optional<std::string>, std::optional<std::int64_t>)> onPendingChoice;
};

/** Screen 09: importing a PNG as an icon. Before anything is stored the file is checked completely and
    shown at the sizes the app uses (sidebar row, selected row, drop target) with what was checked; Use icon
    stores Sonic Vault's own canonical copy in its data folder (never in a sample folder) and applies it. A
    refusal reads as drawn: a title and the reason, and the chosen file is never changed. */
class IconImportDialog final : public juce::Component
{
public:
    static IconImportDialog* show (juce::Component& owner, AppModel& model, std::int64_t node, const std::filesystem::path& file,
                                   std::function<void()> onImported = {});
    IconImportDialog (AppModel& model, std::int64_t node, std::filesystem::path file);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseUp (const juce::MouseEvent&) override {}
    std::function<void()> onImported;
    bool isReading() const { return reading; }
    /** For a node not made yet (node 0): the stored icon's id, instead of applying it (D-51). */
    std::function<void (std::int64_t iconId)> onStored;
private:
    juce::Rectangle<int> box() const;
    void close();
    AppModel& model;
    std::int64_t node;
    std::filesystem::path file;
    struct Read { std::string refusalTitle, refusalReason, png, stored; int width = 0, height = 0; std::uint32_t sourceSide = 0; };
    static std::uint32_t longestSide (const std::filesystem::path&);
    static Read read (const std::filesystem::path&);
    void take (Read);
    void showButtons();
    std::string nodeName, refusalTitle, refusalReason, storedName, png;    // png: the copy that is kept
    juce::Image preview;
    int width = 0, height = 0;                 // of the copy
    std::uint32_t sourceSide = 0;              // the longer side of the person's file
    bool reading = false;                      // a large picture is being read on a thread
    std::size_t bytes = 0;
    OrgButton cancel { "Cancel" }, use { "Use icon", {}, true };
};

/** Screen 04: what a drag in the sidebar shows (the row-level marks are drawn by the sidebar; the chip and
    the explanation by DragOverlay, which may reach over the browser as drawn). */
struct DragView
{
    enum class Mode { none, insert, into, deny };
    Mode mode = Mode::none;
    std::int64_t dragged = 0;                  // the organisation row being dragged (0: samples from the browser)
    std::int64_t target = 0;                   // into / deny: the row under the pointer
    float insertY = 0, insertX = 0;            // insert: the line, in sidebar coordinates
    juce::Point<float> pointer;                // in the overlay's (main window's) coordinates
    juce::String chip, tipTitle, tipText;
    std::string chipIcon;
    juce::Colour chipColour;
    int badge = 0;                             // samples: how many
};

/** Screens 04 and 07: the chip that follows the pointer during a drag (`.drag`: raised, 32 px, the icon and
    name, a count badge for samples, a coral border and no-entry icon when refused). Returns its bounds. */
juce::Rectangle<float> drawDragChip (juce::Graphics&, juce::Point<float> pointer, const std::string& icon, juce::Colour iconColour,
                                     const juce::String& name, bool deny = false, int badge = 0);

/** Draws screen 04's drag chip (raised, 32 px, the icon and name, a count badge for samples, a coral
    border and no-entry icon when refused) and the explanation box (the reason in words) over the window. */
class DragOverlay final : public juce::Component
{
public:
    DragOverlay() { setInterceptsMouseClicks (false, false); }
    void setView (const DragView& v) { view = v; repaint(); }
    void paint (juce::Graphics&) override;
private:
    DragView view;
};

/** Screen 06: the saved searches panel under the search field. Save the current search by name (or as a
    smart folder, screen 05); the saved searches in your order (drag to reorder; Rename and Delete on the
    row under the pointer; choosing one runs it); recent searches of this session; what a saved search is. */
class SavedSearchPanel final : public juce::Component
{
public:
    static SavedSearchPanel* show (juce::Component& owner, AppModel& model, juce::Rectangle<int> searchBox);
    SavedSearchPanel (AppModel& model, juce::Rectangle<int> panel);
    void setHoverRow (int row) { hoverRow = row; repaint(); }
    void close();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
private:
    void reload();
    int rowAt (juce::Point<float> p) const;
    juce::Rectangle<float> rowRect (int i) const;
    juce::Rectangle<float> recentRect (int i) const;
    juce::Rectangle<float> renameRect (int i) const;
    juce::Rectangle<float> deleteRect (int i) const;
    static juce::String summary (const search::SmartQuery& q, const library::Vocabulary& vocab);
    AppModel& model;
    juce::Rectangle<int> panelBounds;
    std::vector<virt::SavedSearch> saved;
    std::vector<juce::String> recent;
    int hoverRow = -1, dragFrom = -1, dragTo = -1;
    juce::TextEditor name;
    OrgButton save { "Save search", "ui.search", true }, saveSmart { juce::String::fromUTF8 ("Save as smart folder\xE2\x80\xA6"), "ui.smart" };
    juce::String error;
};

/** Screen 08: backing up and restoring the organisation (contract C7). The backup dialogue says what is in
    the file and saves one JSON file with a checksum. The restore dialogue checks the file completely before
    anything changes and shows the report (format, integrity, contents, how every sample reference was
    matched, what was not found); adding it as a new group is the default (owner decision D-37); replacing
    asks for confirmation and always takes a safety backup first. Refusals (damaged, newer) read as drawn. */
class OrganisationBackupDialog final : public juce::Component, private juce::Timer
{
public:
    enum class Kind { backup, restore, refusal };
    /** The backup dialogue. */
    static OrganisationBackupDialog* showBackup (juce::Component& owner, AppModel& model);
    /** Reads and checks `file` on the organisation worker (SV-R26; "Checking the backup…" with progress
        meanwhile), then shows the restore report or the refusal. */
    static OrganisationBackupDialog* showRestore (juce::Component& owner, AppModel& model, const std::filesystem::path& file);
    OrganisationBackupDialog (AppModel& model, Kind kind);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void close();
    /** A check or a restore is running on the worker (the footer shows its progress). */
    bool busy() const { return checking || restoring; }
    /** The backup dialogue's "Not included" text: everything an organisation backup does not carry (owner question
        Q74 is open; until it is answered the dialogue says so plainly). */
    static juce::String notIncludedText();
    /** The restore dialogue's text under "Replace my organisation" once it is chosen: what replacing does to the
        virtual samples only the replaced folders used (behaviour pinned by test_backup_acceptance.cpp; Q6). */
    static juce::String replaceConsequenceText();
    /** Self-test: the text a dialogue of this kind shows there now, and whether all of it fits where it is drawn. */
    juce::String shownNote() const;
    bool shownNoteFits() const;
    /** Self-test: chooses "Replace my organisation" or "Add as a new group", as a click on its box does. */
    void chooseReplace (bool on);
    bool reportShown() const { return kind == Kind::restore && plan != nullptr; }
    /** Self-test: the primary button shows all of its words, inside the dialogue and clear of Cancel. */
    bool primaryButtonWhole() const;
private:
    juce::Rectangle<float> noteArea() const;
    juce::Rectangle<int> box() const;
    void chooseFile (bool restore);
    void doRestore();
    void timerCallback() override;
    void updateButtons();
    void setRefusal (const sv::Error& e);
    juce::String progressText() const;
    AppModel& model;
    Kind kind;
    bool checking = false, restoring = false, stopping = false;
    juce::String notice;               // under the report: "Stopped. Nothing was changed.", or a failure
    std::filesystem::path file;
    std::shared_ptr<const virt::RestorePlan> plan;      // shared with the worker, never copied (SV-R26)
    juce::String refusalTitle, refusalLead, refusalText;
    bool replace = false;              // D-37: adding as a new group is the default
    bool embedIcons = true;
    int customIcons = 0;
    std::int64_t customIconBytes = 0;
    juce::Rectangle<float> replaceBox, addBox, iconsBox;
    OrgButton cancel { "Cancel" }, primary { "Save backup", {}, true }, secondary { juce::String::fromUTF8 ("Save this report\xE2\x80\xA6") };
    std::unique_ptr<juce::FileChooser> chooser;
};

/** Component 9 (screens 01 and 07): the inspector's Folder / Collection / Project tab for the node the
    browser shows: appearance, contents (originals, virtual and linked samples, offline and not-found
    references, sub-folders), description, and for a collection the not-found warning and its buttons.
    Counts are small indexed queries on the message thread (one node's rows). */
class NodeInspector final : public juce::Component
{
public:
    explicit NodeInspector (AppModel& model);
    /** Reads the node the browser shows (nothing when the source is not an organisation node). */
    void update();
    bool hasNode() const { return info.node > 0; }
    /** The tab's name: "Collection", "Folder" or "Project". */
    juce::String tabName() const;
    /** Opens the colour and icon popover for the node (the sidebar owns it; MainComponent connects it). */
    std::function<void (std::int64_t node)> onColourAndIcon;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    struct Info
    {
        std::int64_t node = 0;
        virt::NodeKind kind = virt::NodeKind::folder;
        juce::String name, where, description, colourName, iconName;
        std::optional<juce::Colour> colour;
        std::string iconKey, customIcon;
        std::int64_t originals = 0, virtuals = 0, linked = 0, offline = 0, pending = 0, subFolders = 0;
        juce::String linkedWith, offlineLibraries;
    } info;
    AppModel& model;
    OrgButton duplicate { "Duplicate collection" }, colourIcon { juce::String::fromUTF8 ("Colour and icon\xE2\x80\xA6") };
    juce::Rectangle<float> findLink;
    int contentHeight = 0;
};

/** Stream B, D-51 (AV-7): the Info tab of a virtual sample selected in a saved order. Its own name, rating,
    favourite, colour and notes are edited here, each as one organisation undo step (Edit > Undo), refused
    while an organisation job runs (SV-R26); where it comes from, its saved versions and how many places use
    it are shown. No approved screen draws it: it follows the Folder tab's boxes (screens 01 and 07) and
    Phase 1's Info tab controls (stars, heart), and is recorded as a GUI addition for the owner. */
class VirtualInspector final : public juce::Component
{
public:
    explicit VirtualInspector (AppModel& model);
    /** Reads the selected row; nothing unless it is a virtual sample of a saved order. */
    void update();
    bool hasVirtual() const { return info.id > 0; }
    juce::String shownName() const { return name.getText(); }        // self-test
    /** "Open in editor" (⌘E, as a double-click on the row); MainComponent connects it. */
    std::function<void()> onOpenInEditor;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    /** Taller than a short inspector (with the rack open): the view scrolls with the wheel. */
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    /** Where the "A recipe applied to ..., made from ..." text is drawn (all of its lines) and where the box under it
        starts, in the tab's content coordinates: the text ends above the box (self-test). */
    juce::Rectangle<float> sourceTextBounds() const;
    float detailsBoxTop() const;
    int sourceTextLines() const;
private:
    juce::TextLayout sourceLayout() const;
    void edit (const virt::VirtualSampleEdit& e);
    void commitName();
    void commitNotes();
    AppModel& model;
    virt::VirtualSampleInfo info;
    juce::TextEditor name, notes;
    OrgButton open { juce::String::fromUTF8 ("Open in editor  \xE2\x8C\x98" "E") };
    juce::Rectangle<float> ratingArea, heartArea;
    std::vector<std::pair<std::optional<juce::Colour>, juce::Rectangle<float>>> swatchAreas;
    float notesTop = 0, buttonTop = 0, scrollY = 0, contentHeight = 0;
};

/** Stream B, D-51 (doc 10 §2; screen 04's keyboard alternatives): the commands of row `index` of a folder's,
    collection's or project's saved order, added to the browser's row menu: Remove from it (also the Delete key),
    Move to and Copy to another folder, collection or project (a copied virtual sample is independent, D-09),
    and for a reference from a backup that was not found, Look for it again. Every command is one undo step. */
void addItemCommands (AppModel& model, int index, juce::PopupMenu& menu, std::function<void()> openVirtual);
/** The Delete key on a row of a saved order: removes the reference only (one undo step). False when the row is
    not an item of a saved order. */
bool removeListedItem (AppModel& model, int index);

/** Screen 07's "▶ Play in order" (D-51; deviation 3 resolved): plays the rows of a folder's or collection's saved
    order one after another through the app's audition (each one as a click on its row would, virtual samples
    rendered first), from the selected row or the first. A reference not found after restore is skipped; a row
    that does not start within 15 s is skipped. It stops at the end, on stop(), or when the person selects
    another row or source. */
class OrderPlayer final : private juce::Timer
{
public:
    explicit OrderPlayer (AppModel& model) : model (model) {}
    ~OrderPlayer() override { stopTimer(); }
    void start();
    void stop();
    bool active() const { return node > 0; }
    std::function<void()> onChange;              // repaint the button
private:
    void timerCallback() override;
    bool play (int from);                        // the first playable row at or after `from`
    AppModel& model;
    std::int64_t node = 0;
    int index = -1;
    std::uint64_t stops = 0;                     // AppModel::browserStops() when it began
    bool started = false;
    bool asking = false;                         // a very loud edit waits for the person's answer (D-74); Cancel goes on with the next row
    std::uint64_t given = 0;                     // AppModel::listSoundsGiven() when it was asked for
    double requestedMs = 0;
};

/** Stream B, D-51 (doc 10 §2; owner question B-4, answer (b), provisional): the virtual samples in Recently deleted,
    opened from the sidebar's "Recently deleted" row. Each can be put back (one undo step, exactly as it was, in every
    folder and collection that held it) or deleted now (asked first; permanent; its recipe and the original audio
    file are kept). Nothing here is deleted automatically. In the approved dialogue style. */
class RecentlyDeletedDialog final : public juce::Component
{
public:
    static RecentlyDeletedDialog* show (juce::Component& owner, AppModel& model);
    explicit RecentlyDeletedDialog (AppModel& model);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void close();
    /** Reads Recently deleted again (after a change). */
    void reload();
    int rowCount() const { return (int) rows.size(); }
private:
    juce::Rectangle<int> box() const;
    juce::Rectangle<float> listArea() const;
    void confirmDelete (const virt::DeletedVirtualSample& d);
    AppModel& model;
    std::vector<virt::DeletedVirtualSample> rows;
    std::vector<std::pair<juce::Rectangle<float>, juce::Rectangle<float>>> buttons;   // Put Back, Delete Now…, per row
    float scrollY = 0;
    OrgButton putAllBack { "Put All Back" }, done { "Done", {}, true };
};

/** SV-BETA-022, 001 (D-57): where these samples (originals and virtual samples) can go: every folder, collection and project
    that holds samples, and "New Collection" (made at the top level with them in it). Each is one undo step. */
juce::PopupMenu addToMenu (AppModel& model, std::vector<virt::ItemRef> refs);
/** Adds the samples to `node` (one undo step); those it already holds are left as they are. */
bool addSamplesTo (AppModel& model, std::int64_t node, const std::vector<virt::ItemRef>& refs);
/** A new collection at the top level holding the samples, as one undo step; its id, or nothing (reason in the status line). */
std::optional<std::int64_t> newCollectionWith (AppModel& model, const std::vector<virt::ItemRef>& refs);
/** References to original samples, and to everything selected that can be put in a collection, in the order it was chosen. */
std::vector<virt::ItemRef> sampleRefs (const std::vector<std::int64_t>& sampleIds);
std::vector<virt::ItemRef> selectedRefs (AppModel& model);
inline bool addSamplesTo (AppModel& model, std::int64_t node, const std::vector<std::int64_t>& sampleIds) { return addSamplesTo (model, node, sampleRefs (sampleIds)); }
inline std::optional<std::int64_t> newCollectionWith (AppModel& model, const std::vector<std::int64_t>& sampleIds) { return newCollectionWith (model, sampleRefs (sampleIds)); }
/** The commands of a saved order for every chosen row: Move to, Copy to, Remove (one undo step each). */
void addSelectionCommands (AppModel& model, juce::PopupMenu& menu);
/** Removes every chosen row's reference from the saved order shown (one undo step); samples and files stay. */
bool removeSelectedItems (AppModel& model);

/** The sidebar row's id for Recently deleted (never a node id). */
inline constexpr std::int64_t recentlyDeletedRowId = -2;
/** The sidebar row that makes a group, or anything else the top level holds (SV-BETA-001, D-57): always there, so a
    library without a single group has somewhere to start. */
inline constexpr std::int64_t newRootRowId = -3;

/** Stream B, D-51 (doc 10 §5): File > Export Collection… writes the browsed folder, collection or project and
    everything in it as a portable collection (.svcollection: metadata only, never audio; never inside a sample
    library). File > Import Collection… checks a file, says what was found before anything changes, then adds it
    at the top level as one undo step; samples not found are kept waiting to be matched, and the file's ratings,
    favourites and notes are listed, never applied (E-115). `chooser` keeps the file chooser alive. */
void exportPortableCollection (juce::Component& owner, AppModel& model, std::unique_ptr<juce::FileChooser>& chooser);
void importPortableCollection (juce::Component& owner, AppModel& model, std::unique_ptr<juce::FileChooser>& chooser);
/** Whether the browsed source is a node Export Collection… can write. */
bool canExportPortableCollection (AppModel& model);
/** The import's question, as the dialogue words it (tested by the self-test). */
juce::String portableImportSummary (const virt::CollectionImportPlan& plan);

/** "folder", "smart folder", "sample pack project", ... for menus and titles. */
std::string kindWordOf (virt::NodeKind k);
/** The approved one-click colours: none, teal, amber, coral, violet, sky, gold, green (screen 02), and
    with `wide` also pink and light grey (screen 03). */
std::vector<std::optional<juce::Colour>> organisationSwatches (bool wide);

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
        std::optional<std::int64_t> iconId;        // an existing smart folder's icon (icons row)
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
    /** Self-test (screen 05 deviation 4): whether the chosen place's icon is shown before its name in "Put it in",
        with the name moved after it, and how many places in the list carry an icon. */
    bool placeIconShown() const;
    int placesWithIcons() const;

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
    /** Screen 05 deviation 4 (D-51): each place's icon, parallel to parentIds, drawn before the chosen place's name in
        the closed "Put it in" box (`placeIcon`, over the box, never taking a click) and before each name in its list. */
    struct PlaceIcon { std::string key, custom; std::optional<juce::Colour> colour; };
    std::vector<PlaceIcon> placeIcons;
    std::unique_ptr<juce::Component> placeIcon;
    void layoutPlaceIcon();
    void lookAndFeelChanged() override;
    OrgButton colourButton { juce::String::fromUTF8 ("Colour and icon\xE2\x80\xA6"), "ui.smart" };
    OrgButton addRuleButton { "Add rule", "ui.plus" }, fromSearchButton { "Add rule from current search" };
    OrgButton openAsSearch { "Open as search", "ui.search" }, cancel { "Cancel" }, create { "Create smart folder", {}, true };
    std::optional<std::string> colour;
    std::optional<std::int64_t> iconId;            // the icons row chosen in the popover (D-51)
    bool iconChosen = false;
    std::vector<std::pair<std::string, std::string>> categories, genres;   // slug, label
    std::vector<library::LibraryRow> libraries;
    SmartPreview preview;
    bool previewPending = true, synchronous = false, nameFocusDrawn = false;
    std::shared_ptr<std::atomic<int>> generation = std::make_shared<std::atomic<int>> (0);
    std::string error;
    int rulesTop = 0, rulesBottom = 0;
};

} // namespace sv::gui
