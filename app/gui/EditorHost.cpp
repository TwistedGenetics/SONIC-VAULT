#include "EditorHost.h"
#include "sv/core/Embedded.h"
#include "sv/core/Util.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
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
const std::string kExport = "Export is not connected to the export screens in the editor yet; they are waiting for the owner's approval.";
const std::string kTile = "Dragging a variation to a collection is not connected to the library organisation (Stream B) in the editor yet.";
const std::string kNoCollection = "Not connected to collections yet";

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

EditorHost* EditorHost::midiTarget = nullptr;

void EditorHost::openAsync (AppModel& model, std::int64_t sampleId, std::function<void (std::unique_ptr<EditorHost>, std::string)> done)
{
    auto info = editor::EditorDocument::sourceInfo (model.database(), sampleId, model.absolutePath (sampleId));
    if (! info) { done (nullptr, info.error().message); return; }
    const auto alive = model.aliveFlag();
    model.startWorker ([&model, alive, source = *info, ready = std::move (done)]
    {
        // the whole source decoded, its PCM hash and its waveform levels made: off the message thread
        auto decoded = editor::EditorDocument::decode (source);
        juce::MessageManager::callAsync ([&model, alive, source, decoded, ready]
        {
            if (! alive->load()) return;   // the app is closing: nothing here may touch the model
            if (! decoded) { ready (nullptr, decoded.error().message); return; }
            auto doc = editor::EditorDocument::open (model.database(), source, *decoded);
            if (! doc) { ready (nullptr, doc.error().message); return; }
            ready (std::make_unique<EditorHost> (model, std::move (*doc)), {});
        });
    });
}

EditorHost::EditorHost (AppModel& m, std::unique_ptr<editor::EditorDocument> d)
    : juce::DocumentWindow ("Sample Editor", editor::gui::Theme::colours().base, juce::DocumentWindow::allButtons), model (m), doc (std::move (d))
{
    loadEditorFonts();
    setUsingNativeTitleBar (true);
    window.setDrawsTitleBar (false);   // the system title bar is the mockup's title bar
    window.setHostConnected (true);
    window.setHostUnavailable ("render", kRender);
    window.setHostUnavailable ("export", kExport);
    window.setHostUnavailable ("tile", kTile);

    W::Content c;
    const auto pcm = doc->pcm();
    c.pcm = pcm;
    c.levels = doc->levels();
    c.viewFrom = 0;
    c.viewTo = (double) pcm->frames();
    c.sourceFile = doc->source().fileName;
    c.variationName = doc->name() + "_Alt";
    c.collection = kNoCollection;   // Stream B's organisation
    c.midiDevice = "none";
    c.midiChannel = 0;                // the app takes notes from every channel
    c.midiActivity = { false, false, false, false };
    c.keysOn.clear();
    c.keys = { 41, 79, 60, std::nullopt, true, std::nullopt };
    showKeys (c);
    c.position = clock (0);
    window.setContent (c);
    binding = std::make_unique<editor::gui::EditorBinding> (window, doc->controller());
    binding->onHostEvent = [this] (const W::Event& e) { hostEvent (e); };
    binding->onRecipeChanged = [this] { showIdentity(); };
    binding->onRefused = [this] (const std::vector<std::string>& why) { window.showRefusal (why); };   // PB: the reason, in the window
    showIdentity();
    // S-6: the spectrogram's lanes are computed as the model's background jobs, their results posted back here
    // (dropped when the app is closing); the processed side is rendered on a worker when the tab asks for it
    window.setSpectrogramJobs ([this] (std::function<void()> job) { model.startWorker (std::move (job)); },
                               [alive = model.aliveFlag()] (std::function<void()> f) { juce::MessageManager::callAsync ([alive, f] { if (alive->load()) f(); }); });
    window.onProcessedAudioWanted = [this] { renderForSpectrogram(); };

    setContentNonOwned (&window, false);
    setResizable (true, false);
    setResizeLimits (W::minimumWidth, W::minimumHeight - W::titleBarHeight, 16384, 16384);
    auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr
                    ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt()
                    : juce::Rectangle<int> (0, 0, 1680, 1050);
    const int w = juce::jlimit (W::minimumWidth, juce::jmax (W::minimumWidth, area.getWidth()), 1680);
    const int h = juce::jlimit (W::minimumHeight - W::titleBarHeight, juce::jmax (W::minimumHeight - W::titleBarHeight, area.getHeight() - 40),
                                1050 - W::titleBarHeight);
    centreWithSize (w, h);
    setVisible (true);
    window.grabKeyboardFocus();

    // P-11: MIDI reaches the editor active last, polled from the app's note state
    midiTarget = this;
    midiSource = [this] (int note) { return model.noteVelocity (note); };
    midiPoll.tick = [this] { pollMidi(); };
    midiPoll.startTimer (10);
}

