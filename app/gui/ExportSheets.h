#pragma once
// Export screens (Stream F; D-51). This file belongs to Stream F. The screens are built to Stream F's
// proposed designs (design/export/png/01 to 05, docs/streams/F-mockup-approval-package.md), which the owner
// has NOT approved yet: D-51 directs them to be built now, and every open question is answered with Stream
// F's recommendation, marked provisional in docs/parallel/owner-questions/F.md. Large sheets over the
// dimmed window (proposal 5), in the approved Modular Dark style (theme colours only; B's approved buttons).
//
// - ExportHost: one per main window. Owns Stream F's export service (sv_export_app) and with it the app's
//   render store (C6). Jobs run on the model's workers; they share the service and their state, so a job
//   still running when the window closes finishes safely (it is told to stop first).
// - ExportSheet: screen 01 (settings with live checks), 02 (refusals), 05 (pack QA), and the progress and
//   final report of the export (not drawn in the mockups; in the same style).
// - ExportSheet's previews page: screen 04 (each file as the export will write it; A/B with the source, level
//   matched by default: owner question F-8, provisional).
// - KitBuilderSheet: screen 03 (pads, velocity layers, round robins, issues, program format); samples dropped
//   from the browser or the Finder onto a pad become its layers.
// Nothing here writes a file itself: the service writes only into the destination the person chose, never
// inside a library (rule 1), and only after every check passed.
#include "AppModel.h"
#include "Organisation.h"
#include "Theme.h"
#include "LoudnessView.h"
#include "sv/editor/LoudGuard.h"
#include "sv/engine/Audition.h"
#include "sv/export/ExportService.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::gui {

class ExportHost
{
public:
    explicit ExportHost (AppModel& model);
    ~ExportHost();   // asks running jobs to stop; they finish on the model's workers
    /** The service, opened on first use (null with openError() when it could not open). */
    std::shared_ptr<exp::ExportService> service();
    const std::string& openError() const { return error; }
    AppModel& appModel() { return model; }
    /** Every running job's cancel token, so closing the window stops them. */
    void track (std::shared_ptr<contracts::CancelToken> token);
    /** Where the render store lives: beside the database for a library given on the command line (tests,
        self-tests), else the platform's cache and app data folders (the kept area beside them until the
        owner decides where it goes; owner question F-12). */
    exp::ExportServiceConfig configFor() const;
private:
    AppModel& model;
    std::shared_ptr<exp::ExportService> svc;
    std::string error;
    std::vector<std::weak_ptr<contracts::CancelToken>> tokens;
};

/** Hit areas drawn in paint() and clicked in mouseUp(). */
struct Hotspot
{
    juce::Rectangle<float> area;
    std::function<void()> action;
    bool enabled = true;
    juce::String reason;   // why it is off (shown in the status line when clicked)
    juce::String name {};  // its words, where a self-test looks for it
};

class ExportSheet final : public juce::Component, private juce::Timer
{
public:
    enum class Page { settings, refusals, qa, running, report, previews };
    /** Opens the sheet over `owner` (the main window's content) for `scope`. */
    static ExportSheet* show (juce::Component& owner, ExportHost& host, exp::ExportScope scope);
    ExportSheet (ExportHost& host, exp::ExportScope scope);
    ~ExportSheet() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void close();

    // ---- the pack's name (D-59 section 6, D-61) ----
    /** The field at the top of the settings. Its text is the pack's name, as typed into the manifest. */
    juce::TextEditor& packNameField() { return nameField; }
    /** "Will be written as": the folder's or the archive's name, a dash when the name cannot be used. */
    juce::String writtenAs() const { return shownOutput; }
    /** The line under it: what was changed in the name, what is wrong with it, or that the pack is there already. */
    juce::String nameNote() const { return shownNote; }
    bool nameRefused() const { return shownBad; }
    /** The rows of "What will be written" as last laid out: "Original" or "Edited", the file's name, how it is made. */
    struct WrittenRow { juce::String kind, name, how; int indent = 0; bool bold = false; float below = 0; bool bad = false; };   // below: the height of `how` under the name; 0: beside it
    const std::vector<WrittenRow>& writtenRows() const { return written; }
    /** Where a choice with these words was last drawn, as far as it can be seen; empty: not in view. */
    juce::Rectangle<int> choiceArea (const juce::String& words) const;
    /** The lines under "Checks before anything is written", as last painted: the title, a tab, what stands under it. */
    const juce::StringArray& checksPainted() const { return checkLines; }
    juce::Button& exportButtonForTests() { return exportButton; }
    juce::Button& cancelButtonForTests() { return cancelButton; }
    juce::Button& backButtonForTests() { return backButton; }

