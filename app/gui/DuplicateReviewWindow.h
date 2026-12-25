#pragma once
// The library-wide duplicate review (SV-BETA-010, D-57; Library > Review Duplicates, and the Similar tab's button).
// Exact classes only, never mixed: "Identical file" and "Same audio" (sv/similarity_service/DuplicateReview.h). The
// groups on the left; the chosen group's files on the right, each with its library, folder and drive state, and Listen,
// Show in Browser, Open in Editor, Reveal in Finder and "Keep this one" (a note to yourself, remembered). There is no
// button that deletes, moves or replaces a file, and near duplicates are not listed (E-Q3 is not answered). No approved
// screen covers it: it follows the Library Health window and the Modular Dark theme (deviation SIM-3, preview for the
// owner). Every query runs on a worker (SV-R26); only the note is written, through the interface's connection.
#include "AppModel.h"
#include "sv/similarity_service/DuplicateReview.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class DuplicateReviewWindow final : public juce::DocumentWindow
{
public:
    explicit DuplicateReviewWindow (AppModel& model);
    ~DuplicateReviewWindow() override;
    void closeButtonPressed() override { setVisible (false); }

    /** The main window's part: shows the sample in the browser, or opens it in the sample editor. */
    std::function<void (std::int64_t sampleId)> onShowInBrowser, onOpenInEditor;

    /** Reads the groups again. With a sample: chooses its group when it has one (its identical files, else same audio). */
    void refresh (std::optional<std::int64_t> showSample = {});
    /** Screenshots and tests: reads on the calling thread, so the window is complete when this returns. */
    void refreshNow (std::optional<std::int64_t> showSample = {});

    // ---- the state the window draws, for the self-test ----------------------------------------------------
    const similarity::service::DuplicateReview& review() const;
    const similarity::service::ReviewGroup* chosenGroup() const;
    void setClassFilter (std::optional<similarity::Classification> kind);
    bool loading() const;
    int loadsMade() const;
    std::optional<std::string> keep (std::int64_t sampleId, bool on);
    /** Every button's text on the right-hand side, as drawn (the self-test: none may promise to change a file). */
    juce::StringArray buttonsShown() const;
    void press (const juce::String& button, std::int64_t sampleId);

private:
    class Content;
    std::unique_ptr<Content> content;
};

} // namespace sv::gui
