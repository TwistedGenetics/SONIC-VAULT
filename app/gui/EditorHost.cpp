#include "EditorHost.h"
#include "StorageInfo.h"
#include "sv/core/Embedded.h"
#include "sv/core/Log.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/platform/Platform.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
#include <set>
#include <cmath>
#include <cstdio>

SV_DECLARE_EMBEDDED (gui)

namespace sv::gui {

namespace {

using W = editor::gui::EditorWindowA;

// The editor's own drawing uses DM Sans like the rest of the app (embedded in the app, sv_embed_files).
// They are released in the app's shutdown(), before JUCE (editor::gui::Theme::releaseFonts).
void loadEditorFonts()
{
    if (editor::gui::Theme::loadedFonts() == 4) return;
    const char* files[] = { "DMSans-Regular.ttf", "DMSans-Medium.ttf", "DMSans-SemiBold.ttf", "DMSans-Bold.ttf" };
    for (int i = 0; i < 4; ++i)
        if (const auto* f = embedded::gui::find (files[i])) editor::gui::Theme::loadFont (i, f->data, f->size);
}

// "14 Dec 02:31" in local time, from the database's UTC ISO 8601 text.
std::string whenText (const std::string& iso)
{
    const auto t = juce::Time::fromISO8601 (juce::String (iso));
    if (t.toMilliseconds() == 0) return iso;
    return t.formatted ("%d %b %H:%M").toStdString();
}

std::string clock (double seconds)
{
    if (seconds < 0) seconds = 0;
    const int m = (int) (seconds / 60);
    char buf[32];
    std::snprintf (buf, sizeof buf, "%d:%06.3f", m, seconds - 60.0 * m);
    return buf;
}

// True on the editor's own branch and in the integrated app alike: the editor is not wired to these yet.
const std::string kRender = "Render to store is not connected to the render store (C6, Stream F) in the editor yet.";

// Stream B's slice commands store recipes and versions through the editor's recipe store (ADR-0031: B writes,
// sv_virtual does not link sv_editor, so the editor passes this adapter)
struct RecipeStoreSlices final : virt::SliceRecipeStore
{
    Result<std::int64_t> createSlice (db::Database& db, std::int64_t src, const std::string& name, const recipe::Recipe& r, std::int64_t sliced) override
    {
        auto v = editor::RecipeStore (db).create (src, name, r, sliced);
        if (! v) return v.error();
        return v->id;
    }
    Result<void> saveVersion (db::Database& db, std::int64_t id, const recipe::Recipe& r, const std::string& note) override
    {
        auto v = editor::RecipeStore (db).save (id, r, note);
        if (! v) return v.error();
        return {};
    }
};

std::string rootSourceText (recipe::RootSource s)
{
    switch (s)
    {
        case recipe::RootSource::user: return "set by you";
        case recipe::RootSource::detected: return "detected";
        case recipe::RootSource::embedded: return "from the file";
        case recipe::RootSource::filename: return "from the file name";
    }
    return "set by you";
}

} // namespace

void EditorHost::loadFonts() { loadEditorFonts(); }

EditorHost* EditorHost::midiTarget = nullptr;
int EditorHost::nextKeyBase = 0;

namespace {

std::string notThere (AppModel&, std::int64_t sampleId, const std::string& name);

/** Why a sample could not be opened, for a person (SV-ENG-004). The technical error goes to the log, where support can
    read it. `fileThere` was asked on a worker; a file that is there and still does not open keeps the decoder's reason. */
std::string openProblem (AppModel& model, std::int64_t sampleId, const std::string& name, bool fileThere, const Error& e)
{
    log::warning ("the sample editor could not open sample " + std::to_string (sampleId) + " (" + e.code + "): " + e.message);
    if (e.code == "not_found") return "This file is no longer in the library. Refresh the list you came from.";
    if (fileThere || e.code == "cloud_placeholder") return e.message;   // in the cloud: its own words say what to do
    return notThere (model, sampleId, name);
}

/** Why a file of the library is not there, for a person. */
std::string notThere (AppModel& model, std::int64_t sampleId, const std::string& name)
{
    const auto access = model.samplePath (sampleId).access;
    if (access == library::FileAccess::libraryOffline || access == library::FileAccess::targetUnavailable)
        return name + " is on a drive that is not connected. Connect the drive and try again.";
    return name + " was not found where the library expects it. Rescan the library.";
}

} // namespace

void EditorHost::openAsync (AppModel& model, std::int64_t sampleId, std::function<void (std::unique_ptr<EditorHost>, std::string)> done,
                            std::optional<std::int64_t> virtualId, EditorDock dock)
{
    auto info = editor::EditorDocument::sourceInfo (model.database(), sampleId, model.absolutePath (sampleId));
    if (! info) { done (nullptr, openProblem (model, sampleId, {}, true, info.error())); return; }
    const auto alive = model.aliveFlag();
    model.startUrgent ([&model, alive, source = *info, ready = std::move (done), virtualId, dock = std::move (dock)]
    {
        // the whole source decoded, its PCM hash and its waveform levels made: off the message thread
        auto decoded = editor::EditorDocument::decode (source);
        std::error_code ec;
        const bool there = decoded || std::filesystem::exists (source.file, ec);
        juce::MessageManager::callAsync ([&model, alive, source, decoded, there, ready, virtualId, dock]
        {
            if (! alive->load()) return;   // the app is closing: nothing here may touch the model
            if (! decoded) { ready (nullptr, openProblem (model, source.sampleId, source.fileName, there, decoded.error())); return; }
            auto doc = editor::EditorDocument::open (model.database(), source, *decoded, virtualId, editor::openRuleInForce, model.schema11());
            if (! doc) { ready (nullptr, doc.error().message); return; }
            auto host = std::make_unique<EditorHost> (model, std::move (*doc), dock);
            host->requestedVirtual = virtualId;
            ready (std::move (host), {});
        });
    });
}

EditorHost::EditorHost (AppModel& m, std::unique_ptr<editor::EditorDocument> d, EditorDock place)
    : juce::DocumentWindow ("Sample Editor", editor::gui::Theme::colours().base, juce::DocumentWindow::allButtons), model (m), doc (std::move (d)),
      keyBase ((nextKeyBase++ % 1000000) * 128)   // P-11: each window its own engine keys, so one window's note-off never releases another's
{
    dock = std::move (place);
    loadEditorFonts();
    setUsingNativeTitleBar (true);
    window.setDrawsTitleBar (false);   // the system title bar is the mockup's title bar
    window.setHostConnected (true);
    window.setHostUnavailable ("render", kRender);
    window.setHostUnavailable ("export", "");   // SV-BETA-012: Export Audio needs no export screen
    dragFolder = draggedAudioFolder();
    window.onTilePointerOver = [this] { prepareDragFile(); };
    window.setHostUnavailable ("tile", "");   // doc 10: the tile adds the virtual sample to a sidebar folder or collection
    window.setHostUnavailable ("slices-to-virtual", "");   // D-40: this host stores slices (Stream B's commands)
    // doc 10: the tile drags this window's virtual sample into the main window's sidebar (an in-app drag, which the
    // sidebar's folders and collections accept); a drop comes back through MainWindow to addToOrganisation()
    window.tileDrag = [this] (juce::Component& tile)
    {
        startDragging (tileDragDescription(), &tile, juce::ScaledImage(), true);   // true: into the main window
        return true;
    };

    W::Content c;
    const auto pcm = doc->pcm();
    c.pcm = pcm;
    c.levels = doc->levels();
    c.viewFrom = 0;
    c.viewTo = (double) pcm->frames();
    c.sourceFile = doc->source().fileName;
    c.midiDevice = "none";
    c.midiChannel = 0;                // the app takes notes from every channel
    c.midiActivity = { false, false, false, false };
    c.keysOn.clear();
    c.keys = { 41, 79, 60, std::nullopt, true, std::nullopt };
    showKeys (c);
    c.position = clock (0);
    window.setContent (c);
    loadSlices();
    binding = std::make_unique<editor::gui::EditorBinding> (window, doc->controller());
    binding->onHostEvent = [this] (const W::Event& e) { hostEvent (e); };
    binding->onRecipeChanged = [this] { showSaveAndAddSoon(); showIdentity(); showHonestly(); followPeak(); recipeChangedWhilePlaying(); if (window.wavTile().isMouseOver()) prepareDragFile(); };
    binding->onRefused = [this] (const std::vector<std::string>& why) { window.showRefusal (why); };   // PB: the reason, in the window
    binding->askFirst = [this] (const std::string& stage, const std::string& text, std::function<void (bool)> answer) { askSwitchOff (stage, text, std::move (answer)); };
    // D-74: the question before a very loud sound, Turn Down to Fit, Clear
    gate.onAsk = [this] (const engine::ClipLevel&) { askLoud(); };
    gate.onWithdrawn = [this] { window.takeBackQuestion(); };
    gate.onRefused = [this] (const std::string& why) { if (breakShown()) sayInBreak ("This sound does not play: " + why + "."); else window.showHint ("This sound does not play: " + why + "."); };
    window.onTurnDown = [this] { turnDownToFit(); };
    window.onClearOutput = [this] { model.clearOutputReport(); showLoudness(); };
    originalPeak.wanted (editor::originalSoundName);
    showIdentity();
    // S-6: the spectrogram's lanes are computed as the model's background jobs, their results posted back here
    // (dropped when the app is closing); the processed side is rendered on a worker when the tab asks for it
    // D-63 (stream W): what is known of the original file, in the chip and the Source stage; and how much stereo the region holds is measured by the same jobs
    sourceWatch = std::make_unique<SourceWatch> (model, window, *doc, [this] (std::string note) { doc->controller().setSourceNote (std::move (note)); binding->refresh(); showIdentity(); });
    window.setOutputChannels (model.outputChannels());
    window.setSpectrogramJobs ([this] (std::function<void()> job) { model.startUrgent (std::move (job)); },
                               [alive = model.aliveFlag()] (std::function<void()> f) { juce::MessageManager::callAsync ([alive, f] { if (alive->load()) f(); }); });
    window.onProcessedAudioWanted = [this] { renderForSpectrogram(); };

    setContentNonOwned (&window, false);
    setResizable (true, false);
    setResizeLimits (W::dockedMinimumWidth, W::dockedMinimumHeight, 16384, 16384);     // D-61: as small as inside the main window, where every control still has its place
    placeWindow();
    connectSaveAndAdd();
    showIdentity();
    juce::Desktop::getInstance().addFocusChangeListener (this);
    if (! prefersWindow && dockFits()) setDocked (true);     // D-61: beside the folders when there is room
    else
    {
        setVisible (true);
        showPlacement();
        window.grabKeyboardFocus();
    }

    // D-62: the editor opens stopped, and whatever sounded ends: a list's sample, also one started since this was asked for, or another editor's edit
    model.stopEverySound();
    // P-11: MIDI reaches the editor active last, polled from the app's note state
    midiTarget = this;
    midiSource = [this] (int note) { return model.noteVelocity (note); };
    for (int n = 0; n < 128; ++n) midiDown[(size_t) n] = midiSource (n) > 0;   // a key held since before is not a note for this editor
    midiPoll.tick = [this] { pollMidi(); };
    window.onKeysChanged = [this] { keysChanged(); };
    versionSeen = newestVersion();
    midiPoll.startTimer (10);
    showTransport();
    showHonestly();
    followPeak();
    placing = false;
}

EditorHost::~EditorHost()
{
    juce::Desktop::getInstance().removeFocusChangeListener (this);
    midiPoll.stopTimer();
    window.setCover (nullptr);
    breakParts.reset();                // D-74: before the session it shows
    if (midiTarget == this) midiTarget = nullptr;
    gate.withdraw();
    peakGeneration->fetch_add (1);
    closing->store (true);             // key renders still running stop early
    stopTimer();
    renderGeneration->fetch_add (1);   // renders still running are no longer wanted
    releaseKeys();                     // P-11: this window's notes fade out
    if (transportPlaying() || (playingClipId != 0 && ! startSeen)) model.stop();   // never the browser's sound
    binding.reset();
    leaveDock();
    clearContentComponent();
}

float EditorHost::scaleFor (float chosen, float w, float h)
{
    if (chosen <= 1.0f) return chosen;
    const float fits = std::min (w / (float) W::minimumWidth, (h - 32.0f) / (float) (W::minimumHeight - W::titleBarHeight));   // 32: the system title bar
    return juce::jlimit (1.0f, chosen, fits);
}

float EditorHost::getDesktopScaleFactor() const
{
    const float chosen = juce::Desktop::getInstance().getGlobalScaleFactor();
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (d == nullptr) return chosen;
    return scaleFor (chosen, (float) d->userBounds.getWidth() * chosen, (float) d->userBounds.getHeight() * chosen);   // userBounds are in the app's scaled units
}

void EditorHost::fitDisplay()
{
    const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (d == nullptr || isFullScreen()) return;
    const float k = juce::Desktop::getInstance().getGlobalScaleFactor() / getDesktopScaleFactor();   // the app's units to this window's
    const auto area = (d->userBounds.toFloat() * k).toNearestInt();
    // held when it is larger than the display, or when its title bar's beginning is on none of the displays (it may be on another one)
    bool titleSeen = false;
    for (const auto& other : juce::Desktop::getInstance().getDisplays().displays)
        titleSeen = titleSeen || (other.userBounds.toFloat() * k).contains (getBounds().toFloat().getTopLeft().translated (0, -1));
    if (getWidth() > area.getWidth() || getHeight() > area.getHeight() || ! titleSeen)
    {
        const juce::ScopedValueSetter<bool> own (placing, true);
        setBounds (heldOn (area, getBounds()));
        placedAt = juce::Time::getMillisecondCounter();
    }
}

void EditorHost::parentSizeChanged()
{
    juce::DocumentWindow::parentSizeChanged();
    if (getWidth() > 0 && juce::Desktop::getInstance().getGlobalScaleFactor() > 1.0f) fitDisplay();
}

void EditorHost::showIdentity()
{
    auto c = window.content();
    c.sampleName = doc->name();
    c.titleDetail = doc->titleDetail();
    c.renderKey = doc->controller().view().renderKey;
    c.dragFileName = doc->name() + ".wav";
    c.newEdit = ! doc->virtualSample().has_value();
    if (doc->virtualSample()) c.variations.clear(); else c.variations = variations;   // SV-ENG-007: a new edit names the versions there are
    c.versions.clear();
    const auto& vs = doc->versions();
    const auto current = doc->controller().session().recipeHash();   // one hash, of the current recipe
    c.openVersion = -1;
    for (std::size_t i = 0; i < vs.size(); ++i)
    {
        const bool isCurrent = vs[i].recipeHash == current;   // each version carries its hash: no reads here
        if (isCurrent && c.openVersion < 0) c.openVersion = (int) i;
        c.versions.push_back ({ "v" + std::to_string (vs[i].seq), whenText (vs[i].savedAt), isCurrent ? "open" : "load" });
    }
    if (c.openVersion < 0) c.openVersion = 0;
    showKeys (c);
    {
        const auto ids = doc->controller().session().sliceIds();   // D-40: "Slices -> N" counts the slices not made yet
        c.slicesToMake = (int) std::count_if (ids.begin(), ids.end(), [] (const auto& id) { return ! id.has_value(); });
    }
    window.setContent (std::move (c));
    unsavedShown = unsaved();
    setName (juce::String::fromUTF8 ((window.windowTitle() + (unsavedShown ? " \xe2\x80\x94 Edited" : "")).c_str()));
}

void EditorHost::connectExport (std::function<void (std::int64_t, std::string)> f)   // Stream F hook (D-51)
{
    exportHook = std::move (f);
}

void EditorHost::failed (const std::string& what, const std::string& why)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (what.c_str()), juce::String::fromUTF8 (why.c_str()));
}

