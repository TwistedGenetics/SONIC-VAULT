#pragma once
// The sample editor window, variant A "Studio" (D-36, D-42): the authoritative reference is
// design/editor/variant-a-studio.png and @2x at 7bb705f. Built on the shared components (EditorGui.h)
// with variant A's own layout rules (its CSS grid: 298 px | 1fr | 404 px columns and a 156 px dock; the
// centre's 48 / 62 / 30 / flex / 176 / 46 px rows; the rack's 33 px stage rows and modules), so it
// resizes as the mockup's grid would: the centre column and the main waveform take the extra space.
// The two column dividers and the dock's top edge are dragged to resize the panels; the History,
// Recipe versions and Save as new variation sections and the Pitch, Time stretch and Effects modules
// collapse when their header is clicked.
//
// Real state, not pictures: a control whose engine feature is not built or is refused is unavailable
// (dimmed, it does nothing, the reason is its tooltip); `unavailable()` lists them. A recipe that asks for
// a refused stage (it can arrive by import) shows that request in the warning colours, and the controls
// that need a render (Render to store, Export, A · Processed, the WAV tile) are unavailable with the
// renderer's reasons.
//
// The window does not edit recipes itself: every action is reported as an Event for the host to apply
// (EditSession, audition, the library); state that belongs to the view (zoom, selection, collapsed
// sections, panel sizes) is kept here. Text that the host computes (positions, durations) is content.
// EditorBinding (EditorBinding.h) is that host for the engine: it applies the Events to an
// EditorController (sv_editor) and puts the engine's state back into the window.
#include "EditorGui.h"
#include <map>

