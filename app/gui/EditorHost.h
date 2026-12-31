#pragma once
// The sample editor inside the app (E-6; D-36 to D-42): the variant A window (sv_editor_gui) in its own
// app window, opened on the browser's selected sample (Edit › Open in Sample Editor, ⌘E). The window is
// bound to the engine (EditorBinding, EditorController); this host connects what the engine leaves to
// the app: the library database (the virtual sample and its saved versions, through EditorDocument and
// RecipeStore), and the audio engine (the processed render or the original, made on a worker and played
// by the app's AuditionEngine, which only reads clips: rule 3).
//
// What the app does not offer here yet is shown unavailable with its reason, not pretended: Render to
// store and Export (not connected to Stream F's render store and export screens), the WAV drag tile and
// "Into collection" (not connected to Stream B's organisation).
//
// D-40 (ADR-0031), slices: the markers are read from the library when a sample opens and saved with it,
// through Stream B's commands (sv/virtual/Slices.h, one organisation undo step each, Edit > Undo in the main
// window); "Slices -> N virtual samples" makes the slices that do not exist yet. The editor never writes
// virtual_slices itself. Moving a marker that has a slice offers a new version of that slice on Save.
//
// P-11, the keyboard: the on-screen keys, the computer keyboard and MIDI play the sample (Keys play
// Sample: the processed render at 2^((note - root)/12)) or its slices (Keys play Slices: root + i plays
// slice i). Each note's clip is made on a worker (the render once, then r8brain resampling per note,
// sv/editor/KeyboardAudition.h), kept in a bounded cache and played by the app's AuditionEngine, which only
// reads it: a key press allocates nothing on the audio thread (rule 3). The keys play on the engine's note
// voices (integration-work/A-voices, removing K-1 and K-2): several notes sound together (up to
// AuditionEngine::maxNotes; one voice per key, so a slice key retriggers its own slice), each at its
// velocity through AuditionEngine::velocityGain (MIDI's, or what the window reports for the on-screen and
// computer keys), released with a 5 ms fade. A key still takes over from Play, as before; Play and Stop
// release the keys.
//
// Threads: decoding and audition renders run as the model's background jobs (AppModel::startWorker),
// which the app waits for on exit; their results come back through callAsync and are dropped when the
// app is closing (AppModel::aliveFlag) or the window has gone (SafePointer).
#include "AppModel.h"
#include "EditorAudioExport.h"
#include "EditorBinding.h"
#include "EditorWindowA.h"
#include "SourceWatch.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/SaveAndAdd.h"
#include "sv/editor/LoudGuard.h"
#include "sv/editor/LoudnessText.h"
#include "sv/editor/SavedState.h"
#include "sv/editor/KeyboardAudition.h"
#include "sv/virtual/Slices.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>

namespace sv::gui {

/** The place for an editor inside the main window (D-61): the main window gives it, one editor at a time has it. */
struct EditorDock
{
    std::function<juce::Rectangle<int>()> area;             // what an editor there has, or would have
    std::function<void (juce::Component*)> show;            // puts it there; nullptr: the lists are back
    std::function<bool()> taken;                            // another editor is there
    std::function<juce::Rectangle<int>()> folderLists;      // on the screen: what a window of its own leaves uncovered if it can
};

class EditorHost final : public juce::DocumentWindow, public juce::DragAndDropContainer, private juce::Timer, private juce::FocusChangeListener
{
public:
    /** Opens the editor on a sample: its database row on this (message) thread, the audio decoded on a
        worker; `done` is called on the message thread with the window, or with the error. */
    static void openAsync (AppModel& model, std::int64_t sampleId,
                           std::function<void (std::unique_ptr<EditorHost>, std::string error)> done,
                           std::optional<std::int64_t> virtualId = std::nullopt, EditorDock dock = {});

    /** Opens inside the main window when `dock` has room (dockFits) and the person has not asked for windows; else as its own window. */
    EditorHost (AppModel& model, std::unique_ptr<editor::EditorDocument> doc, EditorDock dock = {});