void EditorHost::hostEvent (const W::Event& e)
{
    if ((e.name == "save" || e.name == "save-as") && model.writesBlocked())
    {
        failed ("Could not save", *model.writesBlocked());   // SV-R26: an organisation job holds the library (AppModel::writesBlocked)
        return;
    }
    if (e.name == "value-drag")
    {
        valueDragging = e.a != 0;
        if (! valueDragging && gate.holding()) { gate.onlyFor (soundsNow()); gate.release(); }      // D-74: let go: now the question about what was not heard on the way
        if (! valueDragging && window.showsSpectrogram() && ! hearsOriginal()) renderForSpectrogram();
        return;
    }
    if (e.name == "save") save ([] (bool) {});
    else if (e.name == "save-as") askSaveAs();
    else if (e.name == "slices-to-virtual") askMakeSlices();
    else if (e.name == "version")
    {
        if (auto r = doc->openVersion ((std::size_t) e.a); ! r) failed ("Could not open the version", r.error().message);
        else versionSeen = newestVersion();          // chosen from the list, which shows them all
        binding->refresh();
        showIdentity();
    }
    else if (e.name == "export") askExport();
    else if (e.name == "close") closeButtonPressed();
    else if (e.name == "audition") { gate.withdraw(); showHonestly(); followPeak(); if (transportPlaying()) play (playingSlice, true); }   // A/B is heard at once
    else if (e.name == "play") { if (e.a != 0 || soundTaken()) play(); else stopPlaying(); }
    else if (e.name == "play-slice") play ((int) e.a);
    else if (e.name == "stop") stopPlaying();
    else if (e.name == "loop") model.setLoop (e.a != 0);   // the app has one repeat setting; the button shows it (showTransport)
    else if (e.name == "note-on") noteOn ((int) e.a, (int) e.b);
    else if (e.name == "note-off") noteOff ((int) e.a);
    showTransport();
}

// D-58: the window never lets the original pass for the edit. While the recipe has a stage that cannot be rendered, A is
// unavailable, B is what is selected and heard, and this notice names the stage and says so.
void EditorHost::showHonestly()
{
    const auto& why = window.content().refusals;
    if (why.empty()) { window.setStandingNotice ({}); return; }
    std::string t = "Your edit cannot be played, exported or dragged out: ";
    for (std::size_t i = 0; i < why.size(); ++i) t += (i ? "; " : "") + why[i];
    // Review 11: the original is named; and an effect that cannot be rendered here has no switch that works, so none is offered
    const auto& fx = window.content().effects;
    const bool noSwitch = std::any_of (fx.begin(), fx.end(), [] (const auto& f) { return f.state == editor::gui::StageState::on && ! f.unavailable.empty(); });
    window.setStandingNotice (t + ". Play and the keys give the ORIGINAL, " + doc->source().fileName
                              + (noSwitch ? ", until that stage is undone or an earlier version is opened." : ", until that stage is switched off or undone."));
}

// D-71 (Review 11, decision 7): before a stage without controls is switched off. No Return key: it is not to happen by habit.
void EditorHost::askSwitchOff (const std::string& stage, const std::string& text, std::function<void (bool)> answer)
{
    auto* w = new juce::AlertWindow ("Switch off the " + juce::String::fromUTF8 (stage.c_str()).toLowerCase() + "?", juce::String::fromUTF8 (text.c_str()), juce::MessageBoxIconType::WarningIcon, &window);
    w->addButton ("Switch Off", 1);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<EditorHost> (this), answer = std::move (answer)] (int result) { if (safe != nullptr) answer (result == 1); }), true);
}

void EditorHost::stopPlaying()
{
    gate.withdraw();
    renderGeneration->fetch_add (1);
    renderPending = false;
    releaseKeys();
    model.stop();
    // The engine stops at its next audio block. The buttons must not wait for that: a click on Play that is handled before the
    // next poll found Play still lit, and was taken as another Stop.
    stopTimer();
    playingClipId = 0;
    showTransport();
}

bool EditorHost::keyPressed (const juce::KeyPress& k)
{
    if (! isSpace (k)) return juce::DocumentWindow::keyPressed (k);
    spacePressed();
    return true;
}

void EditorHost::keysChanged() { if (spaceHeld && ! window.keyIsDown (juce::KeyPress::spaceKey)) spaceHeld = false; }

void EditorHost::spacePressed()
{
    if (std::exchange (spaceHeld, true) || window.placePicker().isVisible()) return;       // let go: keysChanged
    if (renderPending || (transportPlaying() && ! soundTaken())) stopPlaying(); else playShown();
    showTransport();
}

void EditorHost::togglePlay()
{
    if (model.playing() || renderPending || transportPlaying()) stopPlaying();
    else playShown();
    showTransport();
}

void EditorHost::recipeChangedWhilePlaying()
{
    if (gate.holding()) gate.onlyFor (soundsNow());      // D-74: what waits for an answer was an earlier state of the edit
    if (! transportPlaying() && ! renderPending) return;
    if (! playingOriginal && ! window.content().refusals.empty())
    {
        // the sound playing is an edit that no longer renders: it stops, it does not turn into something else
        renderGeneration->fetch_add (1);
        renderPending = false;
        model.stop();
        return;
    }
    if (playingOriginal && playingSlice < 0) return;   // the original does not depend on the edit
    const int wanted = ++replayWanted;
    if (valueDragging) { replayInRhythm(); return; }   // a sweep is heard on its way, not only where it pauses
    juce::Timer::callAfterDelay (120, [safe = juce::Component::SafePointer<EditorHost> (this), wanted]
    {
        if (safe != nullptr && safe->replayWanted == wanted && safe->transportPlaying()) safe->play (safe->playingSlice, true);
    });
}

// D-59: while a rack box moves, the newest value is rendered every replayRhythmMs. One render runs; what changes meanwhile waits as
// "the recipe as it is then", so nothing piles up: a render longer than the rhythm sets the pace, and the last value is always heard.
void EditorHost::replayInRhythm()
{
    if (replayRunning != 0 || replayArmed) return;   // its end, or the timer, takes the newest value
    replayArmed = true;
    const auto since = (int) std::min<juce::uint32> (replayRhythmMs, juce::Time::getMillisecondCounter() - replayAt);
    juce::Timer::callAfterDelay (std::max (1, replayRhythmMs - since), [safe = juce::Component::SafePointer<EditorHost> (this)]
    {
        if (safe == nullptr) return;
        safe->replayArmed = false;
        if (safe->replayRunning != 0 || ! safe->auditionPending() || ! safe->transportPlaying()) return;
        if (! safe->hearsOriginal() && ! safe->window.content().refusals.empty()) return;
        safe->replayRhythmic = true;
        safe->play (safe->playingSlice, true);
    });
}

/** B: the slice of the original, nothing applied to it. */
static recipe::Recipe originalSlice (const recipe::Recipe& r)
{
    auto plain = recipe::makeNeutral ({ r.source.sampleUuid, r.source.audioHash, r.source.sampleRate, r.source.channels, r.source.frames });
    plain.region.startFrame = r.region.startFrame;
    plain.region.endFrame = r.region.endFrame;
    return plain;
}

