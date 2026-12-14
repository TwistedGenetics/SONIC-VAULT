#include "EditorHost.h"
#include "sv/core/Embedded.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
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

EditorHost* EditorHost::midiTarget = nullptr;
int EditorHost::nextKeyBase = 0;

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
    : juce::DocumentWindow ("Sample Editor", editor::gui::Theme::colours().base, juce::DocumentWindow::allButtons), model (m), doc (std::move (d)),
      keyBase ((nextKeyBase++ % 1000000) * 128)   // P-11: each window its own engine keys, so one window's note-off never releases another's
{
    loadEditorFonts();
    setUsingNativeTitleBar (true);
    window.setDrawsTitleBar (false);   // the system title bar is the mockup's title bar
    window.setHostConnected (true);
    window.setHostUnavailable ("render", kRender);
    window.setHostUnavailable ("export", kExport);
    window.setHostUnavailable ("tile", kTile);
    window.setHostUnavailable ("slices-to-virtual", "");   // D-40: this host stores slices (Stream B's commands)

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
    loadSlices();
    binding = std::make_unique<editor::gui::EditorBinding> (window, doc->controller());
    binding->onHostEvent = [this] (const W::Event& e) { hostEvent (e); };
    binding->onRecipeChanged = [this] { showIdentity(); };
    showIdentity();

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
    releaseKeys();                     // P-11: this window's notes fade out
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
    {
        const auto ids = doc->controller().session().sliceIds();   // D-40: "Slices -> N" counts the slices not made yet
        c.slicesToMake = (int) std::count_if (ids.begin(), ids.end(), [] (const auto& id) { return ! id.has_value(); });
    }
    window.setContent (std::move (c));
    setName (juce::String::fromUTF8 ((window.windowTitle() + (unsaved() ? " \xe2\x80\x94 Edited" : "")).c_str()));
}

void EditorHost::failed (const std::string& what, const std::string& why)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (what.c_str()), juce::String::fromUTF8 (why.c_str()));
}

void EditorHost::hostEvent (const W::Event& e)
{
    if ((e.name == "save" || e.name == "save-variation") && model.writesBlocked())
    {
        failed ("Could not save", *model.writesBlocked());   // SV-R26: an organisation job holds the library (AppModel::writesBlocked)
        return;
    }
    if (e.name == "save") save ([] (bool) {});
    else if (e.name == "slices-to-virtual") askMakeSlices();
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
    else if (e.name == "play") { if (e.a != 0) play(); else { releaseKeys(); model.stop(); } }
    else if (e.name == "play-slice") play ((int) e.a);
    else if (e.name == "stop") { renderGeneration->fetch_add (1); releaseKeys(); model.stop(); }
    else if (e.name == "loop") { loopOn = e.a != 0; model.setLoop (loopOn); }
    else if (e.name == "note-on") noteOn ((int) e.a, (int) e.b);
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
    releaseKeys();                       // Play replaces the notes from the keys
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

void EditorHost::timerCallback()
{
    if (! model.playing())
    {
        // the engine takes a new clip at its next audio block: "not playing" before it has been seen
        // playing is not the end (for up to a second), or a note would lose its key before it sounds
        if (! startSeen && ++startWaitTicks < 30) return;
        stopTimer();
        playingClipId = 0;
        return;
    }
    startSeen = true;
    window.transportView().setPosition (clock (model.positionSeconds()), "/ " + clock (playingSeconds));
}

void EditorHost::activeWindowStatusChanged()
{
    juce::DocumentWindow::activeWindowStatusChanged();
    if (! isActiveWindow()) return;
    midiTarget = this;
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
                safe->startWaiting (s.clipKey, clip);
            });
        });
        return;
    }
    if (audioInFlight == s.audioKey) return;   // the audio is being made: the waiting notes' clips follow it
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
    const auto down = held.find (note);
    if (down == held.end()) return;
    renderGeneration->fetch_add (1);   // a Play still rendering does not start over the note
    if (model.playing()) model.stop(); // a key takes over from Play (or the browser's preview), as before the voices
    const double seconds = clip->sampleRate > 0 ? (double) clip->frames() / clip->sampleRate : 0;
    // the note's voice, at its velocity (a note already sounding on this key is faded out by the engine)
    if (! model.playEditorNote (keyBase + note, std::move (clip), engine::AuditionEngine::velocityGain (down->second), loopOn)) return;
    sounding.erase (std::remove_if (sounding.begin(), sounding.end(), [note] (const auto& n) { return n.first == note; }), sounding.end());
    sounding.emplace_back (note, seconds);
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