    // ---- for the self-test and the screenshots (the same calls the controls make) ----
    void setProfile (const std::string& id);
    void setDestination (const std::filesystem::path& folder);
    void setPackage (exp::TargetKind k) { options.kind = k; replan(); }
    void setConvert (bool convert, double rate, int bits);
    void setPrograms (std::vector<exp::ProgramFormat> p) { options.programs = std::move (p); replan(); }
    void showPage (Page p);
    Page page() const { return current; }
    /** The latest planning result (none while planning). */
    const exp::PreparedExport* prepared() const { return plan.get(); }
    bool planning() const { return planningNow; }
    /** Presses Export (the refusals page when a check fails, else the export starts). */
    void pressExport();
    void pressStop();
    bool running() const { return current == Page::running; }
    const std::optional<exp::ExportOutcome>& outcome() const { return result; }
    juce::String statusLine() const { return status; }
    /** The report page's words for how the export ended: the headline's start ("Exported " only for a completed
        job) and the state ("Completed", "Completed with errors", "Stopped", "Failed"). Never "Completed" for a
        job that did not complete (D-52). */
    juce::String reportHeadline() const;
    juce::String reportStateWord() const;
    /** What the report says about reading the files back, and the names in its list as last painted, in order. */
    juce::String readBackWord() const;
    const juce::StringArray& reportRowsPainted() const { return reportRows; }
    /** How many of the plan's problems the refusals page accounted for when it was last painted: on its cards, and in
        its last line. It must be all of them. */
    std::size_t refusalsAccountedFor() const { return refusalsSaid; }
    /** "Refused by these checks", as last painted. */
    std::size_t refusedFilesShown() const { return refusedCount; }

    // ---- previews (screen 04) ----
    /** Makes (or takes from the render store) item `index`'s preview on a worker and selects it; with
        `play`, plays it as exported once it is ready. */
    void previewItem (std::size_t index, bool play);
    /** Plays the source (A) or the file as exported (B); while one plays, switching keeps the position. */
    void playSide (bool exported);
    void makeAllPreviews();
    void releasePreviews();
    void setLevelMatch (bool on);
    enum class PreviewState { none, making, made, failed };
    PreviewState previewState (std::size_t index) const;
    const exp::PreviewResult* selectedPreview() const { return shownPreview.get(); }
    bool previewBusy() const { return previewJobs > 0; }
    editor::gui::LoudPanel& loudPanel() { return loudQuestion; }
    const std::string& previewOwner() const { return pinOwner; }

private:
    juce::Rectangle<int> box() const;
    void replan();
    void timerCallback() override;
    void paintHeader (juce::Graphics&, juce::Rectangle<float> b, const juce::String& title, const juce::String& sub);
    void paintSettings (juce::Graphics&, juce::Rectangle<float> body);
    void paintWritten (juce::Graphics&, juce::Rectangle<float> area, float clipTop, float clipBottom);
    float layoutWritten (float width);      // the rows for this width (kept until the plan, the name or the width changes); their height
    void nameTyped();
    void updateNameNote();
    struct SettingsColumns { juce::Rectangle<float> left, middle, right; bool two = false; };
    SettingsColumns settingsColumns (juce::Rectangle<float> body) const;
    juce::Rectangle<float> settingsBody() const;
    void paintRefusals (juce::Graphics&, juce::Rectangle<float> body);
    void paintQa (juce::Graphics&, juce::Rectangle<float> body);
    void paintRunning (juce::Graphics&, juce::Rectangle<float> body);
    void paintReport (juce::Graphics&, juce::Rectangle<float> body);
    void paintPreviews (juce::Graphics&, juce::Rectangle<float> body);
    bool thisPlayingFor (std::size_t index) const { return index == selectedItem && playingSide && exportedSide && host.appModel().playing(); }
    static constexpr int previewButtonsTop = 594;   // the right column's actions, below the summary
    void refreshPreviewStats();
    void layoutFooter();
    void chooseDestination();
    void chooseProfile (juce::Point<int> at);
    void chooseNames (juce::Point<int> at);
    void saveQaReport();
    void startExport();

