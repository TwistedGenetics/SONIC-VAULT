#pragma once
// Connects the variant A window (EditorWindowA) to the engine (EditorController, sv_editor): every Event
// the window reports is applied as a Command, and the window then shows the engine's state (history,
// region, slices, loop, fades, stage rows, pitch, time, effects, refusals, recipe id and render key).
// A refused edit puts the window back to the engine's state and reports the reasons. Events the engine
// leaves to the application (save, export, play, note-on, version, name, collection, ...) go to
// onHostEvent unchanged. View-only Events (zoom, lanes, playhead, slice selection) change nothing here.
//
// Drags are one undo step: the region's Start and End drags (until "region-done") and repeated slice
// detections with the same method (the sensitivity slider) are sent as continuing Commands.
//
// The window keeps its own view state (zoom, selection, collapsed sections, panel sizes); the binding
// only replaces what the engine decides. Message thread only.
#include "EditorWindowA.h"
#include "sv/editor/EditorController.h"

namespace sv::editor::gui {

class EditorBinding
{
public:
    /** Binds and shows the controller's state at once. The window's identity texts (name, file, versions,
        collections) are the host's: set them with setContent before binding. */
    EditorBinding (EditorWindowA& window, EditorController& controller);
    ~EditorBinding();
    EditorBinding (const EditorBinding&) = delete;
    EditorBinding& operator= (const EditorBinding&) = delete;

    /** Events for the application (Applied::Kind::host). */
    std::function<void (const EditorWindowA::Event&)> onHostEvent;
    /** An edit was refused: the reasons, for the application to show. */
    std::function<void (const std::vector<std::string>&)> onRefused;
    /** Review 11, decision 7: something its own switch cannot take back is about to be done (EditorController::warningBefore). Shows the text about the stage and
        calls `answer` once; the Event is applied only on true, and only if the edit is still the one asked about. Without it nothing is applied. */
    std::function<void (const std::string& stage, const std::string& text, std::function<void (bool yes)> answer)> askFirst;
    /** Called after every Event the engine applied (recipe changed), e.g. to re-render for audition. */
    std::function<void()> onRecipeChanged;

    /** The controller's state into the window (also after the host changed the session directly). */
    void refresh();
    const Applied& lastApplied() const { return last; }

private:
    void handle (const EditorWindowA::Event&);
    void apply (const Command&, const EditorWindowA::Event&);
    EditorWindowA& window;
    EditorController& controller;
    Applied last;
    bool regionDragging = false, sliceDragging = false;
    int valueDrag = 0;   // a rack box: 0 none, 1 taken hold of, 2 its first value is set (the next ones replace it)
    std::string previousEvent;
    std::int64_t previousMethod = -1;
};

/** The window's rows from the engine's view: stage colours as in the mockup, the window's own wording
    for the reasons it has keys for (DC removal, vintage sampler, compressor). */
void applyView (const EditorView&, EditorWindowA::Content&);

} // namespace sv::editor::gui
