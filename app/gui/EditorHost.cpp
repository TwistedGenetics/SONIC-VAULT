#include "EditorHost.h"
#include "sv/core/Embedded.h"
#include "sv/core/Util.h"
#include "sv/recipe/RecipeIO.h"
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

} // namespace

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
    c.midiActivity = { false, false, false, false };
    c.keysOn.clear();
    c.keys = { 41, 79, 60, std::nullopt, true, std::nullopt };
    c.position = clock (0);
    window.setContent (c);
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
}

EditorHost::~EditorHost()
{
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
    window.setContent (std::move (c));
    setName (juce::String::fromUTF8 ((window.windowTitle() + (doc->modified() ? " \xe2\x80\x94 Edited" : "")).c_str()));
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
    else if (e.name == "play") { if (e.a != 0) play(); else model.stop(); }
    else if (e.name == "play-slice") play ((int) e.a);
    else if (e.name == "stop") { renderGeneration->fetch_add (1); model.stop(); }
    else if (e.name == "loop") { loopOn = e.a != 0; model.setLoop (loopOn); }
    // note-on / note-off: playing the keyboard needs the voice resampler (P-11), not built; name, copy-as and
    // collection stay in the window until the organisation (Stream B) takes them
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
            safe->startTimerHz (30);
        });
    });
}

void EditorHost::timerCallback()
{
    if (! model.playing())
    {
        stopTimer();
        playingClipId = 0;
        return;
    }
    window.transportView().setPosition (clock (model.positionSeconds()), "/ " + clock (playingSeconds));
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
            if (auto why = safe->model.writesBlocked()) { safe->failed ("Could not save", *why); then (false); return; }   // SV-R26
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