namespace sv::editor::gui {

/** The frames around a slice start at sample level (.inset): one dot per frame, L in ink and R in sky,
    scaled to the peak of what is shown, the slice start as a line on the boundary before its frame. */
class SampleInset : public juce::Component
{
public:
    void setSource (std::shared_ptr<const render::SourcePcm> p) { pcm = std::move (p); repaint(); }
    /** Shows [frame - before, frame + after) with the marker at `frame` (the mockup: 28 before, 36 after). */
    void setMarker (std::int64_t frame, int before = 28, int after = 36) { marker = frame; pre = before; post = after; repaint(); }
    std::int64_t getMarker() const { return marker; }
    void paint (juce::Graphics&) override;
private:
    std::shared_ptr<const render::SourcePcm> pcm;
    std::int64_t marker = 0;
    int pre = 28, post = 36;
};

/** The overview strip (.ov): the whole file at one column per physical pixel (exact min and max of both
    channels, from PCM), the region outlined, the main view as a frame that is dragged to move it. */
class OverviewStrip : public juce::Component
{
public:
    /** The whole source, drawn from its waveform levels when it is longer than
        WaveformView::directFramesBudget frames (no pass over a long source per paint). */
    void setSource (std::shared_ptr<const render::SourcePcm> p, std::shared_ptr<const waveform::Levels> l = {})
    {
        pcm = std::move (p);
        levels = std::move (l);
        repaint();
    }
    std::int64_t lastPaintSamplesRead() const { return samplesRead; }
    void setState (std::optional<std::pair<std::int64_t, std::int64_t>> region, double viewFrom, double viewTo, std::optional<std::int64_t> playhead);
    void setCaption (std::string c) { caption = std::move (c); repaint(); }
    /** The view was dragged (or a click centred it there): its new first frame. */
    std::function<void (double from)> onViewMoved;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    double frameAtX (float x) const;
    std::shared_ptr<const render::SourcePcm> pcm;
    std::shared_ptr<const waveform::Levels> levels;
    std::int64_t samplesRead = 0;
    std::vector<waveform::Levels::Column> scratch;
    std::optional<std::pair<std::int64_t, std::int64_t>> region;
    std::optional<std::int64_t> playhead;
    double from = 0, to = 0, grabOffset = 0;
    std::string caption;
};

class EditorWindowA : public juce::Component, public juce::TooltipClient
{
public:
    struct StageRow
    {
        std::string number, name, value;
        juce::Colour colour;
        bool on = true;
        bool toggleable = true;          // Source and Channels (as recorded) are not switched here
        std::string unavailable;         // the reason when the stage cannot be switched on
    };
    struct EffectRow
    {
        std::string name, detail;
        juce::Colour colour;
        StageState state = StageState::on;
        std::string unavailable;         // not built or refused: dimmed, "Unavailable", no switching
    };
    struct Content
    {
        std::string sampleName, sourceFile, titleDetail = "(virtual sample)", lockText = "Source read-only \xc2\xb7 unchanged";
        std::string sourceFormat;                     // e.g. "16-bit" (the source file's word length; the PCM is float)
        /** Why this recipe does not render in this renderer (checkRenderable), empty when it renders. */
        std::vector<std::string> refusals;
        // left column
        std::vector<HistoryList::Step> history;
        int historyCurrent = 0;
        std::vector<VersionList::Version> versions;
        int openVersion = 0;
        std::string variationName, collection, recipeId, renderKey, dragFileName;
        std::vector<std::string> collections;
        // audio and marks (source frames)
        std::shared_ptr<const render::SourcePcm> pcm;
        std::shared_ptr<const waveform::Levels> levels;   // pcm's waveform levels (EditorDocument::prepare), if any
        std::int64_t regionStart = 0, regionEnd = 0;
        std::vector<std::int64_t> slices;            // slice starts; the first is the region start
        int slicesToMake = -1;                       // "Slices -> N virtual samples": slices without one yet (-1: every slice)
        int selectedSlice = -1, playingSlice = -1;
        std::optional<std::pair<std::int64_t, std::int64_t>> loop, fadeOut;
        std::string fadeOutLabel = "Fade out";
        std::optional<std::int64_t> playhead;
        double sourceBpm = 0;
        double viewFrom = 0, viewTo = 0;
        int sensitivity = 50;                         // 0..100
        // rack
        std::vector<StageRow> stagesBefore, stagesAfter;     // 1-4 and 7-10
        int semitones = 0;
        double cents = 0;
        int pitchMode = 0;                            // Repitch, Keep length, Keep formants
        bool pitchOn = true, timeOn = false;
        int timeMode = 5;                             // Transparent, Percussive, Tonal, Classic Akai, Repitch, Off
        double tempoFrom = 0, tempoTo = 0;
        bool transients = true;
        std::vector<EffectRow> effects;
        // dock
        int audition = 0;                             // A · Processed, B · Original
        std::string position, positionDetail;
        std::string midiDevice = "Keystation 49";
        int midiChannel = 1;
        std::vector<bool> midiActivity { true, true, true, false };
        int playingVelocity = 96;
        std::string rootSource = "set by you";
        KeyboardView::Layout keys;
        std::vector<int> keysOn;
    };
    /** Every action, for the host to apply. name: undo, redo, save, render, export, close, save-variation,
        history (a = step), version (a = index), region (a, b; every step of a drag), region-done (the drag
        ended), playhead (a), slice-select (a), slice-add (a), slice-remove (a = frame), slices-detected
        (a = count, b = method; the starts are content().slices), stage (text = number, a = on), pitch
        (a = semitones, text = cents), pitch-mode (a), time-mode (a), effect (b = index, text = name,
        a = on), effect-move (a -> b),
        slices-to-virtual (a = N), effect-add (text), audition (a), play (a), stop, loop (a), follow (a), note-on (a = note, b = velocity
        x 127), note-off (a), keys-mode (a), note-names (a), view-tab (a), lanes (a), snap (a), copy-as (a),
        collection (text), name (text). */
    struct Event { std::string name; std::int64_t a = 0, b = 0; std::string text; };
    std::function<void (const Event&)> onEvent;
    std::function<std::optional<juce::File>()> fileToDrag;
    /** The tile's drag (WavTile::internalDrag): the host drags its virtual sample to the app's sidebar. */
    std::function<bool (juce::Component& tile)> tileDrag;