EditorHost::~EditorHost()
{
    midiPoll.stopTimer();
    if (midiTarget == this) midiTarget = nullptr;
    closing->store (true);             // key renders still running stop early
    stopTimer();
    renderGeneration->fetch_add (1);   // renders still running are no longer wanted
    if (playingClipId != 0 && model.playing()) model.stop();
    binding.reset();
    clearContentComponent();
}

void EditorHost::showIdentity()
{
    auto c = window.content();
    c.sampleName = doc->name();
    c.titleDetail = doc->titleDetail();
    c.renderKey = doc->controller().view().renderKey;
    c.dragFileName = doc->name() + ".wav";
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
    window.setContent (std::move (c));
    setName (juce::String::fromUTF8 ((window.windowTitle() + (doc->modified() ? " \xe2\x80\x94 Edited" : "")).c_str()));
}

void EditorHost::failed (const std::string& what, const std::string& why)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (what.c_str()), juce::String::fromUTF8 (why.c_str()));
}

void EditorHost::hostEvent (const W::Event& e)
{
    if (e.name == "save")
    {
        if (auto r = doc->save(); ! r) failed ("Could not save", r.error().message);
        showIdentity();
    }
    else if (e.name == "save-variation")
    {
        if (auto r = doc->saveAsVariation (e.text); ! r) failed ("Could not save the variation", r.error().message);
        else
        {
            auto c = window.content();
            c.variationName = doc->name() + "_Alt";
            window.setContent (std::move (c));
        }
        showIdentity();
    }
    else if (e.name == "version")
    {
        if (auto r = doc->openVersion ((std::size_t) e.a); ! r) failed ("Could not open the version", r.error().message);
        binding->refresh();
        showIdentity();
    }
    else if (e.name == "close") closeButtonPressed();
    else if (e.name == "audition") audition = (int) e.a;
    else if (e.name == "play") { if (e.a != 0) play(); else { sounding = -1; model.stop(); } }
    else if (e.name == "play-slice") play ((int) e.a);
    else if (e.name == "stop") { renderGeneration->fetch_add (1); wanted = sounding = -1; model.stop(); }
    else if (e.name == "loop") { loopOn = e.a != 0; model.setLoop (loopOn); }
    else if (e.name == "note-on") noteOn ((int) e.a);
    else if (e.name == "note-off") noteOff ((int) e.a);
    // name, copy-as and collection stay in the window until the organisation (Stream B) takes them
}

void EditorHost::play (int slice)
{
    if (! model.canAudition()) { failed ("No audio output", "The app has no audio device open (Audio, MIDI and Preferences)."); return; }
    const auto view = doc->controller().view();
    const bool processed = audition == 0 && view.refusals.empty();
    recipe::Recipe r = doc->controller().recipe();
    if (slice >= 0)
    {
        const auto slices = doc->controller().session().sliceRecipes();
        if (slice >= (int) slices.size()) return;
        r = slices[(std::size_t) slice];
    }
    const double rate = model.auditionDeviceRate();
    const std::int64_t clipId = -(doc->source().sampleId * 4 + (processed ? 1 : 2));
    const int generation = renderGeneration->fetch_add (1) + 1;
    wanted = sounding = -1;              // Play replaces a note from the keys
    auto gen = renderGeneration;
    juce::Component::SafePointer<EditorHost> safe (this);
    model.startWorker ([safe, gen, generation, processed, slice, rec = std::move (r), pcm = doc->pcm(), rate, clipId]
    {
        engine::ClipPtr clip;
        std::string error;
        if (processed || slice >= 0)
        {
            // a newer play, a stop or closing the window cancels this render (polled between its stages)
            struct Ticket { const std::atomic<int>* gen; int generation; } ticket { gen.get(), generation };
            const render::CancelCheck stale { &ticket, [] (const void* t)
            {
                const auto* k = static_cast<const Ticket*> (t);
                return k->gen->load() != k->generation;
            } };
            auto made = editor::EditorDocument::processedClip (pcm, rec, rate, clipId, stale);
            if (made) clip = *made; else error = made.error().message;
        }
        else clip = editor::EditorDocument::originalClip (*pcm, rate, clipId);
        juce::MessageManager::callAsync ([safe, gen, generation, clip, error]
        {
            if (safe == nullptr || gen->load() != generation) return;   // closed, or a newer play replaced it
            if (! clip) { safe->failed ("Could not play", error); return; }
            safe->playingClipId = clip->sampleId;
            safe->playingSeconds = clip->sampleRate > 0 ? (double) clip->frames() / clip->sampleRate : 0;
            safe->model.playEditorClip (clip, safe->loopOn);
            safe->startSeen = false;
            safe->startWaitTicks = 0;
            safe->startTimerHz (30);
        });
    });
}