    // ---- D-61: inside the main window, or a window of its own -------------------------------------------------
    bool docked() const { return dockView != nullptr; }
    /** The area holds the smallest layout with every control (EditorWindowA::dockedMinimumWidth, dockedMinimumHeight) and is free. */
    bool dockFits() const;
    void setDocked (bool inside);
    /** The main window's area changed: an editor that no longer fits moves to its own window, with its edits as they are. */
    void dockAreaChanged();
    /** Leaves the main window without showing a window of its own: it is about to be closed. */
    void giveUpDock() { leaveDock(); }
    /** To the front, wherever it is. */
    void bringForward();
    /** The same, asked for from a list or another editor: as when it opens, every sound ends (D-62). */
    void enter();
    /** Play as the window's button does, or Stop when something sounds (D-62: the main window's strip, for an editor inside it). */
    void togglePlay();
    void stopPlaying();                  // Stop, and Play when lit: off at once
    /** The space bar (R06-01), once nothing with the keyboard has used it: this editor's Play, or Stop while it plays. A key that is held down
        repeats: that does nothing. Not while the list of places is open. */
    void spacePressed();
    void keysChanged();                  // a key went down or up: Space let go is known at once, not at the next look (SV-ENG-042)
    bool keyStateChanged (bool isDown) override { keysChanged(); return juce::DocumentWindow::keyStateChanged (isDown); }
    static bool isSpace (const juce::KeyPress& k) { return k == juce::KeyPress (juce::KeyPress::spaceKey); }       // no other key with it
    bool keyPressed (const juce::KeyPress&) override;
    /** The Window menu (R06-02): the sample's name; and whether it has something unsaved, read now. */
    juce::String menuName() const { return juce::String::fromUTF8 (doc->name().c_str()); }
    /** The editor used last (it takes MIDI). */
    bool usedLast() const { return midiTarget == this; }
    /** The person's choice, for editors opened from now on: a window of their own even where there is room. */
    static bool prefersWindow;
    std::function<void()> onPlacementChosen;                 // prefersWindow or windowPlace was changed by the person (the app keeps them)
    /** Where the person put or sized an editor's window last; empty: the app places it. From then on this wins. */
    static juce::Rectangle<int> windowPlace;
    /** The place for a window on a display: beside the folder lists when its smallest size fits there, else over as little of them as
        possible; never outside the display. */
    static juce::Rectangle<int> placeFor (juce::Rectangle<int> display, juce::Rectangle<int> folderLists);
    /** SV-ENG-022: the one rule for a window of its own on a display (both in this window's units; the scale is chosen before, by scaleFor):
        as wanted where that fits; never below the smallest layout, also where the display is smaller; its title bar and the left edge,
        with the system's Close button, always inside the display, so that it can be moved and closed. */
    static juce::Rectangle<int> heldOn (juce::Rectangle<int> display, juce::Rectangle<int> wanted);
    void moved() override;
    void resized() override;

    ~EditorHost() override;

    /** Owner decision 43 b (D-58): the interface size chosen for the app, but never so large that this window's smallest
        layout, with every control in it, would not fit the display. 1 at 100 %. */
    float getDesktopScaleFactor() const override;
    /** That size for a display whose usable area is w x h at 100 %. */
    static float scaleFor (float chosen, float w, float h);
    void parentSizeChanged() override;    // the interface size or the display changed: back inside the display
    /** Asks to save first when there are unsaved changes; then closes (onClosed). */
    void closeButtonPressed() override;
    std::function<void (EditorHost*)> onClosed;
    /** With unsaved changes, asks "Save changes?": `then (true)` after Save (saved) or Don't Save,
        `then (false)` after Cancel or a failed save. Without, `then (true)` at once. */
    void askToSave (std::function<void (bool proceed)> then);
    /** Before quitting: asks each editor with unsaved changes in turn (askToSave); `done (true)` when every
        one may close, `done (false)` at the first Cancel (rule 4: the user's work wins). D-63: each editor is looked at again after every
        answer, against the library as it is then; none is asked twice. */
    static void confirmQuit (std::vector<juce::Component::SafePointer<EditorHost>> editors, std::function<void (bool quit)> done, AppModel* quitting = nullptr);