void EditorHost::play (int slice, bool keepPosition)
{
    if (! model.canAudition()) { failed ("No audio output", "The app has no audio device open (Audio, MIDI and Preferences)."); return; }
    const auto& refusals = window.content().refusals;
    const bool processed = slice != originalPart && ! hearsOriginal();
    if (processed && ! refusals.empty())   // the window has switched to B by now; never the original in A's name
    {
        failed ("Your edit cannot be played", refusals[0]);
        return;
    }
    recipe::Recipe r = doc->controller().recipe();
    if (slice >= 0)
    {
        const auto slices = doc->controller().session().sliceRecipes();
        if (slice >= (int) slices.size()) return;
        r = slices[(std::size_t) slice];
        if (! processed) r = originalSlice (r);
    }
    else if (slice == originalPart) r = originalSlice (r);      // asked about like B: EditorDocument::originalPartClip marks it as the original
    const double rate = model.auditionDeviceRate();
    const std::int64_t clipId = clipIdFor (processed);
    const int generation = renderGeneration->fetch_add (1) + 1;
    sourceWatch->look();                 // D-63 (stream W): on a worker, beside the render
    if (! keepPosition)
    {
        releaseKeys();                   // Play replaces the notes from the keys
        renderPending = true;
    }
    const int editsBefore = replayWanted;
    ++playRendersAsked;
    const bool rhythmic = std::exchange (replayRhythmic, false);
    replayRunning = generation;
    replayAt = juce::Time::getMillisecondCounter();
    auto gen = renderGeneration;
    juce::Component::SafePointer<EditorHost> safe (this);
    model.startUrgent ([safe, gen, generation, stops = model.everySoundStops(), processed, slice, keepPosition, editsBefore, rhythmic, load = renderLoad, rec = r, pcm = doc->pcm(), rate, clipId]
    {
        engine::ClipPtr clip;
        std::optional<render::PeakReport> report;
        std::string error;
        const int running = ++load->now;
        for (int m = load->most; running > m && ! load->most.compare_exchange_weak (m, running);) {}
        if (processed || slice >= 0 || slice == originalPart)
        {
            // a newer play, a stop or closing the window cancels this render (polled between its stages)
            struct Ticket { const std::atomic<int>* gen; int generation; } ticket { gen.get(), generation };
            const render::CancelCheck stale { &ticket, [] (const void* t)
            {
                const auto* k = static_cast<const Ticket*> (t);
                return k->gen->load() != k->generation;
            } };
            render::PeakReport loud;
            auto made = slice == originalPart ? editor::EditorDocument::originalPartClip (pcm, rec, rate, clipId, stale)
                                              : editor::EditorDocument::processedClip (pcm, rec, rate, clipId, stale, &loud);
            if (made) { clip = *made; report = loud; } else error = made.error().message;
        }
        else clip = editor::EditorDocument::originalClip (*pcm, rate, clipId);
        --load->now;
        juce::MessageManager::callAsync ([safe, gen, generation, stops, clip, report, error, processed, slice, keepPosition, editsBefore, rhythmic, rec]
        {
            if (safe != nullptr && safe->replayRunning == generation) safe->replayRunning = 0;
            if (safe == nullptr || gen->load() != generation) return;   // closed, or a newer play replaced it
            safe->renderPending = false;
            if (stops != safe->model.everySoundStops()) { safe->showTransport(); return; }   // D-62: another editor was opened meanwhile
            if (! clip) { safe->showTransport(); safe->failed ("Could not play", error); return; }
            safe->replayHeard = editsBefore;                                     // heard now, or held until the question is answered
            if (report && processed && slice < 0) { safe->editPeak.measured (clip->level->sound, *report); safe->showLoudness(); }
            if (keepPosition && ! safe->transportPlaying()) { safe->showTransport(); return; }   // it ended meanwhile: nothing starts by itself
            const bool otherSide = keepPosition && safe->playingOriginal == processed;
            // D-74: through the question before a very loud sound. Until it is answered the last sound goes on; never the original under A's name, or the edit under B's
            const auto outcome = safe->gate.offer (editor::SoundGate::Way::transport, clip, [safe, stops, processed, slice, keepPosition, rec, clip] (editor::LoudGuard::Pass pass)
            {
                if (safe == nullptr) return;
                using Engine = engine::AuditionEngine;
                bool same = false;
                auto place = Engine::Place::source;
                auto curve = Engine::Curve::equalPower;
                const bool takeOver = keepPosition && safe->transportPlaying();  // answered after the old sound had ended: from the beginning, as Play
                // ADR-0042: the audio thread takes the place, from what sounds when the clip arrives. Here only what the two sounds are to each other.
                if (takeOver && processed && ! safe->playingOriginal && slice == safe->playingSlice && safe->playingRecipe)
                {
                    same = editor::sameSoundSamePlace (*safe->playingRecipe, rec);
                    if (editor::sameSoundOtherCrop (*safe->playingRecipe, rec)) curve = Engine::Curve::equalGain;
                    if (safe->playingRecipe->region.reverse != rec.region.reverse) place = Engine::Place::time;   // Reverse goes on after the same time, as before
                }
                ++safe->auditionRendersStarted;
                safe->playingSlice = slice;
                safe->playingRecipe = rec;
                safe->playingOriginal = ! processed;
                safe->playingClipId = clip->sampleId;
                safe->playedAtStops = stops;
                safe->playingSeconds = clip->sampleRate > 0 ? (double) clip->frames() / clip->sampleRate : 0;
                const char* what = processed ? "the sample editor: A, processed" : "the sample editor: B, the original";
                if (takeOver)
                {
                    ++(same ? safe->exchangesMade : safe->placesTaken);
                    safe->model.exchangeEditorClip (pass, safe->model.looping(), place, curve, ! same, what);
                }
                else safe->model.playEditorClip (pass, safe->model.looping(), 0, what);
                safe->tookOver = takeOver;
                safe->startSeen = false;
                safe->startWaitTicks = 0;
                safe->startTimerHz (30);
            }, safe->valueDragging);
            if (outcome != editor::SoundGate::Outcome::started)
            {
                if (otherSide) { safe->model.stop(); safe->stopTimer(); safe->playingClipId = 0; }
                safe->showTransport();
            }
            if (safe->replayWanted != editsBefore)   // edited while this was rendered
            {
                if (rhythmic || safe->valueDragging) safe->replayInRhythm();
                else safe->recipeChangedWhilePlaying();
            }
        });
    });
}

void EditorHost::renderForSpectrogram()
{
    const auto hash = doc->controller().session().recipeHash();
    if (hash == spectrogramRendering || ! window.content().refusals.empty()) return;   // already on its way, or no render to make
    if (valueDragging) return;   // one render when the box is let go, not one for each value on the way
    ++spectrogramRendersAsked;
    spectrogramRendering = hash;
    const auto& r = doc->controller().recipe();
    juce::Component::SafePointer<EditorHost> safe (this);
    const auto alive = model.aliveFlag();
    model.startUrgent ([safe, alive, hash, rec = r, pcm = doc->pcm(), closing = closing]
    {
        const render::CancelCheck stop { closing.get(), [] (const void* f) { return static_cast<const std::atomic<bool>*> (f)->load(); } };
        auto made = render::renderAudio (*pcm, rec, {}, stop);
        std::shared_ptr<render::SourcePcm> out;
        if (made)
        {
            out = std::make_shared<render::SourcePcm>();
            out->sampleRate = made->sampleRate;
            for (const auto& c : made->channels) out->channels.emplace_back (c.begin(), c.end());   // float, as the analysis reads it
        }
        juce::MessageManager::callAsync ([safe, alive, hash, rec, out]
        {
            if (! alive->load() || safe == nullptr) return;
            if (safe->spectrogramRendering == hash) safe->spectrogramRendering.clear();
            if (out == nullptr) return;   // refused or cancelled: the tab keeps saying it is not ready
            safe->window.setProcessedAudio (out, hash, rec.region.startFrame, rec.region.endFrame, render::timelineRatio (rec), rec.region.reverse, render::slicePlaces (rec));
        });
    });
}

void EditorHost::timerCallback()
{
    if (! model.playing())
    {
        // the engine takes a new clip at its next audio block: "not playing" before it has been seen
        // playing is not the end (for up to a second), or a note would lose its key before it sounds
        if (! startSeen && ! tookOver && ++startWaitTicks < 30) return;
        stopTimer();
        playingClipId = 0;
        showTransport();
        return;
    }
    if (model.playingClipId() != playingClipId)   // another sound took the engine (the browser, another editor)
    {
        if (! startSeen && ++startWaitTicks < 30) return;
        stopTimer();
        playingClipId = 0;
        showTransport();
        return;
    }
    startSeen = true;
    window.transportView().setPosition (clock (model.positionSeconds()), "/ " + clock (playingSeconds) + (playingOriginal ? " \xc2\xb7 original" : " \xc2\xb7 processed"));
}

void EditorHost::showTransport()
{
    auto& t = window.transportView();
    const bool now = transportPlaying();
    t.setPlaying (now);
    t.setLooping (model.looping());
    if (renderPending && ! now) t.setPosition ("Preparing\xe2\x80\xa6", "");
    else if (! now && t.positionText().rfind ("Preparing", 0) == 0) t.setPosition (clock (0), "");
}

void EditorHost::activeWindowStatusChanged()
{
    juce::DocumentWindow::activeWindowStatusChanged();
    if (! isActiveWindow()) return;
    midiTarget = this;
    if (sourceWatch) sourceWatch->look();        // D-63 (stream W)
    model.stopBrowserSound();   // D-62: back from the lists. While their sound went on, edits here changed nothing that was heard
    refreshSliceLinks();   // D-40: Edit > Undo in the main window may have removed slices made here
}

// ------------------------------------------------------------------------------------------ P-11: keys
void EditorHost::showKeys (W::Content& c) const
{
    // the root: the recipe's (with where it came from), otherwise MIDI 60
    const auto& rn = doc->controller().recipe().pitch.rootNote;
    int root = 60;
    c.rootSource = "default";
    if (rn.hasValue())
    {
        root = (int) std::clamp<std::int64_t> (rn.value->midi, 0, 127);
        c.rootSource = rootSourceText (rn.value->source);
    }
    c.keys.root = root;
    c.keys.zone = editor::defaultZone (root);
}

void EditorHost::noteOn (int note, int velocity)
{
    held[note] = std::clamp (velocity, 1, 127);   // the window reports 1..127
    if (! model.canAudition())
    {
        // said once per window: a keyboard player would otherwise get a message for every key
        if (! noOutputSaid) failed ("No audio output", "The app has no audio device open (Audio, MIDI and Preferences).");
        noOutputSaid = true;
        return;
    }
    checkClipRate();   // the device's rate changed: the clips are made again at the new one
    const auto& c = window.content();
    const bool slicesMode = window.keysPlaySlices();
    std::vector<recipe::Recipe> slices;
    if (slicesMode) slices = doc->controller().session().sliceRecipes();
    const auto plan = editor::planKey (note, c.keys.root, c.keys.zone.value_or (editor::defaultZone (c.keys.root)), slicesMode, (int) slices.size());
    if (plan.kind == editor::KeyPlan::Kind::none) return;   // outside the zone, or past the last slice: silent

    KeySound s;
    if (plan.kind == editor::KeyPlan::Kind::slice)
    {
        s.recipe = slices[(std::size_t) plan.slice];
        if (hearsOriginal()) s.recipe = originalSlice (s.recipe);   // D-59: under B the keys play the original's slice, as Play does; it was the edit
        s.audioKey = "slice " + recipe::recipeHash (s.recipe);
    }
    else if (! hearsOriginal() && c.refusals.empty())   // A · Processed, as Play does
    {
        s.recipe = doc->controller().recipe();
        s.audioKey = "processed " + doc->controller().session().recipeHash();
        s.ratio = plan.ratio;
    }
    else
    {
        s.original = true;
        s.audioKey = "original";
        s.ratio = plan.ratio;
    }
    s.clipKey = s.audioKey + " @" + std::to_string (plan.kind == editor::KeyPlan::Kind::slice ? 0 : plan.semitones);
    if (const auto it = noteClips.find (s.clipKey); it != noteClips.end()) { waiting.erase (note); startNote (note, it->second.second); }
    else { waiting[note] = s; requestClip (s); }
}

void EditorHost::noteOff (int note)
{
    held.erase (note);
    waiting.erase (note);   // a key released before its clip was ready plays nothing
    const auto it = std::find_if (sounding.begin(), sounding.end(), [note] (const auto& n) { return n.first == note; });
    if (it == sounding.end()) return;
    sounding.erase (it);
    model.releaseEditorNote (keyBase + note);   // its voice fades out (5 ms); the other notes play on
}

void EditorHost::releaseKeys()
{
    waiting.clear();
    for (const auto& n : sounding) model.releaseEditorNote (keyBase + n.first);
    sounding.clear();
}

std::vector<int> EditorHost::soundingNotes() const
{
    std::vector<int> out;
    for (const auto& n : sounding) out.push_back (n.first);
    return out;
}

void EditorHost::startWaiting (const std::string& clipKey, const engine::ClipPtr& clip)
{
    std::vector<int> ready;
    for (const auto& [note, sound] : waiting) if (sound.clipKey == clipKey) ready.push_back (note);
    for (const int note : ready) { waiting.erase (note); startNote (note, clip); }
}

