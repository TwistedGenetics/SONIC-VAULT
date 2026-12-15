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
// - KitBuilderSheet: screen 03 (pads, velocity layers, round robins, issues, program format).
// Nothing here writes a file itself: the service writes only into the destination the person chose, never
// inside a library (rule 1), and only after every check passed.
#include "AppModel.h"
#include "Organisation.h"
#include "Theme.h"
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
};

class ExportSheet final : public juce::Component, private juce::Timer
{
public:
    enum class Page { settings, refusals, qa, running, report };
    /** Opens the sheet over `owner` (the main window's content) for `scope`. */
    static ExportSheet* show (juce::Component& owner, ExportHost& host, exp::ExportScope scope);
    ExportSheet (ExportHost& host, exp::ExportScope scope);
    ~ExportSheet() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void close();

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

private:
    juce::Rectangle<int> box() const;
    void replan();
    void timerCallback() override;
    void paintHeader (juce::Graphics&, juce::Rectangle<float> b, const juce::String& title, const juce::String& sub);
    void paintSettings (juce::Graphics&, juce::Rectangle<float> body);
    void paintRefusals (juce::Graphics&, juce::Rectangle<float> body);
    void paintQa (juce::Graphics&, juce::Rectangle<float> body);
    void paintRunning (juce::Graphics&, juce::Rectangle<float> body);
    void paintReport (juce::Graphics&, juce::Rectangle<float> body);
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
    bool keepAudio = true;
    std::shared_ptr<contracts::CancelToken> cancel;
    std::shared_ptr<exp::ExportProgress> progress;
    std::optional<exp::ExportOutcome> result;
    std::optional<exp::QaReport> writtenQa;
    juce::String status, runError;
    std::vector<Hotspot> hot;
    OrgButton cancelButton { "Cancel" }, previewsButton { juce::String::fromUTF8 ("Previews\xE2\x80\xA6") }, qaButton { juce::String::fromUTF8 ("Pack QA\xE2\x80\xA6") },
              exportButton { "Export", {}, true }, backButton { "Back to the settings" }, saveButton { juce::String::fromUTF8 ("Save report\xE2\x80\xA6") },
              stopButton { "Stop" }, revealButton { "Show in Finder" }, doneButton { "Done", {}, true };
    std::unique_ptr<juce::FileChooser> chooser;
    double startedMs = 0;
};

class KitBuilderSheet final : public juce::Component, private juce::Timer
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
    void splitVelocityEvenly();
    void makeRoundRobin();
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
};

/** The names the app shows for the catalogue's items (original file names without extension, virtual
    sample names), read on the message thread from the interface's connection (one indexed row each). */
std::map<exp::ItemRef, std::string> itemNames (AppModel& model, const std::vector<exp::ItemRef>& items);

} // namespace sv::gui