    std::int64_t sampleId() const { return doc->source().sampleId; }
    /** The virtual sample this window was asked to open (a virtual row of a saved order, doc 10), or nothing
        when it was opened on an original (its newest virtual sample, or a new one). */
    std::optional<std::int64_t> openedVirtualId() const { return requestedVirtual; }

    // ---- doc 10 (integration-work/A-virtual): the tile dragged onto a sidebar folder or collection ----------
    /** Identifies this window's tile drags (the sidebar hands drops back by it). */
    std::int64_t tileToken() const { return keyBase; }
    /** What the tile's drag carries (the sidebar reads it): { sonicVaultEditorTile: tileToken(), virtualId (0
        before the first save), name, unsaved }. */
    juce::var tileDragDescription() const;
    /** Adds this window's virtual sample to folder or collection `node` as one organisation step (Edit > Undo
        in the main window). With unsaved changes, or before the first save, it asks first ("Save before
        adding?"); Save saves as the window's Save does, then adds. */
    void addToOrganisation (std::int64_t node);
    /** The same with a place that may be a folder still to be made: folder, saved edit and reference are one step. */
    void addTo (const virt::Destination& place);

    /** Stream F hook (D-51): Export in the editor exports this saved virtual sample through the export sheet;
        without it the button stays unavailable with its reason. */
    void connectExport (std::function<void (std::int64_t virtualId, std::string name)> f);
    // ---- D-74 (approved D-75): the Break view beside Edit, and Break Out (EditorBreak.cpp) ----------------------------
    /** With the app's export service the toolbar has "Edit | Break"; without it nothing here is different. It must outlive this window. */
    void connectBreakOut (class ExportHost& exports);
    void showBreak();
    void hideBreak();
    bool breakShown() const;
    class BreakPanel* breakPanel() const;                       // null while the Edit view is shown
    // ---- D-61: Save & Add -------------------------------------------------------------------------------------
    /** Where the edit goes: an existing folder, collection or project, a new folder, or nowhere. Nothing is saved by choosing. */
    void choosePlace (std::int64_t node);
    void chooseNewFolder (std::optional<std::int64_t> divider, std::vector<std::string> names);
    void clearPlace();
    const std::optional<virt::Destination>& place() const { return to; }
    /** As a press on the section's button: a new, independent edited sample in the chosen place, as one undo step; without a place, a
        new edited sample without a folder, which this window then edits. Returns the reason it could not, or nothing. */
    std::optional<std::string> saveAndAddNow();
    /** As a press on Undo in the result: takes back that step, as long as it is the last one. */
    void undoSaveAndAdd();
    /** "Show it there": the main window shows the folder with the new sample chosen. */
    std::function<void (std::int64_t node, virt::ItemRef item)> onShowThere;
    /** One of the edited versions named above the waveform. replace: nothing here is unsaved, so it takes this editor's place. */
    std::function<void (std::int64_t virtualId, bool replace)> onOpenVariation;
    // ---- D-62: the original file (approved design 4) -------------------------------------------------------------------
    /** The line with Open, Locate and Reveal Original and Storage. open: a new edit of it, this one staying as it is; locate: its row in the
        library's list. Both are the main window's. */
    void connectOriginal (std::function<void()> open, std::function<void()> locate);
    /** As a press on "Reveal Original in Finder": looked for on a worker; one that is not there is said over the waveform, with the reason. */
    void revealOriginal();
    std::function<void (const juce::File&)> revealFile = [] (const juce::File& f) { f.revealToUser(); };     // replaced by tests
    /** Nothing was edited since this new edit was opened, whatever was saved from it. */
    bool untouched() const { return ! doc->virtualSample() && ! doc->modified() && ! doc->controller().session().slicesModified(); }
    editor::gui::EditorWindowA& editorWindow() { return window; }
    editor::EditorDocument& document() { return *doc; }
    const SourceWatch& source() const { return *sourceWatch; }      // D-63 (stream W)