    /** The smallest size the layout is designed for (the host's window limits): the slicer keeps 620 px. */
    static constexpr int minimumWidth = 1360, minimumHeight = 860;

    EditorWindowA();
    void setContent (Content c);
    const Content& content() const { return model; }
    /** The app is connected (Save, Render to store, Export, Close, Save as new variation and the version list
        need it); without it those controls are unavailable with that reason. */
    void setHostConnected (bool connected);
    /** A host feature that is not available here although the app is connected, with the reason the
        control then shows: "render" (Render to store), "export" (Export...), "tile" (the WAV drag tile).
        An empty reason makes it available again. The renderer's refusals take precedence. */
    void setHostUnavailable (const std::string& control, std::string reason);
    /** Inside an app window whose title bar is the system's (macOS), the window draws no title bar of its
        own: the mockup's title bar is the system's; everything else moves up by its height (36 px). The
        gallery and the comparisons keep it (default). */
    void setDrawsTitleBar (bool draws);
    bool drawsTitleBar() const { return drawTitleBar; }
    /** "Sample Editor — <name> <detail>", the title bar's text (for the system title bar). */
    std::string windowTitle() const;
    static constexpr int titleBarHeight = 36;

    /** The reasons the window gives, by key: stretch, akai, time-repitch, shift, vintage, compressor, dc,
        spectrogram, slices-to-virtual, host. Hosts use them for the rows they pass in. */
    static const std::string& reason (const std::string& key);

    /** Every control shown that cannot work now, with its reason (for the report and the tests). */
    std::vector<std::pair<std::string, std::string>> unavailable() const;

    WaveformView& waveform() { return wave; }
    OverviewStrip& overviewStrip() { return overview; }
    SampleInset& sampleView() { return inset; }
    KeyboardView& keyboardView() { return keyboard; }
    Transport& transportView() { return transport; }
    UiButton* button (const std::string& text);
    SegmentedControl* segmented (const std::string& firstOption);
    Toggle* toggle (const std::string& label);

    /** Sections and modules that collapse: History, Recipe versions, Save as new variation, Pitch, Time stretch, Effects. */
    bool isCollapsed (const std::string& section) const;
    void setCollapsed (const std::string& section, bool collapsed);
    /** Panel sizes (dragged at the dividers): left column, right column, dock height; clamped. */
    void setPanelSizes (int left, int rack, int dock);
    std::array<int, 3> panelSizes() const { return { leftW, rackW, dockH }; }

    /** Window hit areas painted by the window itself (for tests): cells, stage rows, modes, effects, pv boxes. */
    juce::Rectangle<float> cellBounds (int slice) const;
    juce::Rectangle<float> stageBounds (const std::string& number) const;
    juce::Rectangle<float> modeBounds (int mode) const;
    juce::Rectangle<float> effectBounds (int index) const;
    juce::Rectangle<float> pitchBoxBounds (int which) const;   // 0 semitones, 1 cents
    juce::Rectangle<float> headerBounds (const std::string& section) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusLost (FocusChangeType) override;
    juce::String getTooltip() override;