void EditorHost::requestClip (const KeySound& s)
{
    if (clipsInFlight.count (s.clipKey) != 0) return;   // being made: it plays when ready if still wanted
    const double rate = keyRate();
    const std::int64_t clipId = -(doc->source().sampleId * 4 + 3);
    juce::Component::SafePointer<EditorHost> safe (this);
    if (keyAudio != nullptr && keyAudioKey == s.audioKey)
    {
        // the audio is made: only this note's resampling
        clipsInFlight.insert (s.clipKey);
        model.startUrgent ([safe, s, audio = keyAudio, rate, clipId]
        {
            auto clip = editor::noteClip (*audio, s.ratio, rate, clipId, s.soundName(), s.original);
            juce::MessageManager::callAsync ([safe, s, clip]
            {
                if (safe == nullptr) return;
                safe->clipsInFlight.erase (s.clipKey);
                if (clip != nullptr && clip->sampleRate != safe->keyRate()) { safe->requestClip (s); return; }   // made for an earlier device rate
                safe->keepClip (s.clipKey, s.audioKey, clip);
                safe->startWaiting (s.clipKey, clip);
            });
        });
        return;
    }
    if (audioInFlight == s.audioKey) return;   // the audio is being made: the waiting notes' clips follow it
    audioInFlight = s.audioKey;
    sourceWatch->look();                 // D-63 (stream W)
    clipsInFlight.insert (s.clipKey);
    model.startUrgent ([safe, s, pcm = doc->pcm(), rate, clipId, closing = closing]
    {
        std::shared_ptr<render::RenderedAudio> audio;
        std::string error;
        if (s.original)
        {
            audio = std::make_shared<render::RenderedAudio>();
            audio->sampleRate = pcm->sampleRate;
            for (const auto& ch : pcm->channels) audio->channels.emplace_back (ch.begin(), ch.end());
        }
        else
        {
            // closing the window stops the render (polled between its stages)
            const render::CancelCheck stop { closing.get(), [] (const void* f) { return static_cast<const std::atomic<bool>*> (f)->load(); } };
            auto made = render::renderAudio (*pcm, s.recipe, {}, stop);
            if (made) audio = std::make_shared<render::RenderedAudio> (std::move (*made));
            else error = made.error().message;
        }
        engine::ClipPtr clip;
        if (audio != nullptr && ! closing->load()) clip = editor::noteClip (*audio, s.ratio, rate, clipId, s.soundName(), s.original);
        juce::MessageManager::callAsync ([safe, s, audio, clip, error]
        {
            if (safe == nullptr) return;
            auto& h = *safe;
            h.clipsInFlight.erase (s.clipKey);
            if (h.audioInFlight == s.audioKey) h.audioInFlight.clear();
            if (audio == nullptr)
            {
                std::vector<int> lost;
                for (const auto& [note, sound] : h.waiting) if (sound.audioKey == s.audioKey) lost.push_back (note);
                for (const int note : lost) h.waiting.erase (note);
                if (! lost.empty()) h.failed ("Could not play the key", error);
                return;
            }
            if (h.audioInFlight.empty()) { h.keyAudio = audio; h.keyAudioKey = s.audioKey; }   // unless a newer one is coming
            if (clip != nullptr) h.keepClip (s.clipKey, s.audioKey, clip);
            // every note still waiting: its clip if made, otherwise its resampling (keys pressed meanwhile)
            const auto notes = h.waiting;
            for (const auto& [note, sound] : notes)
            {
                if (h.waiting.count (note) == 0) continue;
                if (const auto it = h.noteClips.find (sound.clipKey); it != h.noteClips.end()) { h.waiting.erase (note); h.startNote (note, it->second.second); }
                else h.requestClip (sound);
            }
        });
    });
}

void EditorHost::checkClipRate()
{
    const double rate = keyRate();
    if (rate == clipCacheRate) return;
    noteClips.clear();   // made for another device rate: each is made again when its key is played
    noteClipBytes = 0;
    clipCacheRate = rate;
}

std::set<double> EditorHost::noteClipRates() const
{
    std::set<double> rates;
    for (const auto& e : noteClips) rates.insert (e.second.second->sampleRate);
    return rates;
}

void EditorHost::keepClip (const std::string& clipKey, const std::string& audioKey, engine::ClipPtr clip)
{
    checkClipRate();
    if (clip == nullptr || clip->sampleRate != clipCacheRate || noteClips.count (clipKey) != 0) return;   // a clip for an earlier rate is not kept
    const std::size_t bytes = clip->samples.size() * sizeof (float);
    // within the budget: clips of other audio (an earlier recipe, the other A/B side) go first
    while (! noteClips.empty() && noteClipBytes + bytes > keyClipBudget)
    {
        auto victim = std::find_if (noteClips.begin(), noteClips.end(), [&] (const auto& e) { return e.second.first != audioKey; });
        if (victim == noteClips.end()) victim = noteClips.begin();
        noteClipBytes -= victim->second.second->samples.size() * sizeof (float);
        noteClips.erase (victim);   // the engine keeps its own reference to a clip that is sounding
    }
    noteClips.emplace (clipKey, std::make_pair (audioKey, std::move (clip)));
    noteClipBytes += bytes;
}

void EditorHost::startNote (int note, engine::ClipPtr clip)
{
    if (clip == nullptr) return;
    // a key released before its clip was ready plays nothing
    const auto down = held.find (note);
    if (down == held.end()) return;
    // D-74: a very loud sound is asked about first, whatever the key's velocity. What sounds goes on until then
    (void) gate.offer (editor::SoundGate::Way::note, std::move (clip), [this, note, velocity = down->second] (editor::LoudGuard::Pass pass)
    {
        renderGeneration->fetch_add (1);   // a Play still rendering does not start over the note
        renderPending = false;
        if (model.playing()) model.stop(); // a key takes over from Play (or the browser's preview), as before the voices
        const char* what = hearsOriginal() || ! window.content().refusals.empty() ? "the sample editor's keys: B, the original" : "the sample editor's keys: A, processed";
        // Play Anyway, and the key is up by now: the sound once, as that key would play it
        if (held.count (note) == 0) { model.playEditorClip (pass, false, 0, what); return; }
        const double seconds = pass.clip()->sampleRate > 0 ? (double) pass.clip()->frames() / pass.clip()->sampleRate : 0;
        // the note's voice, at its velocity (a note already sounding on this key is faded out by the engine)
        if (! model.playEditorNote (keyBase + note, pass, engine::AuditionEngine::velocityGain (velocity), model.looping(), what)) return;
        sounding.erase (std::remove_if (sounding.begin(), sounding.end(), [note] (const auto& n) { return n.first == note; }), sounding.end());
        sounding.emplace_back (note, seconds);
    });
}

// ------------------------------------------------------------------------------------------ D-74: how loud it is
std::set<std::string> EditorHost::soundsNow() const
{
    std::set<std::string> out { editor::originalSoundName, editor::soundName (doc->controller().recipe()), editor::EditorDocument::originalPartName (doc->controller().recipe()) };
    for (const auto& r : doc->controller().session().sliceRecipes()) { out.insert (editor::soundName (r)); out.insert (editor::soundName (originalSlice (r))); }
    return out;
}

void EditorHost::followPeak()
{
    const auto& refusals = window.content().refusals;
    const auto name = editor::soundName (doc->controller().recipe());
    editPeak.wanted (name);
    if (! refusals.empty()) editPeak.failed (name, refusals[0]);
    showLoudness();
    measurePeakSoon();
}

void EditorHost::measurePeakSoon()
{
    if (headroom().state() != editor::Headroom::State::measuring && editPeak.state() != editor::Headroom::State::measuring) return;
    juce::Timer::callAfterDelay (200, [safe = juce::Component::SafePointer<EditorHost> (this), at = peakGeneration->fetch_add (1) + 1]
    {
        if (safe != nullptr && safe->peakGeneration->load() == at) safe->measurePeak();
    });
}

void EditorHost::measurePeak()
{
    const bool original = hearsOriginal() && originalPeak.state() == editor::Headroom::State::measuring;
    if (! original && editPeak.state() != editor::Headroom::State::measuring) return;
    if (! original && ! hearsOriginal() && replayRunning != 0) { measurePeakSoon(); return; }        // the render that is to be heard brings the number
    ++peakRendersAsked;
    const int at = peakGeneration->fetch_add (1) + 1;
    model.startUrgent ([safe = juce::Component::SafePointer<EditorHost> (this), alive = model.aliveFlag(), gen = peakGeneration, at, original, rec = doc->controller().recipe(), pcm = doc->pcm()]
    {
        struct Ticket { const std::atomic<int>* gen; int at; } ticket { gen.get(), at };
        const render::CancelCheck stale { &ticket, [] (const void* t) { const auto* k = static_cast<const Ticket*> (t); return k->gen->load() != k->at; } };
        std::optional<render::PeakReport> report;
        std::string error;
        if (original)
        {
            render::RenderedAudio a;
            a.sampleRate = pcm->sampleRate;
            for (const auto& c : pcm->channels) a.channels.emplace_back (c.begin(), c.end());
            report = render::peakReport (a);
        }
        else if (auto made = render::renderAudio (*pcm, rec, {}, stale)) report = render::peakReport (*made);
        else error = made.error().message;
        juce::MessageManager::callAsync ([safe, alive, gen, at, original, name = original ? std::string (editor::originalSoundName) : editor::soundName (rec), report, error]
        {
            if (! alive->load() || safe == nullptr) return;
            auto& h = original ? safe->originalPeak : safe->editPeak;
            if (report) h.measured (name, *report);                              // dropped when the edit is another one by now
            else if (gen->load() == at) h.failed (name, error);                  // else it was only cancelled
            safe->showLoudness();
            if (gen->load() == at) safe->measurePeakSoon();                      // the other side, if that is not known yet
        });
    });
}

void EditorHost::showLoudness()
{
    const bool original = hearsOriginal();
    const auto& h = headroom();
    window.setLoudness (editor::peakLine (h, original), editor::outputLine (model.outputReport()), editor::loudDetails (h, (double) doc->pcm()->sampleRate, (int) doc->pcm()->channels.size()), ! original);
    if (gate.asking() && ! gate.heldLevel()->original && doc->controller().fit (editPeak).why != askedFit) askLoud();      // measured meanwhile: it can be turned down now
}

void EditorHost::askLoud()
{
    const auto* level = gate.heldLevel();
    if (level == nullptr) return;
    const auto fit = doc->controller().fit (editPeak);
    askedFit = fit.why;
    const bool offers = ! level->original && ! hearsOriginal();
    window.askLoud (editor::loudQuestion (*level, offers ? &fit : nullptr), offers, [this] (editor::gui::LoudPanel::Choice choice)
    {
        if (choice == editor::gui::LoudPanel::Choice::playAnyway) { gate.playAnyway(); showTransport(); return; }
        gate.cancel();
        if (choice == editor::gui::LoudPanel::Choice::fit) turnDownToFit();
    });
}

void EditorHost::turnDownToFit()
{
    const auto a = doc->controller().turnDownToFit (editPeak);
    if (a.kind != editor::Applied::Kind::recipe) { if (! a.errors.empty()) window.showHint (a.errors[0]); return; }
    binding->refresh();
    if (binding->onRecipeChanged) binding->onRecipeChanged();
    showTransport();
}

void EditorHost::pollMidi()
{
    ++pollCount;
    keysChanged();
    // MIDI goes to the editor active last; another editor's notes are released when it stops being that
    const bool target = midiTarget == this;
    int held = 0;
    for (int n = 0; n < 128; ++n)
    {
        const int v = target && midiSource ? midiSource (n) : 0;
        if (v > 0 && ! midiDown[(size_t) n]) { midiDown[(size_t) n] = true; window.playNote (n, v); }
        else if (v <= 0 && midiDown[(size_t) n]) { midiDown[(size_t) n] = false; window.releaseNote (n); }
        held += midiDown[(size_t) n] ? 1 : 0;
    }
    if (polls10 % 10 == 0) showLoudness();                       // D-74: the Output line follows what is put out
    if (++polls10 % 50 == 0) { watchOrganisation(); window.setOutputChannels (model.outputChannels()); }      // the second: D-63 (stream W)
    showTransport();   // the clip ended, the browser took the engine, or its Repeat button changed: at most 10 ms behind
    // the MIDI line: the app's MIDI input, every channel, a dot for each note held (up to four)
    const auto name = model.midiDeviceName();
    const std::string device = name.isEmpty() ? std::string ("none") : name.toStdString();
    const std::string shown = device + "\n" + std::to_string (std::min (held, 4));
    if (shown == midiShown) return;
    midiShown = shown;
    window.setMidiInput (device, 0, { held > 0, held > 1, held > 2, held > 3 });
}