    /** P-11: a MIDI note's velocity (0 = not held), polled every 10 ms while this editor takes MIDI (the
        editor window active last). The app's MIDI input (any channel) unless a test replaces it. */
    std::function<int (int note)> midiSource;
    /** The note started last from the keyboard and not released (-1 = none) and the length in seconds of its
        clip, for tests; soundingNotes() lists every such note, in the order they started. */
    int soundingNote() const { return sounding.empty() ? -1 : sounding.back().first; }
    double soundingSeconds() const { return sounding.empty() ? 0 : sounding.back().second; }
    std::vector<int> soundingNotes() const;
    /** The app's engine holds a voice for this window's `note` (not released), and its gain (for tests). */
    bool engineSounds (int note) const { return model.editorNoteSounding (keyBase + note); }
    float engineGain (int note) const { return model.editorNoteGain (keyBase + note); }
    /** Note clips made so far (P-11), kept within keyClipBudget bytes. */
    std::size_t noteClipCount() const { return noteClips.size(); }
    /** The audio device's rate the note clips are made for: the app's engine's, unless a test replaces it.
        When it changes, the clips kept are dropped and made again at the new rate as their keys are played. */
    std::function<double()> keyDeviceRate;
    /** True while the app's engine plays a clip this window started (not the browser's, not another editor's). */
    /** What the clip started last holds (tests): the original as decoded, or the edit rendered. */
    bool transportPlaysOriginal() const { return playingOriginal; }
    int auditionRenders() const { return auditionRendersStarted; }
    /** The last edit is not heard yet: a pause in the movement is waited for, or it is being rendered. */
    bool auditionPending() const { return replayWanted != replayHeard; }
    int playRenders() const { return playRendersAsked; }              // renders asked for, those cancelled before they ended included
    int spectrogramRenders() const { return spectrogramRendersAsked; }
    int exchanges() const { return exchangesMade; }                  // clips replaced by the same sound rendered again (ADR-0038)
    int placedExchanges() const { return placesTaken; }              // another pitch, crop or side that took over at the place that sounded (ADR-0042)
    int mostRendersAtOnce() const { return renderLoad->most; }       // of the transport's renders, since the window opened
    /** How often the sound follows a rack box that is being dragged, at most. */
    static constexpr int replayRhythmMs = 100;
    /** How often the 10 ms poll has run (the buttons and the MIDI line follow it), for tests. */
    int polls() const { return pollCount; }
    /** The clip given to the engine last has ended or was taken off it, and the window has noticed. */
    bool clipFinished() const { return playingClipId == 0; }
    bool transportPlaying() const { return playingClipId != 0 && model.playing() && model.playingClipId() == playingClipId; }
    /** The rates of the note clips kept (one rate: the device's). */
    std::set<double> noteClipRates() const;
    static constexpr std::size_t keyClipBudget = 256u << 20;

    // ---- D-74 (Review 13, ruling 7; owner's decision D-75, 3 to 8): how loud it is -----------------------------------
    /** The editor's fonts, which the question before a very loud sound needs in the lists too. */
    static void loadFonts();
    /** The peak of the edit as it is now, or of the original while B is chosen. */
    const editor::Headroom& headroom() const { return hearsOriginal() ? originalPeak : editPeak; }
    /** The question is open, or a very loud sound waits for the control to be let go. */
    const editor::SoundGate& soundGate() const { return gate; }
    /** As a press on Turn Down to Fit: ordinary Gain, one undo step; or the reason it cannot, over the waveform. Never by itself. */
    void turnDownToFit();
    int peakRenders() const { return peakRendersAsked; }             // renders made only to measure

