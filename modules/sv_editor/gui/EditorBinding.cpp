#include "EditorBinding.h"

namespace sv::editor::gui {

namespace {

juce::Colour stageColour (const std::string& n)
{
    const auto& C = Theme::colours();
    if (n == "7") return C.amber;
    if (n == "8") return C.coral;
    if (n == "9" || n == "10") return C.waveTile;
    return C.sel;
}

juce::Colour effectColour (const EffectView& e)
{
    const auto& C = Theme::colours();
    if (e.type == "eq" || e.type == "filter") return C.violet;
    if (e.type == "transient_shaper") return C.amber;
    if (e.type == "stereo_width" || e.type == "compressor") return C.sky;
    if (e.type == "vintage_sampler" || e.type == "saturation") return C.coral;
    return C.waveTile;
}

std::string effectReason (const EffectView& e)
{
    if (e.unavailable.empty()) return {};
    if (e.type == "vintage_sampler") return EditorWindowA::reason ("vintage");
    if (e.type == "compressor") return EditorWindowA::reason ("compressor");
    return e.unavailable;
}

} // namespace

void applyView (const EditorView& v, EditorWindowA::Content& c)
{
    c.refusals = v.refusals;
    c.history.clear();
    for (const auto& [title, detail] : v.history) c.history.push_back ({ title, detail });
    c.historyCurrent = v.historyCurrent;
    c.recipeId = v.recipeId;
    c.renderKey = v.renderKey;
    c.regionStart = v.regionStart;
    c.regionEnd = v.regionEnd;
    c.slices = v.slices;
    if (v.sourceBpm > 0) c.sourceBpm = v.sourceBpm;   // the ruler and the beat grid (a window without one keeps its own)
    if (c.selectedSlice >= (int) c.slices.size()) c.selectedSlice = (int) c.slices.size() - 1;
    if (c.selectedSlice < 0 && ! c.slices.empty()) c.selectedSlice = 0;   // a slice is always selected (the mockup's)
    if (c.playingSlice >= (int) c.slices.size()) c.playingSlice = -1;
    c.loop = v.loop;
    c.fadeIn = v.fadeIn;
    c.fadeOut = v.fadeOut;
    c.fadeOutLabel = v.fadeOutLabel;
    // PB: the values the parameter bodies set
    c.fadeInValue = { v.fadeInValue.frames, v.fadeInValue.curve, v.fadeInValue.shape };
    c.fadeOutValue = { v.fadeOutValue.frames, v.fadeOutValue.curve, v.fadeOutValue.shape };
    c.gainDb = v.gainDb;
    c.outputFrames = v.outputFrames;
    auto rows = [] (const std::vector<StageView>& in)
    {
        std::vector<EditorWindowA::StageRow> out;
        for (const auto& s : in)
        {
            std::string why = s.unavailable;
            if (! why.empty() && s.number == "3") why = EditorWindowA::reason ("dc");
            out.push_back ({ s.number, s.name, s.value, stageColour (s.number), s.on, s.toggleable, why });
        }
        return out;
    };
    c.stagesBefore = rows (v.stagesBefore);
    c.stagesAfter = rows (v.stagesAfter);
    c.semitones = (int) v.semitones;
    c.cents = v.cents;
    c.pitchOn = v.pitchOn;
    c.pitchMode = v.pitchMode;
    c.timeOn = v.timeOn;
    c.timeMode = v.timeMode;
    c.tempoFrom = v.tempoFrom;
    c.tempoTo = v.tempoTo;
    c.timeRefused = ! v.timeUnavailable.empty();
    c.timeRatio = v.timeRatio;
    c.akaiMode = v.akaiMode;
    c.akaiCycle = v.akaiCycle;
    c.secondsBefore = v.secondsBefore;
    c.secondsAfter = v.secondsAfter;
    c.transients = v.transients;
    c.effects.clear();
    for (const auto& e : v.effects)
    {
        EditorWindowA::EffectRow row { e.name, e.detail, effectColour (e), e.bypassed ? StageState::bypassed : StageState::on, effectReason (e) };
        row.editable = e.editable;
        row.withoutControls = e.withoutControls;
        row.bands = e.bands;
        row.width = e.width;
        if (e.vintage) row.vintage = EditorWindowA::EffectRow::Vintage { e.vintage->machine, e.vintage->drive, e.vintage->mix };
        if (e.filter) row.filter = EditorWindowA::EffectRow::Filter { e.filter->shape, e.filter->cutoff, e.filter->resonance, e.filter->slope };
        if (e.shaper) row.shaper = EditorWindowA::EffectRow::Shaper { e.shaper->attack, e.shaper->sustain, e.shaper->speed };
        c.effects.push_back (std::move (row));
    }
}

EditorBinding::EditorBinding (EditorWindowA& w, EditorController& c) : window (w), controller (c)
{
    window.onEvent = [this] (const EditorWindowA::Event& e) { handle (e); };
    refresh();
}

EditorBinding::~EditorBinding() { window.onEvent = nullptr; }

void EditorBinding::refresh()
{
    auto content = window.content();
    content.pcm = controller.pcm();
    applyView (controller.view(), content);
    window.setContent (std::move (content));
}

void EditorBinding::handle (const EditorWindowA::Event& e)
{
    if (e.name == "value-drag")   // D-59: one undo step for the drag of a rack box
    {
        valueDrag = e.a != 0 ? 1 : 0;
        if (onHostEvent) onHostEvent (e);
        return;
    }
    Command cmd { e.name, e.a, e.b, e.text, {}, false };
    if (valueDrag != 0)
    {
        cmd.continues = valueDrag == 2;
        valueDrag = 2;
    }
    if (e.name == "region")
    {
        cmd.continues = regionDragging;
        regionDragging = true;
    }
    else if (e.name == "region-done") regionDragging = false;
    else if (e.name == "slice-move")   // SV-BETA-004: one undo step for the drag of a marker
    {
        cmd.continues = sliceDragging;
        sliceDragging = true;
    }
    else if (e.name == "slice-move-done") sliceDragging = false;
    if (e.name == "slices-detected")
    {
        cmd.frames = window.content().slices;
        cmd.continues = previousEvent == "slices-detected" && previousMethod == e.b && e.b == 0;   // the sensitivity slider; each equal count is a step of its own
        previousMethod = e.b;
    }
    if (e.name != "region-done" && e.name != "slice-move-done") previousEvent = e.name;

    if (const auto warning = controller.warningBefore (cmd); ! warning.empty())
    {
        refresh();       // the window has shown the switch as off: nothing is, until the person has said so
        // the yes is to what was asked: the same edit in the same state, and the same thing still to be warned of (Redo's next step can be another by then)
        if (askFirst) askFirst (e.text.empty() ? controller.stageWarnedOf (cmd) : e.text, warning, [this, cmd, warning, event = e, asked = controller.session().recipeHash()] (bool yes)
        {
            if (! yes || controller.session().recipeHash() != asked || controller.warningBefore (cmd) != warning) return;
            controller.confirmed (cmd);
            apply (cmd, event);
        });
        return;
    }
    apply (cmd, e);
}

void EditorBinding::apply (const Command& cmd, const EditorWindowA::Event& e)
{
    last = controller.apply (cmd);
    switch (last.kind)
    {
        case Applied::Kind::recipe:
            refresh();
            if (onRecipeChanged) onRecipeChanged();
            break;
        case Applied::Kind::refused:
            refresh();   // the window shows the engine's state again
            if (onRefused) onRefused (last.errors);
            break;
        case Applied::Kind::host:
            if (onHostEvent) onHostEvent (e);
            break;
        case Applied::Kind::view:
        case Applied::Kind::unknown:
            break;
    }
}

} // namespace sv::editor::gui