void EditorHost::renderForSpectrogram()
{
    const auto hash = doc->controller().session().recipeHash();
    if (hash == spectrogramRendering || ! window.content().refusals.empty()) return;   // already on its way, or no render to make
    spectrogramRendering = hash;
    const auto& r = doc->controller().recipe();
    juce::Component::SafePointer<EditorHost> safe (this);
    const auto alive = model.aliveFlag();
    model.startWorker ([safe, alive, hash, rec = r, pcm = doc->pcm(), closing = closing]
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
            safe->window.setProcessedAudio (out, hash, rec.region.startFrame, rec.region.endFrame, render::pitchRatio (rec), rec.region.reverse);
        });
    });
}

void EditorHost::timerCallback()
{
    if (! model.playing())
    {
        // the engine takes a new clip at its next audio block: "not playing" before it has been seen
        // playing is not the end (for up to a second), or a note would lose its key before it sounds
        if (! startSeen && ++startWaitTicks < 30) return;
        stopTimer();
        playingClipId = 0;
        sounding = -1;
        return;
    }
    startSeen = true;
    window.transportView().setPosition (clock (model.positionSeconds()), "/ " + clock (playingSeconds));
}

void EditorHost::activeWindowStatusChanged()
{
    juce::DocumentWindow::activeWindowStatusChanged();
    if (isActiveWindow()) midiTarget = this;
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

void EditorHost::noteOn (int note)
{
    if (! model.canAudition())
    {
        // said once per window: a keyboard player would otherwise get a message for every key
        if (! noOutputSaid) failed ("No audio output", "The app has no audio device open (Audio, MIDI and Preferences).");
        noOutputSaid = true;
        return;
    }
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
        s.audioKey = "slice " + recipe::recipeHash (s.recipe);
    }
    else if (audition == 0 && c.refusals.empty())   // A · Processed, as Play does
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
    wanted = note;
    wantedSound = s;
    if (const auto it = noteClips.find (s.clipKey); it != noteClips.end()) startNote (note, it->second.second);
    else requestClip (s);
}

void EditorHost::noteOff (int note)
{
    if (wanted == note) wanted = -1;
    if (sounding != note) return;   // another key took over (the engine plays one sound)
    sounding = -1;
    if (model.playing()) model.stop();
}