    // ---- D-40: slices ------------------------------------------------------------------------------
    /** Unsaved changes: the recipe, or the slice markers. D-63: read from the library now (sv/editor/SavedState.h), never from what was read
        or saved before. Not saved: neither this window's edited sample nor one that Save & Add made from here has exactly this recipe and these
        markers, or the library cannot be read; or the last Save & Add was of exactly this edit and has been undone. An original with nothing edited
        has nothing to save. */
    bool unsaved() const;
    /** Saves the recipe (when changed) and the slice markers, with new versions of the made slices whose
        markers changed, without asking (the window's Save asks first about those and about stored markers
        outside the region). keepOutside: stored markers outside the region without a slice stay stored
        (true) or are removed. Returns the reason it could not, or nothing. */
    std::optional<std::string> saveNow (bool keepOutside = true, bool overNewer = false);   // overNewer: asked, and this edit is to be the current version
    /** Another version of this edited sample was saved elsewhere after this window opened or saved it, and is the current one now (Review 07, 3). */
    bool newerElsewhere() const;
    std::string unsavedText() const;
    /** What the window says after an export: the file, and when the original is not what was read at opening, that too (Review 07, 5). */
    std::string exportedText (const EditorAudioFile&, EditorAudioFormat) const;
    // ---- SV-BETA-012: Save As and Export Audio ----------------------------------------------------------------
    /** The current recipe and slice markers as a new virtual sample called `name`, which this window then edits; the
        one it had open keeps its last saved state. variation: made from it (Save as new variation), else on its
        own (Save As). Returns the reason it could not, or nothing. */
    std::optional<std::string> saveAsNow (const std::string& name, bool variation);
    /** The current edits, saved or not, to a new audio file, on a worker; `then` on the message thread. */
    void exportAudio (std::filesystem::path folder, std::string name, EditorAudioFormat format, bool replace,
                      std::function<void (Result<EditorAudioFile>)> then);
    // ---- SV-BETA-016: the processed sample dragged to Finder or another app -----------------------------------
    /** Makes the WAV of the current edits (24-bit) on a worker, if it is not there yet; the pointer over the tile asks. */
    void prepareDragFile();
    /** The WAV of the recipe as it is now, once made. Kept in dragFolder: Sonic Vault never deletes it, because the
        app it was dropped on may go on reading it there. */
    std::optional<std::filesystem::path> dragFile() const;
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails&, juce::StringArray& files, bool& canMoveFiles) override;
    /** Where those files are: the app's own data folder, unless a test sets another. */
    std::filesystem::path dragFolder;
    /** "Slices -> N virtual samples", without asking: saves first when needed, then makes the slices that do
        not exist yet. Returns the reason it could not, or nothing; `made` is how many it made. With `into`
        (a folder or collection, doc 10), the slices made are then added there as one more organisation step. */
    std::optional<std::string> makeSlicesNow (std::size_t& made, std::optional<std::int64_t> into = std::nullopt);
    /** The folders, collections and projects the "Make slices?" question offers ("Put them in"), in sidebar
        order, each with its place: (node, "Group › Collection"). */
    std::vector<std::pair<std::int64_t, std::string>> slicePlaces() const;
    /** The stored markers read again from the library (after Edit > Undo or Redo in the main window; also when
        this window becomes active, and before Save): the markers themselves when they changed there and the
        editor has no marker changes of its own, otherwise only the links. */
    void refreshSliceLinks();
    /** Stored markers that the region no longer holds, with or without a slice. */
    std::vector<virt::SliceMarker> outsideMarkers (bool withSlices) const;
    /** The slices whose markers moved since they were made (the names), for the window's question. */
    std::vector<std::string> movedSliceNames() const;

private:
    std::function<void (std::int64_t, std::string)> exportHook;   // Stream F hook (D-51)
    // D-61
    struct DockView final : juce::Component
    {
        DockView (editor::gui::EditorWindowA& w, EditorHost& h) : content (w), host (h) { addAndMakeVisible (w); setWantsKeyboardFocus (true); }
        void resized() override { content.setBounds (getLocalBounds()); }
        bool keyPressed (const juce::KeyPress& k) override;
        bool keyStateChanged (bool) override { host.keysChanged(); return false; }
        editor::gui::EditorWindowA& content;
        EditorHost& host;
    };
    bool spaceHeld = false;
    std::int64_t versionSeen = 0;        // the newest version of this edited sample when this window opened or saved it, or opened a version from the list
    std::int64_t newestVersion() const;  // in the library now; 0: none, or it cannot be read
    /** SV-ENG-047: Undo in the main window took saved slices of this edited sample back, and Redo can bring them back until the app quits. */
    std::optional<virt::UndoneSlices> undoneHere() const;
    /** This window differs from the library by exactly those slices and by nothing else: it has not followed the Undo yet. */
    bool onlyUndone() const;
    bool undoneTold = false;             // the window has said so
    void askAboutUndone (std::function<void (bool proceed)> then);          // closing this editor, the app goes on
    bool markersElsewhere = false;       // its stored markers were changed in the main window while it has unsaved ones of its own
    void askAboutNewer (std::function<void (int choice)> then);      // 0 Cancel, 1 as the newest version, 2 as a new sample
    void saveChosen (int choice, std::function<void (bool)> then);
    /** Every sound was ended since this one began (an editor opened or came forward). Until the engine's next block and this window's next look
        Play is still lit; a click on it, or Space, then means Play, not Stop (D-63; seen as a failure of the 019 self-test). */
    bool soundTaken() const { return ! renderPending && playingClipId != 0 && playedAtStops != model.everySoundStops(); }
    std::uint64_t playedAtStops = 0;
    void globalFocusChanged (juce::Component* focused) override;
    void showPlacement();
    void connectSaveAndAdd();
    std::vector<editor::gui::DestinationPicker::Row> placeRows (const std::string& search);
    editor::gui::DrawIcon drawIcon (std::optional<virt::IconRef> icon, virt::NodeKind kind, const std::optional<std::string>& colour = {}) const;   // D-62: colour as Groups has it
    void setPlace (virt::Destination d);
    std::string freeName (const std::string& base) const;
    void showSaveAndAdd();               // the section's state, from what a press would do now
    void showSaveAndAddSoon();           // the same, once the edit has stood still for a moment
    void readVariations();
    void watchOrganisation();            // folders, versions or undo changed in the main window
    editor::SaveAndAddRequest addRequest();
    bool addedIsLastStep() const;
    bool addedThere() const;             // what the last Save & Add put in the folder is there (read now)
    // D-63: the library as it is now. Every way out of the editor goes through unsaved(); the half-second look serves the display only.
    editor::InLibrary ownInLibrary() const;      // this window's edited sample against what the window shows
    void takeSavedState();               // the session's "saved" is the library's: another version, or none
    /** Before a question about closing: slices that Redo or a restore has put back in the library are shown here too. The window looks only now and then, and a Quit in
        between must not call them changes that are not saved. Markers that only this window holds are left alone. */
    void followLibrary();
    void holdEdit();                     // before a question: what is shown stays, also markers whose saving was undone
    static void askEach (std::vector<std::pair<juce::Component::SafePointer<EditorHost>, bool>> editors, std::function<void (bool)> done, bool quitting);   // second: asked already
    void leaveDock();                    // out of the main window, not shown anywhere yet
    std::vector<std::int64_t> markerFrames() const;
    EditorDock dock;
    std::unique_ptr<DockView> dockView;
    bool placing = true;                 // the app moves the window, not the person
    juce::uint32 placedAt = 0;
    juce::Rectangle<int> displayArea() const;
    void placeWindow();
    void personMoved();
    std::optional<virt::Destination> to;
    editor::gui::SaveAndAddSection::Place toShown;
    std::optional<editor::gui::SaveAndAddSection::State::Done> done;
    struct Added { std::int64_t virtualId = 0; std::int64_t node = 0; virt::ItemRef item;
                   std::optional<std::int64_t> step; std::string stepLabel; std::int64_t itemId = 0; std::string uuid;
                   std::string recipeHash; std::vector<std::int64_t> markers; };      // the edit it was; never a proof that it is saved
    std::optional<Added> added;          // the last Save & Add, also when it is undone: Redo brings the same one back
    std::vector<std::pair<std::int64_t, std::string>> kept;   // the edited samples Save & Add made from here: id and uuid; whether they are there is asked
    bool addedShown = false, unsavedShown = false;
    std::uint64_t changesSeen = 0;
    std::vector<editor::gui::EditorWindowA::Content::Variation> variations;
    std::int64_t organisationSeen = -1;
    int addShows = 0, polls10 = 0;
    bool saveOnCreate = false;           // the tile was dropped on a divider: the folder named next gets the edit at once
    void hostEvent (const editor::gui::EditorWindowA::Event&);
    void fitDisplay();
    void askSwitchOff (const std::string& stage, const std::string& text, std::function<void (bool)> answer);
    void showIdentity();                 // name, title, versions: the host's part of the window's content
    /** The selected audition (A processed, B original), or one slice of it; keepPosition: the sound that plays is
        replaced in place, at the same moment of it (the recipe, or A/B, changed while it plays). */
    void play (int slice = -1, bool keepPosition = false);
    static constexpr int originalPart = -2;                     // as a slice: the selected part of the original, whatever A/B shows (the Break view)
    void playShown() { play (breakShown() ? originalPart : -1); }
    bool hearsOriginal() const { return window.content().audition == 1; }   // what the A/B control shows is what is heard
    void showHonestly();                 // D-58: the notice while the edit cannot be played
    void recipeChangedWhilePlaying();    // SV-BETA-002: the edit is heard while it plays
    void followPeak();                   // the edit, or the side heard, may have changed: its old number goes at once, and it is measured when nothing else does
    void measurePeakSoon();
    void measurePeak();
    void showLoudness();                 // the two lines, the details, and an open question's words
    void askLoud();
    std::set<std::string> soundsNow() const;      // the names of what this editor can play as it is now
    void replayInRhythm();               // D-59: and while a rack box is dragged, on its way
    void failed (const std::string& what, const std::string& why);
    void timerCallback() override;       // the transport's position while an editor clip plays
    void showTransport();                // SV-BETA-019, 021: Play and Repeat as the audio engine has them
    std::int64_t clipIdFor (bool processed) const { return -((std::int64_t (1) << 52) + keyBase + (processed ? 1 : 2)); }   // this window's own: no other sound has it
    void renderForSpectrogram();         // S-6: the processed side, rendered on a worker for the Spectrogram tab
    void activeWindowStatusChanged() override;