// ------------------------------------------------------------------------------------------ doc 10: the tile
juce::var EditorHost::tileDragDescription() const
{
    juce::DynamicObject::Ptr d = new juce::DynamicObject();
    d->setProperty ("sonicVaultEditorTile", (juce::int64) tileToken());
    d->setProperty ("virtualId", (juce::int64) (doc->virtualSample() ? doc->virtualSample()->id : 0));
    d->setProperty ("name", juce::String::fromUTF8 (doc->name().c_str()));
    d->setProperty ("unsaved", unsaved() || ! doc->virtualSample());
    return juce::var (d.get());
}

void EditorHost::addToOrganisation (std::int64_t node)
{
    const auto info = model.organisation().node (virt::NodeId { node });
    if (! info) { failed ("Could not add the edited sample", "That folder is no longer there."); return; }
    if (info->kind != virt::NodeKind::group) { addTo ({ virt::NodeId { node }, std::nullopt }); return; }
    // D-61: a divider holds folders only: the new folder is named first, then gets the edit
    window.openPlacePicker();
    saveOnCreate = true;
    window.placePicker().askIn (node);               // D-62 (stream S)
}

void EditorHost::addTo (const virt::Destination& where)
{
    if (auto why = model.writesBlocked()) { failed ("Could not add the virtual sample", *why); return; }   // SV-R26
    juce::Component::SafePointer<EditorHost> safe (this);
    auto add = [safe, where]
    {
        if (safe == nullptr || ! safe->doc->virtualSample()) return;
        auto& m = safe->model;
        const auto id = safe->doc->virtualSample()->id;
        if (where.node) { m.addVirtualSamples (where.node->value, { id }); return; }  // one organisation step; a refusal is in the status
        m.organise ("Could not add the edited sample", [&]() -> Result<void>
        {
            auto& org = m.organisation();
            return org.batch ("Add " + safe->doc->name() + " to a new folder", [&]() -> Result<void>
            {
                auto node = virt::openDestination (org, where);
                if (! node) return node.error();
                auto r = org.addItems (*node, { { virt::ItemRef::Kind::virtualSample, id } });
                if (! r) return r.error();
                return {};
            });
        });
    };
    if (! doc->virtualSample())                   // D-61: a new edit of the original goes there as Save & Add does it
    {
        const auto kept = to;
        done.reset();
        setPlace (where);
        if (auto why = saveAndAddNow())
        {
            if (kept) setPlace (*kept); else to.reset();
            done = editor::gui::SaveAndAddSection::State::Done { *why, true };
            showSaveAndAdd();
        }
        return;
    }
    if (ownInLibrary().same()) { add(); return; }
    holdEdit();
    // the folder or collection gets the saved virtual sample: nothing is saved without asking (rule 4)
    const std::string name = doc->name();
    const std::string text = doc->virtualSample()
        ? "\xE2\x80\x9C" + name + "\xE2\x80\x9D has unsaved changes. The folder or collection gets the saved version, so it is saved first."
        : "\xE2\x80\x9C" + name + "\xE2\x80\x9D is not saved yet. It is saved as a virtual sample first, then added.";
    auto* w = new juce::AlertWindow ("Save before adding?", juce::String::fromUTF8 (text.c_str()), juce::MessageBoxIconType::QuestionIcon, &window);
    w->addButton ("Save and Add", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, add] (int result)
    {
        if (safe == nullptr || result != 1) return;
        safe->save ([add] (bool saved) { if (saved) add(); });   // as the window's Save: asks about moved slices first
    }), true);
}

// ------------------------------------------------------------------------------------------ D-62: the original file
void EditorHost::connectOriginal (std::function<void()> open, std::function<void()> locate)
{
    window.setSourceActions ({ std::move (open), std::move (locate), [this] { revealOriginal(); }, [this] { showStorage (model, dragFolder); } });
}

void EditorHost::revealOriginal()
{
    const auto id = doc->source().sampleId;
    // SV-R44: the file itself, also behind a Finder alias; whether it is there is asked on a worker: a drive may take its time
    model.startWorker ([safe = juce::Component::SafePointer<EditorHost> (this), alive = model.aliveFlag(), id, file = model.samplePath (id).revealPath(), name = doc->source().fileName]
    {
        std::error_code ec;
        const bool there = std::filesystem::exists (file, ec);
        juce::MessageManager::callAsync ([safe, alive, id, file, name, there]
        {
            if (! alive->load() || safe == nullptr) return;
            if (there) safe->revealFile (juce::File (juce::String::fromUTF8 (pathToUtf8 (file).c_str())));
            else safe->window.showHint (notThere (safe->model, id, name));
        });
    });
}

// ------------------------------------------------------------------------------------------ D-40: slices
bool EditorHost::unsaved() const
{
    const auto& session = doc->controller().session();
    if (! doc->virtualSample() && ! doc->modified() && ! session.slicesModified()) return false;
    if (ownInLibrary().same()) return false;
    if (kept.empty()) return true;
    const auto hash = session.recipeHash();
    // The person took back the saving of exactly this edit: that is asked about, also when an earlier Save & Add of the same edit is still there.
    if (added && added->virtualId != 0 && added->recipeHash == hash && added->markers == markerFrames()
        && ! editor::inLibrary (model.database(), added->virtualId, added->uuid, session.recipe(), hash, session.sliceMarkers()).there()) return true;
    // D-61: what Save & Add has put in a folder is saved, though this window goes on as it was
    return std::none_of (kept.rbegin(), kept.rend(), [&] (const auto& k) { return editor::inLibrary (model.database(), k.first, k.second, session.recipe(), hash, session.sliceMarkers()).same(); });
}

editor::InLibrary EditorHost::ownInLibrary() const
{
    const auto& session = doc->controller().session();
    if (! doc->virtualSample()) return { editor::InLibrary::State::gone, {} };
    return editor::inLibrary (model.database(), doc->virtualSample()->id, doc->virtualSample()->uuid, session.recipe(), session.recipeHash(), session.sliceMarkers());
}

void EditorHost::takeSavedState()
{
    if (! doc->virtualSample()) return;
    if (const auto own = ownInLibrary(); own.state != editor::InLibrary::State::unreadable) doc->controller().session().savedRecipeIs (own.recipeHash);
}

void EditorHost::followLibrary()
{
    if (! doc->virtualSample() || ownInLibrary().state != editor::InLibrary::State::otherMarkers) return;
    const auto& session = doc->controller().session();
    const auto stored = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
    if (! stored || session.slicesModified()) return;
    for (const auto& m : session.sliceMarkers())
        if (std::none_of (stored->begin(), stored->end(), [&] (const auto& k) { return k.startFrame == m.frame; })) return;       // held here only: that is asked about
    refreshSliceLinks();
}

void EditorHost::holdEdit()
{
    takeSavedState();
    if (! doc->virtualSample()) return;
    const auto own = ownInLibrary();
    if (own.state == editor::InLibrary::State::unreadable) return;
    std::vector<virt::SliceMarker> stored;
    if (own.there())
    {
        auto now = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
        if (! now) return;
        stored = *std::move (now);
    }
    auto& session = doc->controller().session();
    const auto& r = session.recipe().region;
    std::vector<editor::SliceMarker> inner;
    storedStart.reset();
    for (const auto& m : stored)
    {
        if (m.startFrame == r.startFrame) storedStart = m;
        else if (m.startFrame > r.startFrame && m.startFrame < r.endFrame) inner.push_back ({ m.startFrame, m.detector, m.sensitivity, m.strength, m.sliceVirtualId });
    }
    session.savedMarkersAre (std::move (inner));
    lastStored = std::move (stored);
    refreshSliceLinks();
}

namespace {
bool sameStored (const std::vector<virt::SliceMarker>& a, const std::vector<virt::SliceMarker>& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].startFrame != b[i].startFrame || a[i].detector != b[i].detector || a[i].sensitivity != b[i].sensitivity
            || a[i].strength != b[i].strength || a[i].sliceVirtualId != b[i].sliceVirtualId)
            return false;
    return true;
}
} // namespace

void EditorHost::loadSlices()
{
    markersElsewhere = false;
    storedStart.reset();
    lastStored.clear();
    if (! doc->virtualSample()) return;   // a new virtual sample: nothing stored yet
    auto stored = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
    if (! stored) { failed ("Could not read the slice markers", stored.error().message); return; }
    lastStored = *stored;
    auto& session = doc->controller().session();
    const auto& r = session.recipe();
    std::vector<editor::SliceMarker> inner;
    std::vector<std::optional<std::int64_t>> ids { std::nullopt };
    for (const auto& m : *stored)
    {
        if (m.startFrame == r.region.startFrame) { storedStart = m; ids[0] = m.sliceVirtualId; }
        else if (m.startFrame > r.region.startFrame && m.startFrame < r.region.endFrame)
        {
            inner.push_back ({ m.startFrame, m.detector, m.sensitivity, m.strength, m.sliceVirtualId });
            ids.push_back (m.sliceVirtualId);
        }
        // outside the region: stored as they are (outsideMarkers), not shown
    }
    if (auto ok = session.loadSliceMarkers (std::move (inner)); ! ok.ok())
    {
        failed ("Could not read the slice markers", ok.errors.empty() ? std::string ("refused") : ok.errors[0].message);
        return;
    }
    session.setSliceIds (ids);
}

void EditorHost::refreshSliceLinks()
{
    const auto own = ownInLibrary();
    if (! own.there()) return;                                                       // D-63: nothing is taken over from one that was deleted
    if (own.same()) doc->controller().session().markSlicesSaved();                   // put back or redone meanwhile
    auto stored = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
    if (! stored) return;
    auto& session = doc->controller().session();
    if (! sameStored (*stored, lastStored) && ! session.slicesModified())
    {
        // the library's markers changed under the editor (Edit > Undo or Redo of a marker save in the main
        // window): the editor reads them again, so a later Save does not store the earlier set back
        loadSlices();
        const bool undone = undoneHere().has_value();
        if (undone && ! std::exchange (undoneTold, true)) window.showHint ("Undo in the main window took slices away here. Redo brings them back until you quit.");
        undoneTold = undone;
        binding->refresh();
        showIdentity();
        return;
    }
    // with marker changes of its own the editor keeps them (its next Save stores them) and takes the links
    const auto frames = [] (const std::vector<virt::SliceMarker>& v) { std::vector<std::int64_t> f; for (const auto& m : v) f.push_back (m.startFrame); return f; };
    if (session.slicesModified() && frames (*stored) != frames (lastStored) && ! std::exchange (markersElsewhere, true))
        window.showHint ("The slice markers of this sample were also changed in the main window. Yours are kept here and are not saved yet.");
    lastStored = *stored;
    if (storedStart)
    {
        const auto frame = storedStart->startFrame;
        storedStart.reset();
        for (const auto& m : *stored) if (m.startFrame == frame) storedStart = m;
    }
    auto linkAt = [&] (std::int64_t frame) -> std::optional<std::int64_t>
    {
        for (const auto& m : *stored) if (m.startFrame == frame) return m.sliceVirtualId;
        return std::nullopt;
    };
    std::vector<std::optional<std::int64_t>> ids { linkAt (session.recipe().region.startFrame) };
    for (const auto& m : session.sliceMarkers()) ids.push_back (linkAt (m.frame));
    // SV-ENG-043: a marker moved here is not at its stored place. It keeps the slice it made, as long as the library still links that slice to a
    // marker and no other marker here has it; Save then makes a new version of the slice
    const auto had = session.sliceIds();
    for (std::size_t i = 0; i < ids.size() && i < had.size(); ++i)
        if (! ids[i] && had[i] && std::find (ids.begin(), ids.end(), had[i]) == ids.end()
            && std::any_of (stored->begin(), stored->end(), [&] (const auto& m) { return m.sliceVirtualId == had[i]; }))
            ids[i] = had[i];
    if (ids == session.sliceIds()) return;
    session.setSliceIds (ids);
    showIdentity();
}