    // ---- P-11: keyboard playback. The on-screen keys, the computer keyboard (A W S E D F T G Y H U J K O L P ;
    //      from the root's octave, Z and X for the octave) and the host's MIDI all come here: the window shows the
    //      note and reports note-on (a = note, b = velocity 1..127) and note-off (a = note) to its host.
    void playNote (int note, int velocity);
    void releaseNote (int note);
    /** Keys play Slices (true) or Sample (false). */
    bool keysPlaySlices() const { return keysPlay.getSelected() == 1; }
    /** As a click on "Keys play Sample | Slices" does (tests). */
    void setKeysPlaySlices (bool slices) { keysPlay.setSelected (slices ? 1 : 0, true); }
    /** The computer keyboard's lowest note (the A key): the root's C until Z or X moves it. */
    int qwertyBase() const;
    // ---- S-6: the Spectrogram tab (Waveform | Spectrogram) shows tg.spectrum/2 lanes in the waveform's place,
    //      with its view, marks and mouse; the side follows A · Processed / B · Original, the lanes the lane
    //      control (Stereo: L and R, Mid, L, R).
    /** The processed render for the A side, made by the host on a worker: its audio, the recipe it was rendered
        from (content().recipeId; a render of another recipe is not shown) and how it maps onto the source
        timeline (the region, the repitch ratio, reversed or not). */
    void setProcessedAudio (std::shared_ptr<const render::SourcePcm> pcm, std::string recipeId, std::int64_t regionStart, std::int64_t regionEnd,
                            double ratio, bool reversed);
    /** Asked when the Spectrogram tab shows A · Processed and there is no render of the current recipe. */
    std::function<void()> onProcessedAudioWanted;
    /** The spectrogram lanes' jobs (WaveformView::runSpectrogramJob and postToMessageThread). */
    void setSpectrogramJobs (std::function<void (std::function<void()>)> run, std::function<void (std::function<void()>)> post);
    bool showsSpectrogram() const { return viewTabs.getSelected() == 1; }
    /** The MIDI line alone (device, channel: 0 = every channel, the activity dots), as the host polls it. */
    void setMidiInput (std::string device, int channel, std::vector<bool> activity);
    /** Whether a key is still held (the computer keyboard's note-off); tests replace it. */
    std::function<bool (int keyCode)> keyIsDown = [] (int keyCode) { return juce::KeyPress::isKeyCurrentlyDown (keyCode); };

private:
    struct Geometry
    {
        juce::Rectangle<float> titleBar, toolbar, left, centre, rack, dockTransport, dockKeys;
        juce::Rectangle<float> history, versionsHeader, newVariation, whead, overview, ruler, main, strip, zbar;
        float cx = 0, cw = 0;          // the centre's content column
        float insetW = 318, sx = 0, sw = 0;   // the strip: sample view (0 when hidden), slicer x and width
        float rx = 0, rw = 0;          // the rack's content column
    };
    struct RackItem { enum Kind { stage, pitch, time, effects } kind; int index; juce::Rectangle<float> bounds; };
    Geometry geometry() const;
    float listHeight (const Geometry&) const;
    std::vector<RackItem> rackLayout (const Geometry&) const;
    void layoutChildren();
    void refresh();                    // content -> child components and derived text
    void updateSpectrogramSide();      // S-6: the side (A or B) and the lanes the spectrogram shows
    void emit (Event e) const { if (onEvent) onEvent (e); }
    void paintTitleAndToolbar (juce::Graphics&, const Geometry&);
    void paintLeft (juce::Graphics&, const Geometry&);
    void paintCentre (juce::Graphics&, const Geometry&);
    void paintRack (juce::Graphics&, const Geometry&);
    void paintDock (juce::Graphics&, const Geometry&);
    void selectSlice (int i);
    void setRegion (std::int64_t a, std::int64_t b);
    void detectSlices();
    void applyAvailability();
    std::string renderRefusal() const;
    std::string regionBars (std::int64_t a, std::int64_t b) const;
    std::int64_t snapToZero (std::int64_t f) const;
    std::string reasonAt (juce::Point<float>) const;
    enum class Divider { none, left, rack, dock };
    Divider dividerAt (juce::Point<float>) const;

    Content model;
    bool hostConnected = false, drawTitleBar = true;
    std::map<std::string, std::string> hostReasons;
    std::vector<std::string> collapsed;
    int leftW = 298, rackW = 404, dockH = 156;
    Divider dragging = Divider::none;
    int dragStartSize = 0;
    int pitchDrag = -1, effectDrag = -1;
    double pitchDragStart = 0;
    float zoomTextX = 0, zoomInfoX = 0, rackScroll = 0;
    bool showLengthsNote = true, showKeysLabel = true;
    // clipping containers (they take no clicks themselves): the History card's lists, the rack's components
    juce::Component leftClip, rackClip;
    juce::Viewport historyView;