    // P-11: the keyboard
    struct KeySound
    {
        std::string audioKey;             // what is rendered: the processed sample, the original or a slice
        std::string clipKey;              // that audio at one rate
        double ratio = 1;
        bool original = false;            // the decoded source as it is (B · Original, or a recipe that does not render)
        recipe::Recipe recipe;            // otherwise: the recipe rendered (the current one, or a slice's)
        std::string soundName() const { return original ? std::string (editor::originalSoundName) : editor::soundName (recipe); }
    };
    void showKeys (editor::gui::EditorWindowA::Content&) const;   // root, zone and where the root came from
    void noteOn (int note, int velocity);
    void noteOff (int note);
    void releaseKeys();                   // Play, Stop and closing: every note of this window released
    void requestClip (const KeySound&);   // a waiting note's clip, made on a worker
    void startWaiting (const std::string& clipKey, const engine::ClipPtr&);   // the notes waiting for that clip
    void startNote (int note, engine::ClipPtr);
    void keepClip (const std::string& clipKey, const std::string& audioKey, engine::ClipPtr);
    double keyRate() const { return keyDeviceRate ? keyDeviceRate() : model.auditionDeviceRate(); }
    void checkClipRate();                 // the device rate changed: the clips kept are dropped
    void pollMidi();

    // D-40
    void loadSlices();                    // the stored markers into the session (opening)
    void save (std::function<void (bool saved)> then);   // asks about outside markers, then saveAsking
    void saveKnown (std::function<void (bool saved)> then);      // save, with no newer version elsewhere or after the choice
    void saveAsking (bool keepOutside, std::function<void (bool saved)> then);   // asks about changed slices, then saveNow
    void askMakeSlices();
    void askAsNewSample (const std::string& why, std::function<void (bool saved)> then);      // ADR-0041: a fitted slice is never saved over the slice
    void askSaveAs();
    void askExport();                     // the Export menu
    void askExportAudio (EditorAudioFormat);
    void exportAudioTo (std::filesystem::path folder, std::string name, EditorAudioFormat, bool replace);
    std::vector<std::filesystem::path> libraryRoots() const;
    std::optional<int> sourceRoot() const;   // the source's established root note, for the files made from the edit (D-59)
    std::string dragWanted() const;
    std::string dragReadyFor, dragRendering;
    std::filesystem::path dragReady;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<virt::SliceMarker> markersToStore (bool keepOutside) const;
    std::vector<virt::SliceVersion> movedSlices (std::vector<std::string>* names = nullptr) const;
    bool storesMarkers() const;           // the sample has markers here or in the library