std::vector<virt::SliceMarker> EditorHost::outsideMarkers (bool withSlices) const
{
    // markers the region no longer holds, with or without a slice: stored ones, and the editor's own that a
    // Start or End moved past in this session (the session keeps them; they make no slice). The stored marker
    // of the region start as it was read follows the region start and is not one of them.
    const auto& session = doc->controller().session();
    const auto& r = session.recipe();
    auto outside = [&] (std::int64_t f)
    {
        return (f < r.region.startFrame || f >= r.region.endFrame) && ! (storedStart && storedStart->startFrame == f);
    };
    std::map<std::int64_t, virt::SliceMarker> byFrame;
    for (const auto& m : lastStored) if (outside (m.startFrame)) byFrame[m.startFrame] = m;
    for (const auto& m : session.sliceMarkers())
        if (outside (m.frame) && byFrame.count (m.frame) == 0)
        {
            virt::SliceMarker v;
            v.startFrame = m.frame;
            v.detector = m.detector;
            v.sensitivity = m.sensitivity;
            v.strength = m.strength;
            v.sliceVirtualId = m.sliceId;
            byFrame[m.frame] = v;
        }
    std::vector<virt::SliceMarker> out;
    for (const auto& [frame, m] : byFrame) if (m.sliceVirtualId.has_value() == withSlices) out.push_back (m);
    return out;
}

bool EditorHost::storesMarkers() const
{
    return ! doc->controller().session().sliceMarkers().empty() || ! lastStored.empty();
}

std::vector<virt::SliceMarker> EditorHost::markersToStore (bool keepOutside) const
{
    const auto& session = doc->controller().session();
    std::vector<virt::SliceMarker> out;
    virt::SliceMarker start;   // one marker per slice: the region start's too (Slices.h)
    start.startFrame = session.recipe().region.startFrame;
    if (storedStart && storedStart->startFrame == start.startFrame)
    {
        start.detector = storedStart->detector;
        start.sensitivity = storedStart->sensitivity;
        start.strength = storedStart->strength;
    }
    out.push_back (start);
    for (const auto& m : session.sliceMarkers())
    {
        if (m.frame <= start.startFrame || m.frame >= session.recipe().region.endFrame) continue;   // outside: below
        virt::SliceMarker v;
        v.startFrame = m.frame;
        v.detector = m.detector;
        v.sensitivity = m.sensitivity;
        v.strength = m.strength;
        out.push_back (std::move (v));
    }
    for (const auto& m : outsideMarkers (true)) out.push_back (m);   // with a slice: always kept (ADR-0031)
    if (keepOutside)
        for (const auto& m : outsideMarkers (false)) out.push_back (m);   // without: kept unless the user removes them
    return out;
}

std::vector<virt::SliceVersion> EditorHost::movedSlices (std::vector<std::string>* names) const
{
    // a made slice whose region in the editor is no longer its stored recipe's: its own marker moved, or the
    // marker ending it (with a slice or not) moved, was added or was removed. Saving makes a new version of it
    // (ADR-0031), never a rewrite.
    std::vector<virt::SliceVersion> out;
    if (! doc->virtualSample()) return out;
    auto stored = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
    if (! stored) return out;
    const auto& session = doc->controller().session();
    const auto ids = session.sliceIds();
    const auto recipes = session.sliceRecipes();
    editor::RecipeStore store (model.database());
    for (std::size_t i = 0; i < ids.size() && i < recipes.size(); ++i)
    {
        if (! ids[i]) continue;
        std::optional<std::int64_t> at;
        for (const auto& m : *stored) if (m.sliceVirtualId == ids[i]) at = m.startFrame;
        if (! at) continue;
        auto q = model.database().prepare ("SELECT recipe_id, name FROM virtual_samples WHERE id = ?");
        q.bind (1, *ids[i]);
        if (! q.step()) continue;
        const auto current = store.recipe (q.int64 (0));
        // Package B's gate (D-68): a slice whose recipe this version cannot read (saved by a later one) is not a moved marker. It is left alone;
        // when its marker did move, saving the markers refuses and says why.
        if (! current) continue;
        if (current->region.startFrame == recipes[i].region.startFrame && current->region.endFrame == recipes[i].region.endFrame) continue;
        out.push_back ({ *at, recipes[i] });
        if (names != nullptr) names->push_back (q.text (1));
    }
    return out;
}

std::vector<std::string> EditorHost::movedSliceNames() const
{
    std::vector<std::string> names;
    movedSlices (&names);
    return names;
}

std::optional<std::string> EditorHost::saveNow (bool keepOutside, bool overNewer)
{
    if (auto why = model.writesBlocked()) return *why;   // SV-R26
    if (doc->virtualSample())                            // D-63: as the library has it now
    {
        const auto own = ownInLibrary();
        if (own.state == editor::InLibrary::State::unreadable) return std::string ("The library cannot be read now. Your edit is still here.");
        if (! own.there()) return saveAsNow (freeName (doc->name()), false);     // deleted meanwhile: a new one; the deleted one stays where it is
        if (! overNewer && newerElsewhere()) return "A newer version of \u201c" + doc->name() + "\u201d was saved elsewhere. Press Save first and choose what to do with this edit.";
        takeSavedState();
    }
    const auto versions = movedSlices();
    auto& session = doc->controller().session();
    const bool newVersion = doc->modified() || ! doc->virtualSample();
    if (storesMarkers() || ! versions.empty())
    {
        // the edit, the slices' versions and the markers: one transaction and one step (ADR-0041, Review 10). Refused: nothing is saved, and this stays unsaved
        const virt::WriteGuard guard = [this] { return model.writesBlocked(); };
        RecipeStoreSlices store;
        std::string why;
        const bool done = model.organise ("Save", [&]() -> Result<void>
        {
            auto r = doc->save (model.organisation(), guard, store, { versions, "slice marker moved in the editor", markersToStore (keepOutside) });
            if (! r) why = r.error().message;
            return r;
        });
        if (! done) return why.empty() ? model.writesBlocked().value_or ("refused") : why;
    }
    else if (newVersion)
        if (auto r = doc->save(); ! r) return r.error().message;
    if (newVersion)
    {
        model.editedSamplesChanged();                       // D-61: the lists show the new version's length and waveform
        versionSeen = newestVersion();
    }
    session.markSlicesSaved();
    loadSlices();   // the stored markers again: their links and what placed them
    binding->refresh();
    showIdentity();
    return std::nullopt;
}

void EditorHost::save (std::function<void (bool)> then)
{
    if (newerElsewhere())
    {
        askAboutNewer ([safe = juce::Component::SafePointer<EditorHost> (this), then] (int choice) { if (safe != nullptr) safe->saveChosen (choice, then); else then (false); });
        return;
    }
    saveKnown (std::move (then));
}

void EditorHost::askAboutNewer (std::function<void (int)> then)
{
    auto* w = new juce::AlertWindow ("A newer version was saved elsewhere", juce::String::fromUTF8 (unsavedText().c_str()), juce::MessageBoxIconType::QuestionIcon, &window);
    w->addButton ("Save as Newest", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Save as New Sample", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create (std::move (then)), true);
}

void EditorHost::saveChosen (int choice, std::function<void (bool)> then)
{
    if (choice == 1)          // chosen: over all there are now. A later question answered with Cancel takes the choice back
    {
        const auto was = std::exchange (versionSeen, newestVersion());
        saveKnown ([safe = juce::Component::SafePointer<EditorHost> (this), was, then] (bool saved) { if (! saved && safe != nullptr) safe->versionSeen = was; then (saved); });
        return;
    }
    if (choice != 2) { then (false); return; }
    if (auto why = saveAsNow (freeName (doc->name()), false)) { failed ("Could not save", *why); then (false); return; }
    then (true);
}

void EditorHost::saveKnown (std::function<void (bool)> then)
{
    if (const auto why = doc->onlyAsNewSample()) { askAsNewSample (*why, std::move (then)); return; }
    refreshSliceLinks();   // the library's markers as they are now (Edit > Undo or Redo in the main window)
    const auto outside = outsideMarkers (false);
    if (outside.empty()) { saveAsking (true, then); return; }
    // rule 4: stored markers that the region no longer holds are not dropped without asking
    const auto n = outside.size();
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Keep markers outside the region?",
                                     juce::String::fromUTF8 ((std::to_string (n) + (n == 1 ? " slice marker" : " slice markers") + " of " + doc->name()
                                                              + (n == 1 ? " lies" : " lie") + " outside its region now, so "
                                                              + (n == 1 ? "it makes" : "they make") + " no slice. Keep "
                                                              + (n == 1 ? "it" : "them") + " stored with the sample, or remove "
                                                              + (n == 1 ? "it" : "them") + "?").c_str()),
                                     juce::MessageBoxIconType::QuestionIcon, &window);
    w->addButton ("Keep Them", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Remove Them", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, then] (int result)
    {
        if (result == 0 || safe == nullptr) { then (false); return; }
        safe->saveAsking (result == 1, then);
    }), true);
}

void EditorHost::askAsNewSample (const std::string& why, std::function<void (bool)> then)
{
    auto* w = new juce::AlertWindow ("Save as a new sample?", juce::String::fromUTF8 ((why + ".\n\n\u201c" + doc->name() + "\u201d keeps its last saved state.").c_str()), juce::MessageBoxIconType::QuestionIcon, &window);
    w->addButton ("Save as New Sample", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<EditorHost> (this), then] (int choice)
    {
        if (choice != 1 || safe == nullptr) { then (false); return; }
        if (auto no = safe->saveAsNow (safe->freeName (safe->doc->name()), false)) { safe->failed ("Could not save", *no); then (false); return; }
        then (true);
    }), true);
}

void EditorHost::saveAsking (bool keepOutside, std::function<void (bool)> then)
{
    std::vector<std::string> names;
    const auto moved = movedSlices (&names);
    auto finish = [this, then, keepOutside]
    {
        if (auto why = saveNow (keepOutside)) { failed ("Could not save", *why); then (false); return; }
        then (true);
    };
    if (moved.empty()) { finish(); return; }
    // a made slice whose markers changed is never rewritten: Save offers a new version of it (ADR-0031)
    std::string list;
    for (std::size_t i = 0; i < names.size(); ++i) list += (i == 0 ? "" : ", ") + names[i];
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Save new versions of slices?",
                                     juce::String::fromUTF8 (("The markers of slices made before have changed: " + list + ". Saving makes a new version of "
                                                              + (names.size() == 1 ? "that slice" : "each of them") + "; the earlier versions stay.").c_str()),
                                     juce::MessageBoxIconType::QuestionIcon, &window);
    w->addButton ("Save New Versions", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, finish, then] (int result)
    {
        if (result == 1 && safe != nullptr) finish();
        else then (false);
    }), true);
}

std::optional<std::string> EditorHost::makeSlicesNow (std::size_t& made, std::optional<std::int64_t> into)
{
    made = 0;
    if (auto why = model.writesBlocked()) return *why;
    // the markers must be stored before slices are made from them (Slices.h: makeSlices matches each recipe
    // to its stored marker, and refuses a marker without one); saving also stores the region start's marker.
    // Stored markers outside the region make no slice: they are removed first (the question says so).
    refreshSliceLinks();
    if (! ownInLibrary().same() || ! storedStart || ! outsideMarkers (false).empty())
    {
        if (auto why = saveNow (false)) return why;
        if (! storedStart)
        {
            const auto vid = doc->virtualSample()->id;
            const virt::WriteGuard guard = [this] { return model.writesBlocked(); };
            std::string why;
            const bool done = model.organise ("Save slice markers", [&]() -> Result<void>
            {
                auto r = virt::saveSliceMarkers (model.organisation(), guard, vid, markersToStore (false));
                if (! r) why = r.error().message;
                return r;
            });
            if (! done) return why.empty() ? std::string ("refused") : why;
            loadSlices();
        }
    }
    const auto vid = doc->virtualSample()->id;
    const virt::WriteGuard guard = [this] { return model.writesBlocked(); };
    RecipeStoreSlices store;
    const auto recipes = doc->controller().session().sliceRecipes();
    virt::MadeSlices result;
    std::string why;
    const bool done = model.organise ("Make slices", [&]() -> Result<void>
    {
        auto r = virt::makeSlices (model.organisation(), guard, store, vid, recipes);
        if (! r) { why = r.error().message; return r.error(); }
        result = *r;
        return {};
    });
    if (! done) return why.empty() ? model.writesBlocked().value_or ("refused") : why;
    made = result.count();
    refreshSliceLinks();
    showIdentity();
    // doc 10 (integration-work/A-virtual): the slices made, put in the folder or collection chosen (one more step)
    if (into && ! result.created.empty() && ! model.addVirtualSamples (*into, result.created))
        return "The slices were made, but could not be added: " + model.statusText();
    return std::nullopt;
}