void EditorHost::requestClip (const KeySound& s)
{
    if (clipsInFlight.count (s.clipKey) != 0) return;   // being made: it plays when ready if still wanted
    const double rate = model.auditionDeviceRate();
    const std::int64_t clipId = -(doc->source().sampleId * 4 + 3);
    juce::Component::SafePointer<EditorHost> safe (this);
    if (keyAudio != nullptr && keyAudioKey == s.audioKey)
    {
        // the audio is made: only this note's resampling
        clipsInFlight.insert (s.clipKey);
        model.startWorker ([safe, s, audio = keyAudio, rate, clipId]
        {
            auto clip = editor::noteClip (*audio, s.ratio, rate, clipId);
            juce::MessageManager::callAsync ([safe, s, clip]
            {
                if (safe == nullptr) return;
                safe->clipsInFlight.erase (s.clipKey);
                safe->keepClip (s.clipKey, s.audioKey, clip);
                if (safe->wanted >= 0 && safe->wantedSound.clipKey == s.clipKey) safe->startNote (safe->wanted, clip);
            });
        });
        return;
    }
    if (audioInFlight == s.audioKey) return;   // the audio is being made: the wanted note's clip follows it
    audioInFlight = s.audioKey;
    clipsInFlight.insert (s.clipKey);
    model.startWorker ([safe, s, pcm = doc->pcm(), rate, clipId, closing = closing]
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
        if (audio != nullptr && ! closing->load()) clip = editor::noteClip (*audio, s.ratio, rate, clipId);
        juce::MessageManager::callAsync ([safe, s, audio, clip, error]
        {
            if (safe == nullptr) return;
            auto& h = *safe;
            h.clipsInFlight.erase (s.clipKey);
            if (h.audioInFlight == s.audioKey) h.audioInFlight.clear();
            if (audio == nullptr)
            {
                if (h.wanted >= 0 && h.wantedSound.audioKey == s.audioKey) { h.wanted = -1; h.failed ("Could not play the key", error); }
                return;
            }
            if (h.audioInFlight.empty()) { h.keyAudio = audio; h.keyAudioKey = s.audioKey; }   // unless a newer one is coming
            if (clip != nullptr) h.keepClip (s.clipKey, s.audioKey, clip);
            if (h.wanted < 0) return;
            if (const auto it = h.noteClips.find (h.wantedSound.clipKey); it != h.noteClips.end()) h.startNote (h.wanted, it->second.second);
            else h.requestClip (h.wantedSound);   // another key was pressed meanwhile: its resampling
        });
    });
}

void EditorHost::keepClip (const std::string& clipKey, const std::string& audioKey, engine::ClipPtr clip)
{
    if (clip == nullptr || noteClips.count (clipKey) != 0) return;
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
    const auto& on = window.content().keysOn;
    if (std::find (on.begin(), on.end(), note) == on.end()) { if (wanted == note) wanted = -1; return; }
    renderGeneration->fetch_add (1);   // a Play still rendering does not start over the note
    sounding = note;
    playingClipId = clip->sampleId;
    playingSeconds = clip->sampleRate > 0 ? (double) clip->frames() / clip->sampleRate : 0;
    model.playEditorClip (std::move (clip), loopOn);
    startSeen = false;
    startWaitTicks = 0;
    startTimerHz (30);
}

void EditorHost::pollMidi()
{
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
    // the MIDI line: the app's MIDI input, every channel, a dot for each note held (up to four)
    const auto name = model.midiDeviceName();
    const std::string device = name.isEmpty() ? std::string ("none") : name.toStdString();
    const std::string shown = device + "\n" + std::to_string (std::min (held, 4));
    if (shown == midiShown) return;
    midiShown = shown;
    window.setMidiInput (device, 0, { held > 0, held > 1, held > 2, held > 3 });
}

void EditorHost::closeButtonPressed()
{
    juce::Component::SafePointer<EditorHost> safe (this);
    askToSave ([safe] (bool proceed)
    {
        if (proceed && safe != nullptr && safe->onClosed) safe->onClosed (safe.getComponent());
    });
}

void EditorHost::askToSave (std::function<void (bool)> then)
{
    if (! doc->modified()) { then (true); return; }
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Save changes?", juce::String::fromUTF8 ((doc->name() + " has changes that are not saved.").c_str()),
                                     juce::MessageBoxIconType::QuestionIcon, this);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Don't Save", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, then] (int result)
    {
        if (result == 0) { then (false); return; }   // Cancel
        if (result == 1 && safe != nullptr)
        {
            if (auto r = safe->doc->save(); ! r) { safe->failed ("Could not save", r.error().message); then (false); return; }
            safe->showIdentity();
        }
        then (true);
    }), true);
}

void EditorHost::confirmQuit (std::vector<juce::Component::SafePointer<EditorHost>> editors, std::function<void (bool)> done)
{
    while (! editors.empty() && (editors.front() == nullptr || ! editors.front()->doc->modified())) editors.erase (editors.begin());
    if (editors.empty()) { done (true); return; }
    auto* next = editors.front().getComponent();
    editors.erase (editors.begin());
    next->toFront (true);
    next->askToSave ([editors, done] (bool proceed)
    {
        if (! proceed) { done (false); return; }
        confirmQuit (editors, done);
    });
}

} // namespace sv::gui