// ------------------------------------------------------------------------------------------ D-40: slices
bool EditorHost::unsaved() const { return doc->modified() || doc->controller().session().slicesModified(); }

void EditorHost::loadSlices()
{
    storedStart.reset();
    storedOutside.clear();
    if (! doc->virtualSample()) return;   // a new virtual sample: nothing stored yet
    auto stored = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
    if (! stored) { failed ("Could not read the slice markers", stored.error().message); return; }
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
        else if (m.sliceVirtualId) storedOutside.push_back (m);   // outside the region with a slice: kept as it is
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
    if (! doc->virtualSample()) return;
    auto stored = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
    if (! stored) return;
    auto& session = doc->controller().session();
    auto linkAt = [&] (std::int64_t frame) -> std::optional<std::int64_t>
    {
        for (const auto& m : *stored) if (m.startFrame == frame) return m.sliceVirtualId;
        return std::nullopt;
    };
    std::vector<std::optional<std::int64_t>> ids { linkAt (session.recipe().region.startFrame) };
    for (const auto& m : session.sliceMarkers()) ids.push_back (linkAt (m.frame));
    if (ids == session.sliceIds()) return;
    session.setSliceIds (ids);
    showIdentity();
}

bool EditorHost::storesMarkers() const
{
    return ! doc->controller().session().sliceMarkers().empty() || storedStart.has_value() || ! storedOutside.empty();
}

std::vector<virt::SliceMarker> EditorHost::markersToStore() const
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
        virt::SliceMarker v;
        v.startFrame = m.frame;
        v.detector = m.detector;
        v.sensitivity = m.sensitivity;
        v.strength = m.strength;
        out.push_back (std::move (v));
    }
    for (const auto& m : storedOutside) out.push_back (m);
    return out;
}

std::vector<virt::SliceVersion> EditorHost::movedSlices (std::vector<std::string>* names) const
{
    // a slice whose marker is no longer where it was when stored: a new version of it (ADR-0031), and of the
    // slice before it when that one has a slice too (its end moved with the marker)
    std::vector<virt::SliceVersion> out;
    if (! doc->virtualSample()) return out;
    auto stored = virt::sliceMarkers (model.database(), doc->virtualSample()->id);
    if (! stored) return out;
    const auto& session = doc->controller().session();
    const auto ids = session.sliceIds();
    const auto recipes = session.sliceRecipes();
    auto storedFrame = [&] (std::int64_t sliceId) -> std::optional<std::int64_t>
    {
        for (const auto& m : *stored) if (m.sliceVirtualId == sliceId) return m.startFrame;
        return std::nullopt;
    };
    std::vector<bool> taken (ids.size(), false);
    auto add = [&] (std::size_t i)
    {
        if (i >= ids.size() || i >= recipes.size() || taken[i] || ! ids[i]) return;
        const auto at = storedFrame (*ids[i]);
        if (! at) return;
        taken[i] = true;
        out.push_back ({ *at, recipes[i] });
        if (names != nullptr)
        {
            auto q = model.database().prepare ("SELECT name FROM virtual_samples WHERE id = ?");
            q.bind (1, *ids[i]);
            names->push_back (q.step() ? q.text (0) : "virtual sample " + std::to_string (*ids[i]));
        }
    };
    for (std::size_t i = 0; i < ids.size() && i < recipes.size(); ++i)
    {
        if (! ids[i]) continue;
        const auto at = storedFrame (*ids[i]);
        if (! at || *at == recipes[i].region.startFrame) continue;
        if (i > 0) add (i - 1);
        add (i);
    }
    return out;
}

std::vector<std::string> EditorHost::movedSliceNames() const
{
    std::vector<std::string> names;
    movedSlices (&names);
    return names;
}

std::optional<std::string> EditorHost::saveNow()
{
    if (auto why = model.writesBlocked()) return *why;   // SV-R26
    const auto versions = movedSlices();
    if (doc->modified() || ! doc->virtualSample())
        if (auto r = doc->save(); ! r) return r.error().message;
    auto& session = doc->controller().session();
    if (storesMarkers() || ! versions.empty())
    {
        const auto vid = doc->virtualSample()->id;
        const virt::WriteGuard guard = [this] { return model.writesBlocked(); };
        RecipeStoreSlices store;
        std::string why;
        auto run = [&] (const std::string& what, const std::function<Result<void>()>& change)
        {
            const bool done = model.organise (what, [&]() -> Result<void>
            {
                auto r = change();
                if (! r) why = r.error().message;
                return r;
            });
            if (! done && why.empty()) why = model.writesBlocked().value_or ("refused");
            return done;
        };
        if (! versions.empty()
            && ! run ("Save slice versions", [&] { return virt::saveSliceVersions (model.organisation(), guard, store, vid, versions, "slice marker moved in the editor"); }))
            return why;
        if (! run ("Save slice markers", [&] { return virt::saveSliceMarkers (model.organisation(), guard, vid, markersToStore()); }))
            return why;
    }
    session.markSlicesSaved();
    loadSlices();   // the stored markers again: their links and what placed them
    binding->refresh();
    showIdentity();
    return std::nullopt;
}