std::vector<std::pair<std::int64_t, std::string>> EditorHost::slicePlaces() const
{
    std::vector<std::pair<std::int64_t, std::string>> out;
    auto& o = model.organisation();
    std::function<void (std::optional<virt::NodeId>)> walk = [&] (std::optional<virt::NodeId> parent)
    {
        auto kids = o.children (parent);
        if (! kids) return;
        for (const auto& id : *kids)
        {
            auto info = o.node (id);
            if (! info) continue;
            if (virt::holdsItems (info->kind))
                if (auto l = o.label (id))
                    out.emplace_back (id.value, l->path.empty() ? l->display() : l->pathText() + " \xE2\x80\xBA " + l->display());
            walk (id);
        }
    };
    walk (std::nullopt);
    return out;
}

void EditorHost::askMakeSlices()
{
    const auto ids = doc->controller().session().sliceIds();
    const auto n = (std::size_t) std::count_if (ids.begin(), ids.end(), [] (const auto& id) { return ! id.has_value(); });
    if (n == 0) return;
    const auto moved = movedSliceNames();
    std::string text = "Make " + std::to_string (n) + (n == 1 ? " virtual sample" : " virtual samples") + " from the slices of " + doc->name()
                       + "? Each is made from the same source with its own recipe, named \xe2\x80\x9c" + doc->name() + " S01\xe2\x80\x9d and on (a provisional name).";
    if (! ownInLibrary().same()) text += " " + doc->name() + " and its slice markers are saved first.";
    if (! moved.empty()) text += " Slices whose markers changed get a new version.";
    if (const auto outside = outsideMarkers (false).size(); outside > 0)
        text += " " + std::to_string (outside) + (outside == 1 ? " stored marker lies" : " stored markers lie") + " outside the region and "
                + (outside == 1 ? "makes" : "make") + " no slice: " + (outside == 1 ? "it is" : "they are") + " removed first.";
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Make slices?", juce::String::fromUTF8 (text.c_str()), juce::MessageBoxIconType::QuestionIcon, &window);
    // doc 10 (integration-work/A-virtual): a slice is used from a folder or collection; "Put them in" adds the
    // slices made to one (one more Edit > Undo step), or leaves them out as before. Not in the approved design.
    const auto places = slicePlaces();
    juce::StringArray placeNames { "Not in a folder or collection" };
    for (const auto& p : places) placeNames.add (juce::String::fromUTF8 (p.second.c_str()));
    w->addComboBox ("place", placeNames, "Put them in");
    w->addButton ("Make Slices", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, places] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        std::optional<std::int64_t> into;
        if (auto* box = w->getComboBoxComponent ("place"); box != nullptr && box->getSelectedItemIndex() > 0)
            into = places[(std::size_t) box->getSelectedItemIndex() - 1].first;
        std::size_t made = 0;
        if (auto why = safe->makeSlicesNow (made, into)) safe->failed ("Could not make the slices", *why);
    }), true);
}

// ------------------------------------------------------------------------------------------ SV-BETA-012
std::optional<std::string> EditorHost::saveAsNow (const std::string& given, bool variation)
{
    if (auto why = model.writesBlocked()) return *why;
    const auto name = juce::String::fromUTF8 (given.c_str()).trim().toStdString();
    if (name.empty()) return std::string ("It needs a name.");
    auto& session = doc->controller().session();
    auto plain = markersToStore (false);
    if (session.sliceMarkers().empty())
    {
        if (auto r = variation ? doc->saveAsVariation (name) : doc->saveAs (name); ! r) return r.error().message;
    }
    else
    {
        // the markers go with it, without the links: the slices made before stay the other sample's. Both or neither (Review 10)
        for (auto& m : plain) m.sliceVirtualId.reset();
        const auto& region = session.recipe().region;
        plain.erase (std::remove_if (plain.begin(), plain.end(), [&] (const auto& m) { return m.startFrame < region.startFrame || m.startFrame >= region.endFrame; }), plain.end());
        const virt::WriteGuard guard = [this] { return model.writesBlocked(); };
        std::string why;
        const bool done = model.organise ("Save As", [&]() -> Result<void>
        {
            auto r = doc->saveNewWithMarkers (model.organisation(), guard, name, variation, plain);
            if (r) return {};
            why = r.error().message;
            return r.error();
        });
        if (! done) return why.empty() ? model.writesBlocked().value_or ("refused") : why;
    }
    model.editedSamplesChanged();
    session.setSliceIds (std::vector<std::optional<std::int64_t>> (session.sliceMarkers().size() + 1));
    storedStart.reset();
    lastStored.clear();
    if (! session.sliceMarkers().empty())
    {
        session.markSlicesSaved();
        loadSlices();
    }
    versionSeen = newestVersion();
    binding->refresh();
    showIdentity();
    return std::nullopt;
}

void EditorHost::askSaveAs()
{
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Save As", juce::String::fromUTF8 (("A new virtual sample with the edits as they are now. \"" + doc->name()
                                                 + "\" keeps its last saved state; no audio file is written.").c_str()), juce::MessageBoxIconType::NoIcon, &window);
    w->addTextEditor ("name", juce::String::fromUTF8 ((doc->name() + " copy").c_str()), "Name");
    w->addButton ("Save As", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result == 0 || safe == nullptr) return;
        if (auto why = safe->saveAsNow (w->getTextEditorContents ("name").toStdString(), false)) safe->failed ("Could not save", *why);
    }), true);
}

std::vector<std::filesystem::path> EditorHost::libraryRoots() const
{
    std::vector<std::filesystem::path> roots;
    for (const auto& l : library::listLibraries (model.database(), false)) roots.push_back (l.root);
    return roots;
}

void EditorHost::exportAudio (std::filesystem::path folder, std::string name, EditorAudioFormat format, bool replace, std::function<void (Result<EditorAudioFile>)> then)
{
    EditorAudioRequest rq { doc->pcm(), doc->controller().recipe(), std::move (name), std::move (folder), format, libraryRoots(), doc->source().file, replace, sourceRoot() };
    // D-63 (stream W): the whole original is read again and compared; the file is made from the audio read at opening, and a change is said
    model.startWorker ([rq = std::move (rq), scratch = platform::cacheFolder() / "editor-export", closing = closing, alive = model.aliveFlag(), then = std::move (then),
                        reading = sourceWatch->reading(), safe = juce::Component::SafePointer<EditorHost> (this)]
    {
        const auto source = reading();
        auto made = std::make_shared<Result<EditorAudioFile>> (writeEditorAudio (rq, scratch, closing.get()));
        juce::MessageManager::callAsync ([alive, made, then, source, safe] { if (! alive->load()) return; if (safe != nullptr) safe->sourceWatch->take (source); then (std::move (*made)); });
    });
}

void EditorHost::askExport()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Export Audio: your edits as they are now, to a new file");
    m.addItem (1, juce::String::fromUTF8 ("24-bit WAV\xe2\x80\xa6"));
    m.addItem (2, juce::String::fromUTF8 ("16-bit WAV\xe2\x80\xa6"));
    m.addItem (3, juce::String::fromUTF8 ("32-bit float WAV\xe2\x80\xa6"));
    if (exportHook)
    {
        m.addSectionHeader ("Export screen: packs and other formats");
        const bool saved = ! doc->modified() && ownInLibrary().there();
        m.addItem (4, saved ? juce::String::fromUTF8 ("Export the saved version\xe2\x80\xa6") : juce::String ("Export the saved version (save your changes first)"), saved);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (window.button ("Export")), [safe = juce::Component::SafePointer<EditorHost> (this)] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 4) { if (safe->doc->virtualSample()) safe->exportHook (safe->doc->virtualSample()->id, safe->doc->name()); return; }
        safe->askExportAudio (r == 1 ? EditorAudioFormat { 24, false } : r == 2 ? EditorAudioFormat { 16, false } : EditorAudioFormat { 32, true });
    });
}

void EditorHost::askExportAudio (EditorAudioFormat format)
{
    const auto start = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (juce::String::fromUTF8 (editorAudioFileName (doc->name()).c_str()));
    chooser = std::make_unique<juce::FileChooser> ("Export Audio (" + juce::String (format.text()) + ")", start, "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<EditorHost> (this), format] (const juce::FileChooser& c)
    {
        const auto f = c.getResult();
        if (safe == nullptr || f == juce::File()) return;
        const auto name = f.hasFileExtension ("wav") ? f.getFileNameWithoutExtension() : f.getFileName();
        safe->exportAudioTo (utf8ToPath (f.getParentDirectory().getFullPathName().toStdString()), name.toStdString(), format, false);
    });
}

void EditorHost::exportAudioTo (std::filesystem::path folder, std::string name, EditorAudioFormat format, bool replace)
{
    juce::Component::SafePointer<EditorHost> safe (this);
    exportAudio (folder, name, format, replace, [safe, folder, name, format] (Result<EditorAudioFile> made)
    {
        if (safe == nullptr) return;
        auto text = [] (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); };
        if (! made && made.error().code == "exists")
        {
            const auto other = freeEditorAudioName (folder, name);
            auto* w = new juce::AlertWindow ("Replace the file?", text ("\"" + editorAudioFileName (name) + "\" is in that folder already."), juce::MessageBoxIconType::WarningIcon, safe.getComponent());
            w->addButton (text ("Keep Both (" + editorAudioFileName (other) + ")"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Replace", 2);
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, folder, name, other, format] (int r)
            {
                if (safe != nullptr && r != 0) safe->exportAudioTo (folder, r == 1 ? other : name, format, r == 2);
            }), true);
            return;
        }
        if (! made) { safe->failed ("Nothing was exported", made.error().message); return; }
        auto* w = new juce::AlertWindow ("Exported", text (safe->exportedText (*made, format)), safe->sourceWatch->last() == SourceWatch::Found::same ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon, safe.getComponent());
        w->addButton ("OK", 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
        w->addButton ("Show the File", 1);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([file = juce::File (text (pathToUtf8 (made->file)))] (int r) { if (r == 1) file.revealToUser(); }), true);
    });
}

std::string EditorHost::exportedText (const EditorAudioFile& made, EditorAudioFormat format) const
{
    std::string t = pathToUtf8 (made.file.filename()) + "\n" + clock (made.sampleRate > 0 ? (double) made.frames / made.sampleRate : 0) + ", " + std::to_string (made.sampleRate) + " Hz, "
                    + (made.channels == 1 ? "mono" : made.channels == 2 ? "stereo" : std::to_string (made.channels) + " channels") + ", " + format.text()
                    + (made.dither == "none" ? "" : ", dithered") + ". Read back and checked.";
    if (made.clippedSamples > 0) t += "\n\n" + std::to_string (made.clippedSamples) + " samples were above full scale and are clipped. Lower the gain, or export 32-bit float.";
    const auto found = sourceWatch->last();
    if (found == SourceWatch::Found::changed)
        t += "\n\nMade from the earlier audio: the original file has changed since this editor opened. This export uses the audio loaded then, not the file as it is now.";
    else if (found != SourceWatch::Found::same)
        t += "\n\nThe original file could not be checked now. This export uses the audio loaded when this editor opened.";
    return t;
}

std::optional<int> EditorHost::sourceRoot() const
{
    const auto root = library::establishedRootNote (model.database(), doc->source().sampleId);
    return root ? std::optional<int> (root->midi) : std::nullopt;
}

// ------------------------------------------------------------------------------------------ SV-BETA-016
std::string EditorHost::dragWanted() const   // the edit, its name and the root the file states
{
    const auto root = sourceRoot();
    return doc->controller().session().recipeHash() + "\n" + doc->name() + (root ? "\n" + std::to_string (*root) : std::string());
}

