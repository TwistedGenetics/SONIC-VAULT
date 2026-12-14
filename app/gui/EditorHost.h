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
// "Into collection" (not connected to Stream B's organisation), playing the keyboard (P-11).
//
// Threads: decoding and audition renders run as the model's background jobs (AppModel::startWorker),
// which the app waits for on exit; their results come back through callAsync and are dropped when the
// app is closing (AppModel::aliveFlag) or the window has gone (SafePointer).
#include "AppModel.h"
#include "EditorBinding.h"
#include "EditorWindowA.h"
#include "sv/editor/EditorDocument.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace sv::gui {

class EditorHost final : public juce::DocumentWindow, private juce::Timer
{
public:
    /** Opens the editor on a sample: its database row on this (message) thread, the audio decoded on a
        worker; `done` is called on the message thread with the window, or with the error. */
    static void openAsync (AppModel& model, std::int64_t sampleId,
                           std::function<void (std::unique_ptr<EditorHost>, std::string error)> done);

    EditorHost (AppModel& model, std::unique_ptr<editor::EditorDocument> doc);
    ~EditorHost() override;

    /** Asks to save first when there are unsaved changes; then closes (onClosed). */
    void closeButtonPressed() override;
    std::function<void (EditorHost*)> onClosed;
    /** With unsaved changes, asks "Save changes?": `then (true)` after Save (saved) or Don't Save,
        `then (false)` after Cancel or a failed save. Without, `then (true)` at once. */
    void askToSave (std::function<void (bool proceed)> then);
    /** Before quitting: asks each editor with unsaved changes in turn (askToSave); `done (true)` when every
        one may close, `done (false)` at the first Cancel (rule 4: the user's work wins). */
    static void confirmQuit (std::vector<juce::Component::SafePointer<EditorHost>> editors, std::function<void (bool quit)> done);

    std::int64_t sampleId() const { return doc->source().sampleId; }
    editor::gui::EditorWindowA& editorWindow() { return window; }
    editor::EditorDocument& document() { return *doc; }

private:
    void hostEvent (const editor::gui::EditorWindowA::Event&);
    void showIdentity();                 // name, title, versions: the host's part of the window's content
    void play (int slice = -1);          // the selected audition (A processed, B original), or one slice
    void failed (const std::string& what, const std::string& why);
    void timerCallback() override;       // the transport's position while an editor clip plays

    AppModel& model;
    std::unique_ptr<editor::EditorDocument> doc;
    editor::gui::EditorWindowA window;
    std::unique_ptr<editor::gui::EditorBinding> binding;
    int audition = 0;                    // 0 A · Processed, 1 B · Original
    bool loopOn = false;
    std::int64_t playingClipId = 0;
    double playingSeconds = 0;
    std::shared_ptr<std::atomic<int>> renderGeneration = std::make_shared<std::atomic<int>> (0);
};

} // namespace sv::gui