void EditorHost::save (std::function<void (bool)> then)
{
    std::vector<std::string> names;
    const auto moved = movedSlices (&names);
    auto finish = [this, then]
    {
        if (auto why = saveNow()) { failed ("Could not save", *why); then (false); return; }
        then (true);
    };
    if (moved.empty()) { finish(); return; }
    // moving a marker that has a slice never rewrites the slice: Save offers a new version of it (ADR-0031)
    std::string list;
    for (std::size_t i = 0; i < names.size(); ++i) list += (i == 0 ? "" : ", ") + names[i];
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Save new versions of slices?",
                                     juce::String::fromUTF8 (("The markers of slices made before have moved: " + list + ". Saving makes a new version of "
                                                              + (names.size() == 1 ? "that slice" : "each of them") + "; the earlier versions stay.").c_str()),
                                     juce::MessageBoxIconType::QuestionIcon, this);
    w->addButton ("Save New Versions", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, finish, then] (int result)
    {
        if (result == 1 && safe != nullptr) finish();
        else then (false);
    }), true);
}

std::optional<std::string> EditorHost::makeSlicesNow (std::size_t& made)
{
    made = 0;
    if (auto why = model.writesBlocked()) return *why;
    // the markers must be stored before slices are made from them (Slices.h: makeSlices matches each recipe
    // to its stored marker); saving also stores the region start's marker
    if (unsaved() || ! doc->virtualSample() || ! storedStart)
    {
        if (auto why = saveNow()) return why;
        if (! storedStart)
        {
            const auto vid = doc->virtualSample()->id;
            const virt::WriteGuard guard = [this] { return model.writesBlocked(); };
            std::string why;
            const bool done = model.organise ("Save slice markers", [&]() -> Result<void>
            {
                auto r = virt::saveSliceMarkers (model.organisation(), guard, vid, markersToStore());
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
    return std::nullopt;
}

void EditorHost::askMakeSlices()
{
    const auto ids = doc->controller().session().sliceIds();
    const auto n = (std::size_t) std::count_if (ids.begin(), ids.end(), [] (const auto& id) { return ! id.has_value(); });
    if (n == 0) return;
    const auto moved = movedSliceNames();
    std::string text = "Make " + std::to_string (n) + (n == 1 ? " virtual sample" : " virtual samples") + " from the slices of " + doc->name()
                       + "? Each is made from the same source with its own recipe, named \xe2\x80\x9c" + doc->name() + " S01\xe2\x80\x9d and on (a provisional name).";
    if (unsaved() || ! doc->virtualSample()) text += " " + doc->name() + " and its slice markers are saved first.";
    if (! moved.empty()) text += " Slices whose markers moved get a new version.";
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Make slices?", juce::String::fromUTF8 (text.c_str()), juce::MessageBoxIconType::QuestionIcon, this);
    w->addButton ("Make Slices", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        std::size_t made = 0;
        if (auto why = safe->makeSlicesNow (made)) safe->failed ("Could not make the slices", *why);
    }), true);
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
    if (! unsaved()) { then (true); return; }
    juce::Component::SafePointer<EditorHost> safe (this);
    auto* w = new juce::AlertWindow ("Save changes?", juce::String::fromUTF8 ((doc->name() + " has changes that are not saved.").c_str()),
                                     juce::MessageBoxIconType::QuestionIcon, this);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Don't Save", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, then] (int result)
    {
        if (result == 0) { then (false); return; }   // Cancel
        if (result == 1 && safe != nullptr) { safe->save (then); return; }   // the markers too, asking about moved slices
        then (true);
    }), true);
}

void EditorHost::confirmQuit (std::vector<juce::Component::SafePointer<EditorHost>> editors, std::function<void (bool)> done)
{
    while (! editors.empty() && (editors.front() == nullptr || ! editors.front()->unsaved())) editors.erase (editors.begin());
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