    ExportHost& host;
    exp::ExportScope scope;
    exp::ExportOptions options;
    Page current = Page::settings;
    std::shared_ptr<const exp::PreparedExport> plan;
    std::uint64_t generation = 0;
    bool planningNow = false;
    juce::TextEditor nameField;
    bool nameKnown = false;                // prefilled, or typed by the person (never overwritten then)
    double replanAtMs = 0;                 // typing: the checks run again when it pauses (0: nothing waits)
    juce::String shownOutput, shownNote;
    bool shownBad = false;
    std::vector<WrittenRow> written;
    juce::String writtenFor;               // what the rows were laid out for
    // The settings' columns, when the window is too small for them, and (3) the list of what will be written.
    float scrolled[4] = {}, contentHeight[4] = {};
    juce::Rectangle<float> columnView[4];
    float audioHeight = 380;               // the choices under the list, as last painted
    juce::StringArray checkLines;
    float paintChoice (juce::Graphics&, float x, float y, const juce::String& words, std::function<void()> action);
    void leaveOutUnavailable (bool on);
    void fitName();                        // a long name in smaller letters, so that it is seen whole
    bool keepAudio = true;
    std::shared_ptr<contracts::CancelToken> cancel;
    std::shared_ptr<exp::ExportProgress> progress;
    std::size_t refusalsSaid = 0, refusedCount = 0;
    juce::StringArray reportRows;          // reportRowsPainted
    std::optional<exp::ExportOutcome> result;
    std::optional<exp::QaReport> writtenQa;
    juce::String status, runError;
    std::vector<Hotspot> hot;
    OrgButton cancelButton { "Cancel" }, previewsButton { juce::String::fromUTF8 ("Previews\xE2\x80\xA6") }, qaButton { juce::String::fromUTF8 ("Pack QA\xE2\x80\xA6") },
              exportButton { "Export", {}, true }, backButton { "Back to the settings" }, saveButton { juce::String::fromUTF8 ("Save report\xE2\x80\xA6") },
              stopButton { "Stop" }, revealButton { "Show in Finder" }, doneButton { "Done", {}, true };
    std::unique_ptr<juce::FileChooser> chooser;
    double startedMs = 0;
    // previews
    std::string pinOwner;                    // the pins' owner: the pack project's uuid, or this sheet's own id
    bool ownOwner = false;                   // this sheet's own id: its previews are released when it closes
    std::map<std::size_t, PreviewState> states;
    std::map<std::size_t, std::string> previewErrors;
    std::size_t selectedItem = 0;
    std::shared_ptr<const exp::PreviewResult> shownPreview;
    engine::ClipPtr clipA, clipB;
    editor::SoundGate gate;                     // D-74: a very loud preview is asked about
    editor::gui::LoudPanel loudQuestion;
    bool playingSide = false, exportedSide = true, levelMatch = true;
    int previewJobs = 0;
    exp::PreviewStats stats;
    std::shared_ptr<contracts::CancelToken> previewCancel = std::make_shared<contracts::CancelToken>();
    OrgButton makeAllButton { "Make all previews" }, releaseButton { "Release previews" };
};

class KitBuilderSheet final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    /** The kit is filled from `items` (originals and virtual samples): one per pad from C1 (36), in order,
        up to 16 pads (owner question F-7: 16 pads, provisional). */
    static KitBuilderSheet* show (juce::Component& owner, ExportHost& host, std::vector<exp::ItemRef> items, std::string name);
    KitBuilderSheet (ExportHost& host, std::vector<exp::ItemRef> items, std::string name);
    ~KitBuilderSheet() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void close();

    // ---- for the self-test and the screenshots ----
    void selectPad (int index) { selected = index; repaint(); }
    /** Samples dropped on a pad (files from the browser or the Finder): each file of a registered library
        becomes a layer of the pad under the drop; files outside every library are refused, and said so. */
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int x, int y) override { dropPad = padAt ({ (float) x, (float) y }); repaint(); }
    void fileDragMove (const juce::StringArray&, int x, int y) override { dropPad = padAt ({ (float) x, (float) y }); repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropPad = -1; repaint(); }
    /** The pad's area in this component (empty when it is not drawn yet), and the pad under a point. */
    juce::Rectangle<float> padArea (int index) const { return index >= 0 && index < (int) padAreas.size() ? padAreas[(std::size_t) index] : juce::Rectangle<float>(); }
    int padAt (juce::Point<float> p) const;
    juce::String statusLine() const { return status; }
    void splitVelocityEvenly();
    void makeRoundRobin();
    void removeLayer();   // the selected pad's last layer
    void addLayer (exp::ItemRef item);
    void setFormat (exp::ProgramFormat f) { kit.format = f; replan(); }
    const exp::KitSpec& spec() const { return kit; }
    const exp::PreparedExport* prepared() const { return plan.get(); }
    bool planning() const { return planningNow; }
    std::function<void (exp::ExportScope)> onExportKit;   // opens the export sheet for the kit