    // toolbar
    UiButton undo { "\xe2\x86\xb6 Undo", UiButton::Style::normal, "\xe2\x8c\x98Z" }, redo { "\xe2\x86\xb7 Redo", UiButton::Style::normal, "\xe2\x87\xa7\xe2\x8c\x98Z" };
    UiButton save { "Save", UiButton::Style::primary, "\xe2\x8c\x98S" }, render { "Render to store", UiButton::Style::normal, "\xe2\x8c\x98R" };
    UiButton exportButton { "Export\xe2\x80\xa6" }, close { "\xe2\x9c\x95 Close", UiButton::Style::ghost };
    // left
    HistoryList history;
    VersionList versions;
    juce::TextEditor nameField;
    SegmentedControl copyAs { { "Independent", "Linked" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    UiButton saveVariation { "Save as new variation", UiButton::Style::primary };
    WavTile tile { "", "Drop on a sidebar collection" };
    // centre
    SegmentedControl viewTabs { { "Waveform", "Spectrogram" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    SegmentedControl lanes { { "Stereo", "Mid", "L", "R" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    Toggle snap { "Snap to zero crossings", true };
    OverviewStrip overview;
    WaveformView wave;
    SampleInset inset;
    SegmentedControl sliceMethod { { "Transients", "Beat grid", "Equal" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    SliderBar sensitivity;
    UiButton playSlice { "\xe2\x96\xb6 Play slice", UiButton::Style::small }, addSlice { "+ Add at cursor", UiButton::Style::small };
    UiButton removeSlice { "\xe2\x88\x92 Remove", UiButton::Style::small }, slicesToVirtual { "Slices \xe2\x86\x92 virtual samples\xe2\x80\xa6", UiButton::Style::smallAccent };
    UiButton scrollBack { "\xe2\x80\xb9", UiButton::Style::small }, scrollFwd { "\xe2\x80\xba", UiButton::Style::small }, zoomOut { "\xe2\x88\x92", UiButton::Style::small };
    UiButton zoomFit { "Fit", UiButton::Style::small }, zoomIn { "+", UiButton::Style::small }, zoomSelection { "Selection", UiButton::Style::small }, zoomSamples { "1 : 1 samples", UiButton::Style::small };
    // rack
    ModuleHeader pitchHead { "5a", "Pitch", Theme::colours().gold }, timeHead { "5b", "Time stretch", Theme::colours().amber };
    ModuleHeader effectsHead { "6", "Effects", Theme::colours().waveTile };
    SegmentedControl pitchMode { { "Repitch", "Keep length", "Keep formants" }, 0, Theme::colours().gold, SegmentedControl::Size::small };
    Toggle transients { "Transients", true };
    // dock
    SegmentedControl ab { { "A \xc2\xb7 Processed", "B \xc2\xb7 Original" }, 0 };
    Transport transport;
    SegmentedControl keysPlay { { "Sample", "Slices" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    SegmentedControl noteNames { { "C3 = 60", "C4 = 60" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    MidiInputLine midi;
    KeyboardView keyboard;
    std::map<int, int> qwertyHeld;                      // computer-keyboard key code -> the note it plays
    std::map<int, int> heldVelocity;                    // held note -> its velocity (the information line)
    // S-6: the processed render for the spectrogram's A side, and the lanes shown
    std::shared_ptr<const render::SourcePcm> processedPcm;
    std::string processedRecipe;
    std::int64_t processedRegionStart = 0, processedRegionEnd = 0;
    double processedRatio = 1;
    bool processedReversed = false;
    std::vector<int> spectroLaneChannels;
    int qwertyOctave = 0;                               // Z and X: octaves from the root's C
    std::shared_ptr<const render::SourcePcm> lanePcm;   // Mid (amplitude-preserving (L + R) / 2), L or R alone
    std::shared_ptr<const waveform::Levels> laneLevels; // the lane's levels: the source's for L and R, built for Mid
    int laneLevelChannel = 0;
    void showLanes (int selected);                      // Stereo (0), Mid, L, R
};

} // namespace sv::editor::gui