std::optional<std::filesystem::path> EditorHost::dragFile() const
{
    std::error_code ec;
    if (dragReady.empty() || dragReadyFor != dragWanted() || ! std::filesystem::exists (dragReady, ec)) return std::nullopt;
    return dragReady;
}

void EditorHost::prepareDragFile()
{
    const auto hash = doc->controller().session().recipeHash();
    const auto wanted = dragWanted();
    if (! window.content().refusals.empty() || dragFile() || dragRendering == wanted) return;
    dragRendering = wanted;
    // one folder per edit, named by its recipe: a later edit of the same name never changes a file already dropped
    const auto base = dragFolder / hash.substr (0, 16);
    EditorAudioRequest rq { doc->pcm(), doc->controller().recipe(), doc->name(), {}, { 24, false }, {}, doc->source().file, false, sourceRoot() };
    juce::Component::SafePointer<EditorHost> safe (this);
    model.startWorker ([safe, rq = std::move (rq), base, wanted, scratch = platform::cacheFolder() / "editor-export", closing = closing, alive = model.aliveFlag(), reading = sourceWatch->reading()]() mutable
    {
        const auto source = reading();           // D-63 (stream W): as for an exported file
        auto folder = base;
        std::error_code ec;
        // a file from an earlier session is not trusted to be as it was left: it stays, and this one goes beside it
        for (int i = 2; std::filesystem::exists (folder / utf8ToPath (editorAudioFileName (rq.name)), ec); ++i) folder = utf8ToPath (pathToUtf8 (base) + "-" + std::to_string (i));
        std::filesystem::create_directories (folder, ec);
        rq.folder = folder;
        auto made = writeEditorAudio (rq, scratch, closing.get());
        const auto file = made ? made->file : std::filesystem::path();
        const auto why = made ? std::string() : made.error().message;
        juce::MessageManager::callAsync ([safe, alive, file, wanted, why, source]
        {
            if (! alive->load() || safe == nullptr) return;
            safe->sourceWatch->take (source);
            if (safe->dragRendering == wanted) safe->dragRendering.clear();
            if (file.empty()) { safe->window.showRefusal ({ "the WAV to drag could not be made: " + why }); return; }
            safe->dragReady = file;
            safe->dragReadyFor = wanted;
        });
    });
}

bool EditorHost::shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails& d, juce::StringArray& files, bool& canMoveFiles)
{
    canMoveFiles = false;   // a copy: the receiver never takes the file away
    if ((std::int64_t) (juce::int64) d.description.getProperty ("sonicVaultEditorTile", -1) != tileToken()) return false;
    if (const auto f = dragFile())
    {
        files.add (juce::String::fromUTF8 (pathToUtf8 (*f).c_str()));
        return true;
    }
    prepareDragFile();
    if (window.standingNotice().empty()) window.showRefusal ({ "the WAV of your edits was still being made. Drag it again in a moment" });
    return false;
}

void EditorHost::closeButtonPressed()
{
    juce::Component::SafePointer<EditorHost> safe (this);
    askToSave ([safe] (bool saved)
    {
        if (! saved || safe == nullptr) return;
        safe->askAboutUndone ([safe] (bool proceed) { if (proceed && safe != nullptr && safe->onClosed) safe->onClosed (safe.getComponent()); });
    });
}

void EditorHost::askToSave (std::function<void (bool)> then)
{
    followLibrary();
    if (! unsaved()) { then (true); return; }
    if (onlyUndone()) { holdEdit(); then (true); return; }       // the question about undone slices follows (closing: askAboutUndone)
    juce::Component::SafePointer<EditorHost> safe (this);
    holdEdit();
    showIdentity();
    const bool newer = newerElsewhere();
    auto* w = new juce::AlertWindow ("Save changes?", juce::String::fromUTF8 (unsavedText().c_str()),
                                     juce::MessageBoxIconType::QuestionIcon, &window);
    w->addButton (newer ? "Save as Newest" : "Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    if (newer) w->addButton ("Save as New Sample", 3);
    w->addButton ("Don't Save", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, then, newer] (int result)
    {
        if (result == 0) { then (false); return; }   // Cancel
        if (newer && result != 2 && safe != nullptr) { safe->saveChosen (result == 3 ? 2 : 1, then); return; }
        if (result == 1 && safe != nullptr) { safe->save (then); return; }   // the markers too, asking about moved slices
        then (true);
    }), true);
}

namespace { void askBeforeRedoIsLost (AppModel&, const std::set<std::int64_t>& answered, std::function<void (bool)>); }

void EditorHost::confirmQuit (std::vector<juce::Component::SafePointer<EditorHost>> editors, std::function<void (bool)> done, AppModel* quitting)
{
    std::vector<std::pair<juce::Component::SafePointer<EditorHost>, bool>> all;
    for (auto& e : editors) { if (e != nullptr) e->followLibrary(); all.emplace_back (e, false); }
    if (quitting != nullptr)
        done = [quitting, editors, done] (bool proceed)
        {
            if (! proceed) { done (false); return; }
            // An editor that still holds the slices has just been asked about them, as an edit that is not saved
            std::set<std::int64_t> answered;
            for (const auto& u : quitting->undoneSlices())
                for (const auto& e : editors)
                    if (e != nullptr && e->onlyUndone()) e->holdEdit();        // Cancel must not lose what the window shows
                    else if (e != nullptr && e->doc->virtualSample() && e->doc->virtualSample()->id == u.virtualId)
                    {
                        auto& session = e->doc->controller().session();
                        const auto start = session.recipe().region.startFrame;
                        const auto holds = [&] (const auto& m) { return m.startFrame == start || std::any_of (session.sliceMarkers().begin(), session.sliceMarkers().end(), [&] (const auto& h) { return h.frame == m.startFrame; }); };
                        if (! session.sliceMarkers().empty() && std::all_of (u.markers.begin(), u.markers.end(), holds)) answered.insert (u.virtualId);
                    }
            askBeforeRedoIsLost (*quitting, answered, done);
        };
    askEach (std::move (all), std::move (done), quitting != nullptr);
}

void EditorHost::askEach (std::vector<std::pair<juce::Component::SafePointer<EditorHost>, bool>> editors, std::function<void (bool)> done, bool quitting)
{
    // From the first again after every answer: while a question was open, or by its answer, another editor's edit may have come to be not saved.
    const auto next = std::find_if (editors.begin(), editors.end(), [quitting] (const auto& e) { return ! e.second && e.first != nullptr && e.first->unsaved() && ! (quitting && e.first->onlyUndone()); });
    if (next == editors.end()) { done (true); return; }
    next->second = true;
    auto* e = next->first.getComponent();
    e->holdEdit();                       // before the window comes forward and reads the markers again
    e->bringForward();
    e->askToSave ([editors, done, quitting] (bool proceed)
    {
        if (! proceed) { done (false); return; }
        askEach (editors, done, quitting);
    });
}

std::optional<virt::UndoneSlices> EditorHost::undoneHere() const
{
    if (! doc->virtualSample()) return std::nullopt;
    for (auto& u : model.undoneSlices()) if (u.virtualId == doc->virtualSample()->id) return u;
    return std::nullopt;
}

bool EditorHost::onlyUndone() const
{
    if (ownInLibrary().state != editor::InLibrary::State::otherMarkers) return false;
    const auto undone = undoneHere();
    if (! undone) return false;
    const auto& session = doc->controller().session();
    std::set<std::int64_t> here, there;
    for (const auto& m : session.sliceMarkers()) here.insert (m.frame);
    for (const auto& m : undone->markers) if (m.startFrame != session.recipe().region.startFrame) there.insert (m.startFrame);
    here.erase (session.recipe().region.startFrame);
    return ! here.empty() && here == there;
}

namespace {
juce::String slicesOf (std::size_t n) { return juce::String (n) + (n == 1 ? " slice marker" : " slice markers"); }

/** The question of Review 08, section 6. 1: restore, 2: keep Undo, 0: Cancel. */
void askAboutSlices (juce::Component* over, const juce::String& text, const juce::String& restore, const juce::String& keep, std::function<void (int)> then)
{
    auto* q = new juce::AlertWindow ("Undone slices", text, juce::MessageBoxIconType::QuestionIcon, over);
    q->setDescription (text);              // for screen readers, and for the self-test
    q->addButton (restore, 1, juce::KeyPress (juce::KeyPress::returnKey));
    q->addButton (keep, 2);
    q->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    q->enterModalState (true, juce::ModalCallbackFunction::create (std::move (then)), true);
}

void sayNotRestored (juce::Component* over, const std::string& why)
{
    auto* w = new juce::AlertWindow ("The slices were not restored", juce::String::fromUTF8 ((why + "\n\nNothing was changed, and SONIC-VAULT stays open.").c_str()), juce::MessageBoxIconType::WarningIcon, over);
    w->addButton ("OK", 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, nullptr, true);
}

/** Quit: Redo does not outlive the app. `answered`: samples whose own question already was about these slices. */
void askBeforeRedoIsLost (AppModel& model, const std::set<std::int64_t>& answered, std::function<void (bool)> done)
{
    auto lost = model.undoneSlices();
    std::erase_if (lost, [&] (const auto& u) { return answered.count (u.virtualId) > 0; });
    if (lost.empty()) { done (true); return; }
    juce::String text = "You have undone previously saved slice markers. After quitting SONIC-VAULT, Redo cannot bring them back.\n";
    for (std::size_t i = 0; i < lost.size() && i < 5; ++i) text << "\n" << juce::String::fromUTF8 (("\u201c" + lost[i].name + "\u201d: ").c_str()) << slicesOf (lost[i].missing);
    if (lost.size() > 5) text << "\nand " << juce::String (lost.size() - 5) << " more";
    auto* over = juce::TopLevelWindow::getActiveTopLevelWindow();
    askAboutSlices (over, text, "Restore slices and quit", "Quit keeping Undo", [&model, done, safe = juce::Component::SafePointer<juce::Component> (over)] (int choice)
    {
        if (choice == 0) { done (false); return; }
        if (choice == 1) if (const auto why = model.restoreUndoneSlices()) { sayNotRestored (safe.getComponent(), *why); done (false); return; }
        done (true);
    });
}
} // namespace

void EditorHost::askAboutUndone (std::function<void (bool)> then)
{
    const auto undone = undoneHere();
    if (! undone || ! undone->plainRedo) { then (true); return; }        // nothing is lost by closing: Redo and the question at Quit remain
    askAboutSlices (&window, juce::String::fromUTF8 (("You have undone previously saved slice markers of \u201c" + doc->name() + "\u201d (").c_str()) + slicesOf (undone->missing)
                             + "). Edit > Redo can bring them back until you quit SONIC-VAULT.",
                    "Restore slices and close", "Close keeping Undo", [safe = juce::Component::SafePointer<EditorHost> (this), id = undone->virtualId, then] (int choice)
    {
        if (choice == 0 || safe == nullptr) { then (false); return; }
        if (choice == 1) if (const auto why = safe->model.restoreUndoneSlices (id)) { sayNotRestored (safe.getComponent(), *why); then (false); return; }
        then (true);
    });
}

std::string EditorHost::unsavedText() const
{
    using State = editor::InLibrary::State;
    const auto own = ownInLibrary().state;
    const auto name = "\u201c" + doc->name() + "\u201d";
    if (own == State::unreadable) return name + ": the library cannot be read now, so it is not known whether this edit is saved.";
    if (doc->virtualSample() && own == State::gone) return name + " was deleted. Save keeps this edit as a new edited sample.";
    if (newerElsewhere()) return "A newer version of " + name + " was saved elsewhere. This editor still holds the edit made here, which is not saved. Every saved version stays in the list of versions.";
    return doc->name() + " has changes that are not saved." + (markersElsewhere ? " Its slice markers were also changed in the main window; the ones here are yours." : "");
}

std::int64_t EditorHost::newestVersion() const
{
    if (! doc->virtualSample()) return 0;
    try { return model.database().scalarInt ("SELECT coalesce(max(seq), 0) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (doc->virtualSample()->id)); }
    catch (const std::exception&) { return 0; }
}

bool EditorHost::newerElsewhere() const
{
    return doc->virtualSample() && ownInLibrary().state == editor::InLibrary::State::otherRecipe && newestVersion() > versionSeen;
}

} // namespace sv::gui