    AppModel& model;
    std::unique_ptr<editor::EditorDocument> doc;
    editor::gui::EditorWindowA window;
    std::unique_ptr<editor::gui::EditorBinding> binding;
    std::unique_ptr<SourceWatch> sourceWatch;                       // D-63 (stream W)
    // D-74
    editor::SoundGate gate;
    editor::Headroom editPeak, originalPeak;
    std::string askedFit;                // what the open question says about Turn Down to Fit
    std::shared_ptr<std::atomic<int>> peakGeneration = std::make_shared<std::atomic<int>> (0);
    int peakRendersAsked = 0;
    bool renderPending = false;          // Play was pressed and its clip is still being made
    std::int64_t playingClipId = 0;
    double playingSeconds = 0;
    int playingSlice = -1;               // what the clip started last is: a slice, or -1
    bool playingOriginal = false;        // and which side of it
    int auditionRendersStarted = 0, pollCount = 0;
    int playRendersAsked = 0, spectrogramRendersAsked = 0, replayHeard = 0;
    bool valueDragging = false;   // a rack box is being dragged: the sound follows, the spectrogram waits for the end
    int replayWanted = 0;                // counts recipe changes: more than replayHeard means that the newest is not heard yet
    int exchangesMade = 0, placesTaken = 0;
    bool tookOver = false;               // the clip started last replaced one that played: when nothing plays now, that one had ended
    std::optional<recipe::Recipe> playingRecipe;   // what the clip started last was rendered from; nothing: the original as decoded
    int replayRunning = 0;               // the generation of the transport's render that runs, or 0
    bool replayArmed = false, replayRhythmic = false;
    juce::uint32 replayAt = 0;           // when that render, or the last one, began
    struct RenderLoad { std::atomic<int> now { 0 }, most { 0 }; };
    std::shared_ptr<RenderLoad> renderLoad = std::make_shared<RenderLoad>();
    bool startSeen = false;              // the engine has been seen playing the clip started last
    int startWaitTicks = 0;
    std::shared_ptr<std::atomic<int>> renderGeneration = std::make_shared<std::atomic<int>> (0);
    std::string spectrogramRendering;    // S-6: the recipe whose processed render is being made for the spectrogram

