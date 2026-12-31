// The Break view in the editor's window (D-74, approved drawings D-75): opened beside Edit, over the same document, session, Undo and sound.
#include "BreakOutSheet.h"
#include "BreakPanel.h"
#include "EditorHost.h"
#include "sv/core/Log.h"
#include "sv/library/Library.h"
#include "sv/virtual/CollectionStore.h"

namespace sv::gui {

struct EditorHost::BreakParts
{
    BreakParts (editor::EditSession& s, std::string name, breaks::ProjectTempos projects) : view (s, std::move (name), std::move (projects)) {}
    breaks::BreakView view;                                     // kept while the Edit view is shown: it knows the number of bars
    std::unique_ptr<BreakPanel> panel;
};

void EditorHost::connectBreakOut (ExportHost& e)
{
    breakExports = &e;
    window.setBreakView ([this] { showBreak(); });
}

bool EditorHost::breakShown() const { return breakParts && breakParts->panel; }
BreakPanel* EditorHost::breakPanel() const { return breakShown() ? breakParts->panel.get() : nullptr; }

void EditorHost::showBreak()
{
    if (breakShown() || breakExports == nullptr) return;
    stopPlaying();                                              // the Edit view's sound has its Stop there
    window.placePicker().dismiss();
    auto& session = doc->controller().session();
    if (! breakParts)
    {
        breaks::ProjectTempos projects;
        std::vector<contracts::ItemRef> items { { contracts::ItemRef::Kind::sample, sampleId() } };
        if (doc->virtualSample()) items.push_back ({ contracts::ItemRef::Kind::virtualSample, doc->virtualSample()->id });
        const auto store = virt::makeDatabaseStore (model.database(), model.vocabulary());
        if (auto found = breaks::projectTemposOf (*store, items)) projects = std::move (*found);
        else log::warning ("the Break view could not read the song projects: " + found.error().message);
        breakParts = std::make_shared<BreakParts> (session, doc->name(), std::move (projects));
    }
    breakParts->view.setName (doc->name());
    auto panel = std::make_unique<BreakPanel> (breakParts->view, session, doc->pcm(), doc->levels());
    panel->onShowEdit = [safe = juce::Component::SafePointer<EditorHost> (this)] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->hideBreak(); }); };
    panel->onClose = [safe = juce::Component::SafePointer<EditorHost> (this)] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeButtonPressed(); }); };
    panel->onPlay = [this] { spaceHeld = false; togglePlay(); };
    panel->playing = [this] { return transportPlaying() || renderPending; };
    panel->onEdited = [this] { binding->refresh(); if (binding->onRecipeChanged) binding->onRecipeChanged(); };
    panel->makeSheet = [this] (std::string& why) -> std::unique_ptr<BreakOutSheet>
    {
        auto& s = doc->controller().session();
        const auto& v = breakParts->view;
        breaks::BreakOutRequest q;
        q.sampleId = sampleId();
        q.breakName = v.name();
        q.tempo = *v.tempo();
        q.slices = s.sliceRecipes();
        const auto sound = breaks::breakOutSound (model.database(), q.sampleId, q.slices);
        if (! sound) { why = sound.error().message; return nullptr; }
        breaks::BreakOutQuestion::Facts f { v.name(), q.tempo, q.slices.size(), q.baseNote, v.timingText(), sound->sampleRate, sound->bitDepth, sound->channels, sound->isFloat, sound->plain, v.soundNote() };
        std::vector<std::filesystem::path> roots;
        for (const auto& l : library::listLibraries (model.database(), false)) roots.push_back (l.root);
        return std::make_unique<BreakOutSheet> (*breakExports, std::move (f), std::move (q), std::move (roots));
    };
    breakParts->panel = std::move (panel);
    window.setCover (breakParts->panel.get());
    breakParts->panel->focusFirst();
}

void EditorHost::sayInBreak (const std::string& what) { if (auto* p = breakPanel()) p->say (what); }

void EditorHost::hideBreak()
{
    if (! breakShown()) return;
    if (playingSlice == originalPart || gate.holding()) stopPlaying();      // also a very loud one that waits for an answer
    window.setCover (nullptr);
    breakParts->panel.reset();
    window.grabKeyboardFocus();
}

} // namespace sv::gui
