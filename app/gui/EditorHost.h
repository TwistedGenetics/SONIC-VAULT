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
// P-11, the keyboard: the on-screen keys, the computer keyboard and MIDI play the sample (Keys play
// Sample: the processed render at 2^((note - root)/12)) or its slices (Keys play Slices: root + i plays
// slice i). Each note's clip is made on a worker (the render once, then r8brain resampling per note,
// sv/editor/KeyboardAudition.h), kept in a bounded cache and played by the app's AuditionEngine, which only
// reads it: a key press allocates nothing on the audio thread (rule 3). The engine plays one sound at a
// time, so the keyboard is monophonic: the last note pressed sounds.
//
// Threads: decoding and audition renders run as the model's background jobs (AppModel::startWorker),
// which the app waits for on exit; their results come back through callAsync and are dropped when the
// app is closing (AppModel::aliveFlag) or the window has gone (SafePointer).
#include "AppModel.h"
#include "EditorBinding.h"
#include "EditorWindowA.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/KeyboardAudition.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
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

    /** P-11: a MIDI note's velocity (0 = not held), polled every 10 ms while this editor takes MIDI (the
        editor window active last). The app's MIDI input (any channel) unless a test replaces it. */
    std::function<int (int note)> midiSource;
    /** The note sounding from the keyboard (-1 = none) and the length in seconds of its clip, for tests. */
    int soundingNote() const { return sounding; }
    double soundingSeconds() const { return sounding >= 0 ? playingSeconds : 0; }
    /** Note clips made so far (P-11), kept within keyClipBudget bytes. */
    std::size_t noteClipCount() const { return noteClips.size(); }
    static constexpr std::size_t keyClipBudget = 256u << 20;

private:
    void hostEvent (const editor::gui::EditorWindowA::Event&);
    void showIdentity();                 // name, title, versions: the host's part of the window's content
    void play (int slice = -1);          // the selected audition (A processed, B original), or one slice
    void failed (const std::string& what, const std::string& why);
    void timerCallback() override;       // the transport's position while an editor clip plays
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
    };
    void showKeys (editor::gui::EditorWindowA::Content&) const;   // root, zone and where the root came from
    void noteOn (int note);
    void noteOff (int note);
    void requestClip (const KeySound&);   // the wanted note's clip, made on a worker
    void startNote (int note, engine::ClipPtr);
    void keepClip (const std::string& clipKey, const std::string& audioKey, engine::ClipPtr);
    void pollMidi();

    AppModel& model;
    std::unique_ptr<editor::EditorDocument> doc;
    editor::gui::EditorWindowA window;
    std::unique_ptr<editor::gui::EditorBinding> binding;
    int audition = 0;                    // 0 A · Processed, 1 B · Original
    bool loopOn = false;
    std::int64_t playingClipId = 0;
    double playingSeconds = 0;
    bool startSeen = false;              // the engine has been seen playing the clip started last
    int startWaitTicks = 0;
    std::shared_ptr<std::atomic<int>> renderGeneration = std::make_shared<std::atomic<int>> (0);
    std::string spectrogramRendering;    // S-6: the recipe whose processed render is being made for the spectrogram

    // P-11: the audio the keys play (one at a time), the note clips made from it, and the note held
    std::shared_ptr<std::atomic<bool>> closing = std::make_shared<std::atomic<bool>> (false);
    std::shared_ptr<const render::RenderedAudio> keyAudio;
    std::string keyAudioKey, audioInFlight;
    std::map<std::string, std::pair<std::string, engine::ClipPtr>> noteClips;   // clip key -> (audio key, clip)
    std::size_t noteClipBytes = 0;
    std::set<std::string> clipsInFlight;
    int wanted = -1;                     // the note held last (its clip plays when ready)
    KeySound wantedSound;
    int sounding = -1;                   // the note whose clip the engine plays
    struct MidiPoll final : juce::Timer { std::function<void()> tick; void timerCallback() override { tick(); } } midiPoll;
    std::array<bool, 128> midiDown {};
    std::string midiShown;
    bool noOutputSaid = false;
    static EditorHost* midiTarget;       // the editor active last takes MIDI
};

} // namespace sv::gui