    // P-11: the audio the keys play, the note clips made from it, and the notes held
    std::shared_ptr<std::atomic<bool>> closing = std::make_shared<std::atomic<bool>> (false);
    std::shared_ptr<const render::RenderedAudio> keyAudio;
    std::string keyAudioKey, audioInFlight;
    std::map<std::string, std::pair<std::string, engine::ClipPtr>> noteClips;   // clip key -> (audio key, clip)
    std::size_t noteClipBytes = 0;
    double clipCacheRate = 0;            // the device rate the kept clips were made for
    std::set<std::string> clipsInFlight;
    std::map<int, int> held;             // note -> velocity: the keys down (from the window's note-on and note-off)
    std::map<int, KeySound> waiting;     // held notes whose clip is being made (each plays when its clip is ready)
    std::vector<std::pair<int, double>> sounding;   // notes started on the engine and not released, oldest first, with their clip's seconds
    const int keyBase;                   // this window's notes are engine keys keyBase + note (one voice per key); also the tile's token
    std::optional<std::int64_t> requestedVirtual;   // openAsync's virtualId
    static int nextKeyBase;
    struct MidiPoll final : juce::Timer { std::function<void()> tick; void timerCallback() override { tick(); } } midiPoll;
    std::array<bool, 128> midiDown {};
    std::string midiShown;
    bool noOutputSaid = false;
    std::optional<virt::SliceMarker> storedStart;    // the stored marker at the region start
    std::vector<virt::SliceMarker> lastStored;       // the library's markers as last read or saved here
    bool focusInside = false;            // docked: the keyboard is in the editor, not elsewhere in the main window
    struct BreakParts;
    std::shared_ptr<BreakParts> breakParts;
    class ExportHost* breakExports = nullptr;
    void sayInBreak (const std::string&);
    static EditorHost* midiTarget;       // the editor active last takes MIDI
};

} // namespace sv::gui