private:
    juce::Rectangle<int> box() const;
    void replan();
    void timerCallback() override {}
    ExportHost& host;
    std::vector<exp::ItemRef> pool;
    std::map<exp::ItemRef, std::string> names;
    exp::KitSpec kit;
    int selected = 0;
    std::shared_ptr<const exp::PreparedExport> plan;
    std::uint64_t generation = 0;
    bool planningNow = false;
    std::vector<Hotspot> hot;
    std::vector<juce::Rectangle<float>> padAreas;
    int dropPad = -1;
    OrgButton closeButton { "Close" }, exportButton { juce::String::fromUTF8 ("Export kit\xE2\x80\xA6"), {}, true },
              addButton { juce::String::fromUTF8 ("Add layer\xE2\x80\xA6") }, splitButton { "Split velocity evenly" }, rrButton { "Make a round robin" },
              removeButton { "Remove layer" };
    juce::String status;
};

/** The Pack builder tab (Stream F's part; D-51): the pack projects and collections of the organisation,
    each with Export… and Kit builder…, and the browser's selection. The Phase 0 pack builder (metadata,
    naming template, batch variations) is not built: the panel says so. */
class PackBuilderPanel final : public juce::Component
{
public:
    PackBuilderPanel (ExportHost& host, std::function<void (exp::ExportScope)> exportScope, std::function<void (std::vector<exp::ItemRef>, std::string)> kitBuilder,
                      std::function<std::optional<exp::ExportScope>()> selection);
    void refresh();
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    /** Goes back to the browser with the selection as it is, to add samples to it or take some out (SV-BETA-011). */
    std::function<void()> onChooseInBrowse;
    /** Where its button was last drawn (empty: not drawn), for a test that clicks it. */
    juce::Rectangle<float> chooseInBrowseArea() const { return chooseArea; }
    /** The samples an export of the selection would write, as the panel names them: the real file name (a virtual
        sample's own name), and where the file is. In the order selected. */
    struct Chosen { exp::ItemRef ref; std::string name, where; };
    std::vector<Chosen> chosen() const;
    /** What the panel says will be exported, for `n` samples of which `first` is the first. */
    juce::String statement (std::size_t n, const std::string& first) const;
    /** Takes one sample out of the selection (its x). */
    void leaveOut (const exp::ItemRef& ref);
    struct Entry { exp::NodeId node; std::string name, kind; std::int64_t items = 0; int depth = 0; };
    const std::vector<Entry>& entries() const { return rows; }
private:
    ExportHost& host;
    std::function<void (exp::ExportScope)> exportScope;
    std::function<void (std::vector<exp::ItemRef>, std::string)> kitBuilder;
    std::function<std::optional<exp::ExportScope>()> selection;
    std::vector<Entry> rows;
    std::vector<Hotspot> hot;
    juce::String problem;
    /** Names and places of items[from] to items[from + count - 1] (only the rows drawn are read from the library). */
    std::vector<Chosen> describe (const std::vector<exp::ItemRef>& items, std::size_t from, std::size_t count) const;
    float scrollY = 0, contentHeight = 0;      // the whole panel, when it is taller than its place
    bool chosenScrolls = false;
    int firstChosen = 0;                       // the list of selected samples, scrolled
    juce::Rectangle<float> chosenArea, chooseArea;
};

/** The names the app shows for the catalogue's items (original file names without extension, virtual
    sample names), read on the message thread from the interface's connection (one indexed row each). */
std::map<exp::ItemRef, std::string> itemNames (AppModel& model, const std::vector<exp::ItemRef>& items);

} // namespace sv::gui
