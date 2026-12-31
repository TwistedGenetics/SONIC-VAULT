#pragma once
// The sample editor window, variant A "Studio" (D-36, D-42): the authoritative reference is
// design/editor/variant-a-studio.png and @2x at 7bb705f. Built on the shared components (EditorGui.h)
// with variant A's own layout rules (its CSS grid: 298 px | 1fr | 404 px columns and a 156 px dock; the
// centre's 48 / 62 / 30 / flex / 176 / 46 px rows; the rack's 33 px stage rows and modules), so it
// resizes as the mockup's grid would: the centre column and the main waveform take the extra space.
// The two column dividers and the dock's top edge are dragged to resize the panels; the History,
// Recipe versions and Save & Add sections and the Pitch, Time stretch and Effects modules collapse when
// their header is clicked. Save & Add (D-61, SaveAndAddSection.h) took the place of "Save as new variation".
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
#include "LoudnessView.h"
#include "SaveAndAddSection.h"
#include "sv/dsp/SideLevel.h"
#include <atomic>
#include <map>
#include <optional>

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

/** PB: the body that opens under the Fades or Gain row, or under an equaliser or a stereo width in the
    Effects module, and sets their values. Drawn in the rack's module language: .big value boxes (well, 1 px
    line, radius 7; label 14 px semibold, value 21 px bold, as Pitch's Semitones and Cents), .val boxes (16 px
    semibold), the five tg.fade/1 curves as icons (editor-3a-v1's curve chooser, each icon drawn from its
    curve), buttons in the .addfx style. A value box is dragged up or down (its value is set once, on release:
    one undo step) or clicked to type a value (Enter sets it, Escape cancels). The window builds the cells
    from its content; a cell's commit or click reports the window's Event. */
class ParameterBody : public juce::Component, public juce::TooltipClient
{
public:
    struct Cell
    {
        enum class Type { big, value, icon, button, add, label, badge, note, menu, segment, hint } type = Type::value;
        std::string id, label, text;           // big: label above the value; label, badge and note (its lines apart by \n): the text drawn. menu: a button with an arrow at its right. segment: one choice of a
                                               // row in one well (first and last give it its ends). hint: lines of 15 px, **bold** parts, no click
        std::string unavailable;               // non-empty: dimmed, does nothing, the reason is its tooltip
        std::string tooltip;
        juce::Rectangle<float> bounds;         // in the body
        bool first = false, last = false;      // segment
        bool selected = false;                 // icon: the curve chosen; segment: the choice
        int curve = -1;                        // icon: 0 linear, 1 equal power, 2 S-curve, 3 exponential, 4 logarithmic
        bool falling = false;                  // icon: drawn as a fade-out
        double shape = 0;                      // icon: the tension it is drawn with
        double value = 0;                      // big and value: the number shown
        std::function<double (double from, float dy)> drag;               // the value while dragged dy px (down is positive)
        std::function<std::string (double)> format;                      // its text
        std::function<std::optional<double> (const std::string&)> parse; // typed text, nullopt when it is not one
        std::string what;                                                 // "a length", "a gain in dB": for the refusal
        std::function<void (double)> commit;   // the value set
        std::function<void()> click;           // icon, button, add
    };
    static constexpr float bigValueSides = 14;     // a big box's value has the box's width less this
    ParameterBody();
    void setCells (std::vector<Cell> cells, juce::Colour bar, bool stageStyle);
    const std::vector<Cell>& cells() const { return items; }
    const Cell* cell (const std::string& id) const;
    /** As clicking a value box, typing `text` and pressing Enter; false when there is no such box or it is unavailable. */
    bool typeInto (const std::string& id, const std::string& text);
    /** As a click on an icon or a button; false when there is none or it is unavailable. */
    bool press (const std::string& id);
    /** The box being typed into ("" when none). */
    std::string typing() const;
    /** Typed text that is not a value of its box: why, for the window to show. */
    std::function<void (const std::string&)> onRefused;
    /** A box is being dragged (true, before its first value is set) or was let go (false). Every value of the drag is set as
        it is reached, so that a sound playing follows; the drag as a whole is one undo step (D-59). */
    std::function<void (bool)> onDragging;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    /** By keys (D-74): Tab goes through the boxes and buttons, the arrows set a box (Shift: ten times as far), Return types into it or presses a button.
        Letters go on to the window: they are notes. */
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override { repaint(); }
    /** The box or button the keys act on; empty: none. */
    std::string keysOn() const { return hasKeyboardFocus (false) && keyCell >= 0 && keyCell < (int) items.size() ? items[(std::size_t) keyCell].id : std::string(); }
    std::string keyCellForTests() const { return keyCell >= 0 && keyCell < (int) items.size() ? items[(std::size_t) keyCell].id : std::string(); }
private:
    bool takesKeys (int i) const;
    int keyCell = -1;
    int cellAt (juce::Point<float>) const;
    void beginTyping (int i);
    void finishTyping (bool set);
    std::vector<Cell> items;
    juce::Colour barColour;
    bool stage = true;
    int dragging = -1, editing = -1;
    double dragFrom = 0;
    bool dragged = false;
    juce::TextEditor editor;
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
        std::string withoutControls;     // rendered as it was saved, nothing to set here: the tooltip says it, and it cannot be switched on
        // PB: an equaliser or a stereo width the renderer implements opens a body that sets its values
        bool editable = false;
        std::vector<recipe::EqBand> bands;
        std::optional<double> width;
        struct Vintage { std::string machine; double drive = 0, mix = 1; };   // a vintage sampler: the schema's machine name
        std::optional<Vintage> vintage;
        struct Filter { std::string shape; double cutoff = 1000, resonance = 0; int slope = 12; };        // the recipe's shape name
        std::optional<Filter> filter;
        struct Shaper { double attack = 0, sustain = 0, speed = 0.5; };
        std::optional<Shaper> shaper;
    };
    /** A fade's values (stage 8): output frames, the curve by its schema name, the tension when set. */
    struct FadeSetting
    {
        std::int64_t frames = 0;
        std::string curve = "linear";
        std::optional<double> shape;
    };
    struct Content
    {
        std::string sampleName, sourceFile, titleDetail = "(virtual sample)", lockText = "Source read-only \xc2\xb7 unchanged", lockTooltip;
        std::string sourceFormat;                     // e.g. "16-bit" (the source file's word length; the PCM is float)
        /** Why this recipe does not render in this renderer (checkRenderable), empty when it renders. */
        std::vector<std::string> refusals;
        // left column
        std::vector<HistoryList::Step> history;
        int historyCurrent = 0;
        std::vector<VersionList::Version> versions;
        int openVersion = 0;
        std::string recipeId, renderKey, dragFileName;
        bool newEdit = false;                         // an original opened: "New edit of", not a saved virtual sample
        /** The edited versions of the original that is open (D-59, SV-ENG-007): offered by name above the waveform. Empty: no line. */
        struct Variation { std::int64_t id = 0; std::string name; };
        std::vector<Variation> variations;
        // audio and marks (source frames)
        std::shared_ptr<const render::SourcePcm> pcm;
        std::shared_ptr<const waveform::Levels> levels;   // pcm's waveform levels (EditorDocument::prepare), if any
        std::int64_t regionStart = 0, regionEnd = 0;
        std::vector<std::int64_t> slices;            // slice starts; the first is the region start
        int slicesToMake = -1;                       // "Slices -> N virtual samples": slices without one yet (-1: every slice)
        int selectedSlice = -1, playingSlice = -1;
        std::optional<std::pair<std::int64_t, std::int64_t>> loop, fadeOut, fadeIn;
        std::string fadeOutLabel = "Fade out";
        // PB: the values the parameter bodies set
        FadeSetting fadeInValue, fadeOutValue;
        double gainDb = 0;
        std::int64_t outputFrames = 0;               // the rendered length: the longest a fade may be (0: not known)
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
        double tempoFrom = 0, tempoTo = 0;            // 0: not known
        bool timeRefused = false;                     // the stretch the recipe asks for does not render
        double timeRatio = 1;                         // Classic Akai: length after over length before
        int akaiMode = 0;                             // Classic, Revised, Hard
        std::int64_t akaiCycle = 1000;                // samples at 44.1 kHz
        double secondsBefore = 0, secondsAfter = 0;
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
    /** Every action, for the host to apply. name: undo, redo, save, save-as, render, export, close,
        value-drag (a = 1: a rack box is being dragged, each value follows as that box's own event; 0: let go),
        history (a = step), version (a = index), region (a, b; every step of a drag), region-done (the drag
        ended), playhead (a), slice-select (a), slice-add (a), slice-remove (a = frame), slice-move (a = the frame it
        had when the drag began, b = its new frame; every step of a drag), slice-move-done, slices-detected
        (a = count (Equal: the count asked for), b = method; the starts are content().slices), stage (text = number, a = on), pitch
        (a = semitones, text = cents), pitch-mode (a), time-mode (a), time-set (text = "<mode, from, to, ratio or cycle> <number>"), effect (b = index, text = name,
        a = on), effect-move (a -> b),
        slices-to-virtual (a = N), effect-add (text), fade-in and fade-out (a = output frames, text = "<curve>" or
        "<curve> <tension>", empty: the curve as it is), gain (text = dB), eq-band (b = effect, a = band; the band
        count adds one; text = "<kind> <freq_hz> <gain_db> <q>"), eq-band-remove (b, a), width (b = effect, text =
        0..2; numbers as recipe JSON writes them), vintage (b = effect, text = "<machine> <drive> <mix>"),
        filter (b, text = "<shape> <cutoff> <resonance> <slope>"), transient (b, text = "<attack> <sustain> <speed>"), audition (a), play (a), stop, loop (a), follow (a), note-on (a = note, b = velocity
        x 127), note-off (a), keys-mode (a), note-names (a), view-tab (a), lanes (a), snap (a). The Save & Add section
        reports through saveAndAdd() instead. */
    struct Event { std::string name; std::int64_t a = 0, b = 0; std::string text; };
    std::function<void (const Event&)> onEvent;
    std::function<std::optional<juce::File>()> fileToDrag;
    /** The tile's drag (WavTile::internalDrag): the host drags its virtual sample to the app's sidebar. */
    std::function<bool (juce::Component& tile)> tileDrag;
    std::function<void()> onTilePointerOver;
    WavTile& wavTile() { return tile; }

    /** The smallest size the layout is designed for (the host's window limits): the slicer keeps 620 px. */
    static constexpr int minimumWidth = 1360, minimumHeight = 860;
    /** The smallest size inside the main window (D-61), without a title bar: every control is there, none cut or on another, with the
        side columns at their narrowest. Measured by the gallery (sv_editor_gui_gallery, "docked"), which fails one step below it. */
    static constexpr int dockedMinimumWidth = 1220, dockedMinimumHeight = 748;
    /** D-77 (Review 14, ruling 1): on a display whose free part does not show dockedMinimumHeight below the window's title bar, everything is laid out in the part
        that can be seen, down to this height, and the mouse reaches all of it. Toolbar and dock are then lower, the overview gives way to the waveform, and, with a
        line above it, goes. Wherever 748 can be seen nothing differs. */
    static constexpr int seenMinimumHeight = 640;
    /** The height of the display that windows can use, in the app's units; 0: not known. Self-tests that pretend a display say theirs. */
    static std::function<int()> displayHeight;
    int layoutHeight() const;
    int seenForTests = 0;                                        // a window without a display (the gallery): what of its height could be seen
    bool laidOutLow() const { return layoutHeight() - (drawTitleBar ? 36 : 0) < dockedMinimumHeight; }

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
    /** The Save & Add section; the host sets its state and takes its callbacks. */
    SaveAndAddSection& saveAndAdd() { return addSection; }
    /** The list of places, over the window beside the section's field. */
    DestinationPicker& placePicker() { return picker; }
    void openPlacePicker();
    /** One of the edited versions named above the waveform was clicked. */
    std::function<void (std::int64_t virtualId)> onOpenVariation;
    juce::Rectangle<float> variationBounds (int i) const;      // its name in the line; empty when it is behind "more"
    /** The toolbar's button that moves the editor between the main window and one of its own: its words, or nothing for no button. */
    void setPlacementButton (std::string text, std::string tooltip);
    std::function<void()> onPlacement;
    /** D-74 (approved D-75): "Edit | Break" in the toolbar, in a host that has a Break view. A press on Break, or Command B, calls it; without it
        there is no such control and nothing here is different. */
    std::function<void()> onBreakView;
    void setBreakView (std::function<void()> f);
    SegmentedControl& viewSwitch() { return editOrBreak; }
    /** Another view over the whole window, kept at its size; the Edit view stays as it is below and draws and plays nothing. Null: none. */
    void setCover (juce::Component* over);
    /** D-62, approved design 4: the line about the original file, with its three buttons and the way to what is kept where. Set all, or none
        for no line (a window without the app's library). */
    struct SourceActions { std::function<void()> open, locate, reveal, storage; };
    void setSourceActions (SourceActions);
    /** The chip beside the name, and its tooltip: what has been checked about the original file, and nothing that has not. */
    void setSourceState (std::string text, std::string tooltip);
    juce::Rectangle<float> sourceChipBounds() const { return chipBounds; }
    // ---- D-63 (owner decision R06-07, Review 06 finding 2): why the width may do little here
    /** What the notice under the Width box says, a sentence or two for each reason; empty: nothing to say, or not measured yet. The side of the region is
        measured on the source by the spectrogram's workers (setSpectrogramJobs), and only while the recipe has a stereo width. */
    std::vector<std::string> widthNotice() const;
    /** The channels of the sound output: 1 is said at the width; 0 (none open, or not told) is not. */
    void setOutputChannels (int n);
    /** What was measured last, for the tests; nothing while there is no width. */
    const std::optional<dsp::SideLevel>& sideLevel() const { return side; }
    bool sideMeasured() const { return side.has_value() && sideOf == sideKey(); }
    /** "Sample Editor — <name> <detail>", the title bar's text (for the system title bar). */
    std::string windowTitle() const;
    static constexpr int titleBarHeight = 36;
    /** The lower panel: 156 px and the 36 px of the two lines (D-75, 3). */
    static constexpr int minimumDock = 192;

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

    /** Sections and modules that collapse: History, Recipe versions, Save & Add, Pitch, Time stretch, Effects. */
    bool isCollapsed (const std::string& section) const;
    void setCollapsed (const std::string& section, bool collapsed);
    /** Panel sizes (dragged at the dividers): left column, right column, dock height; clamped. */
    void setPanelSizes (int left, int rack, int dock);
    std::array<int, 3> panelSizes() const { return { leftW, rackW, dockH }; }

    /** Window hit areas painted by the window itself (for tests): cells, stage rows, modes, effects, pv boxes. */
    juce::Rectangle<float> cellBounds (int slice) const;       // empty when the slice is on another page of the cells
    /** SV-BETA-006: Equal's count, as set by the presets or the Custom field (1 to 4,096). */
    int equalSliceCount() const { return equalSlices; }
    SegmentedControl& equalPresets() { return equalCount; }
    /** The transients are the same at every sensitivity for this audio and region, and the slicer says so. */
    bool sensitivityChangesNothing() const;
    bool sensitivityRangeMeasured() const { return rangeAsked > 0 && rangeAnswered == rangeAsked; }
    /** As typing a number into Custom and pressing Enter. */
    void typeEqualCount (const std::string& text);
    /** SV-BETA-004: removes slice i's marker, as the right-click menu's Remove does. */
    void removeSliceMarker (int i);
    juce::Rectangle<float> stageBounds (const std::string& number) const;
    juce::Rectangle<float> modeBounds (int mode) const;
    juce::Rectangle<float> effectBounds (int index) const;
    /** What the tooltip says at a place of the window; empty: nothing. */
    std::string reasonAt (juce::Point<float>) const;
    /** What "+ Add" offers. With its controls hidden (shaperHasControls) the transient shaper is named and cannot be chosen. */
    static juce::PopupMenu addEffectMenu();
    juce::Rectangle<float> pitchBoxBounds (int which) const;   // 0 semitones, 1 cents
    juce::Rectangle<float> headerBounds (const std::string& section) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override { if (getWidth() > 0 && layoutHeight() != laidOutFor) layoutChildren(); }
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

    // ---- D-74 (approved drawings, D-75): how loud the edit is, how loud the app's output was, and the question before a very loud sound
    /** The Peak line under the play buttons, the Output line under the keys, and what "Details" shows (no rows: it closes). canTurnDown: Details offers Turn Down to Fit. */
    void setLoudness (const LoudLine& peak, const LoudLine& output, LoudDetails details, bool canTurnDown);
    std::function<void()> onTurnDown, onClearOutput;
    /** Asks; everything in this window waits. `answer` is called once, unless the question is taken back first. offersFit: with the third button. */
    void askLoud (const LoudQuestion&, bool offersFit, std::function<void (LoudPanel::Choice)> answer);
    void takeBackQuestion();
    LoudPanel& loudPanel() { return loud; }
    LoudLineView& peakLine() { return peakView; }
    LoudLineView& outputLine() { return outputView; }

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
        timeline (the region, the repitch ratio, reversed or not; fitted by slices: where each slice lies). */
    void setProcessedAudio (std::shared_ptr<const render::SourcePcm> pcm, std::string recipeId, std::int64_t regionStart, std::int64_t regionEnd,
                            double ratio, bool reversed, std::vector<render::SlicePlace> slices = {});
    /** Asked when the Spectrogram tab shows A · Processed and there is no render of the current recipe. */
    std::function<void()> onProcessedAudioWanted;
    /** The spectrogram lanes' jobs (WaveformView::runSpectrogramJob and postToMessageThread). */
    void setSpectrogramJobs (std::function<void (std::function<void()>)> run, std::function<void (std::function<void()>)> post);
    bool showsSpectrogram() const { return viewTabs.getSelected() == 1; }
    // ---- PB: the parameter bodies. A click on the Fades or Gain row (not on its status) or on an equaliser
    //      or a stereo width (not on its grip or status) opens its body under it; another click closes it.
    /** Opens a body: "8" (Fades), "9" (Gain), "fx<i>" (effect i, when editable); "" closes. The rack scrolls
        to show it. */
    void openParameters (const std::string& which);
    const std::string& parametersOpen() const { return paramsOpen; }
    ParameterBody& parameterBody() { return paramBody; }
    /** The Classic Akai style's boxes in the Time stretch module (shown while that mode is on): time-mode-0 to time-mode-2
        (Classic, Revised, Hard), time-from, time-to, time-ratio, time-cycle. */
    ParameterBody& timeBody() { return timeControls; }
    ModuleHeader& timeHeader() { return timeHead; }
    /** The open body in window coordinates (empty when none). */
    juce::Rectangle<float> parameterBounds() const;
    /** As typing into a box of the open body and pressing Enter; false when there is none. */
    bool typeParameter (const std::string& cell, const std::string& text) { return paramBody.typeInto (cell, text); }
    /** An edit was refused: the reasons are shown over the waveform, in the warning colours, until the recipe
        changes or 10 s pass. The host connects EditorBinding::onRefused here. */
    void showRefusal (const std::vector<std::string>& reasons);
    const std::string& refusalShown() const { return refusalText; }
    /** Something to know now, in the same place for the same time; not a refusal. */
    /** The refusal or hint shown now (tests). */
    const std::string& shownRefusal() const { return refusalText; }
    void showHint (const std::string& text) { showRefusal ({ text }); hint = true; repaint(); }
    /** D-58: what the user must know as long as it is true (an edit that cannot be played, and what is heard
        instead), in the refusal's place and colours; it does not time out. Empty: none. */
    void setStandingNotice (std::string text) { if (notice != text) { notice = std::move (text); repaint(); } }
    const std::string& standingNotice() const { return notice; }
    void paintOverChildren (juce::Graphics&) override;

    /** The MIDI line alone (device, channel: 0 = every channel, the activity dots), as the host polls it. */
    void setMidiInput (std::string device, int channel, std::vector<bool> activity);
    /** Whether a key is still held (the computer keyboard's note-off); tests replace it. */
    std::function<void()> onKeysChanged;          // a key went down or up
    std::function<bool (int keyCode)> keyIsDown = [] (int keyCode) { return juce::KeyPress::isKeyCurrentlyDown (keyCode); };

private:
    struct Geometry
    {
        juce::Rectangle<float> titleBar, toolbar, left, centre, rack, dockTransport, dockKeys;
        juce::Rectangle<float> history, versionsHeader, newVariation, sourceLine, variations, whead, overview, ruler, main, strip, zbar;
        float cx = 0, cw = 0;          // the centre's content column
        float insetW = 318, sx = 0, sw = 0;   // the strip: sample view (0 when hidden), slicer x and width
        float rx = 0, rw = 0;          // the rack's content column
    };
    struct RackItem { enum Kind { stage, pitch, time, effects, params } kind; int index; juce::Rectangle<float> bounds; };
    Geometry geometry() const;
    float listHeight (const Geometry&) const;
    std::vector<RackItem> rackLayout (const Geometry&) const;
    void layoutChildren();
    struct SideKey { std::shared_ptr<const render::SourcePcm> pcm; std::int64_t from = 0, to = 0; bool operator== (const SideKey&) const = default; };
    SideKey sideKey() const;           // what the notice is about now; no pcm when no width is in the recipe
    void measureSide();
    void noticeChanged (const std::vector<std::string>& before);
    float noticeHeight() const;
    std::string widthRemark() const;   // the same in a few words, for the row while its body is closed
    std::optional<dsp::SideLevel> side;
    SideKey sideOf;
    std::shared_ptr<std::atomic<bool>> sideJob;      // the measurement that runs; true: no longer wanted
    int outputChannels = 0;
    void refresh();                    // content -> child components and derived text
    void updateSpectrogramSide();      // S-6: the side (A or B) and the lanes the spectrogram shows
    float parametersHeight() const;    // PB: the open body's height
    int openEffect() const;            // the effect whose body is open, or -1
    void buildParameters();            // the open body's cells from the content
    bool akaiOn() const { return model.timeMode == 3 && ! model.timeRefused; }
    void showTime();                   // scrolls the rack so that the whole Time stretch module is in view
    void buildTime();                  // the Classic Akai style's cells
    juce::Rectangle<float> refusalBounds (const Geometry&) const;
    void emit (Event e) const { if (onEvent) onEvent (e); }
    void paintTitleAndToolbar (juce::Graphics&, const Geometry&);
    void paintLeft (juce::Graphics&, const Geometry&);
    void paintVariations (juce::Graphics&, const Geometry&);
    struct VariationLine { std::vector<juce::Rectangle<float>> names; juce::Rectangle<float> more; std::string head; };
    VariationLine variationLine (const Geometry&) const;
    void showAllVariations();
    std::array<int, 2> sideWidths() const;      // left and rack as laid out: narrower than set when the window is
    std::string undoText (bool withAction) const, redoText (bool withAction) const;
    void paintCentre (juce::Graphics&, const Geometry&);
    void paintRack (juce::Graphics&, const Geometry&);
    void paintDock (juce::Graphics&, const Geometry&);
    void selectSlice (int i);
    void setRegion (std::int64_t a, std::int64_t b);
    void detectSlices();
    void checkSensitivityRange();
    void addSliceAt (std::int64_t frame);
    void layoutSlicer (float sx, float sy, float sw);
    void setEqualCount (int n, bool slice);
    int cellPage() const { return model.selectedSlice > 0 ? model.selectedSlice / 16 * 16 : 0; }   // the cells show 16 slices: the selected one's page
    void applyAvailability();
    std::string renderRefusal() const;
    std::string regionBars (std::int64_t a, std::int64_t b) const;
    std::int64_t snapToZero (std::int64_t f) const;
    enum class Divider { none, left, rack, dock };
    Divider dividerAt (juce::Point<float>) const;

    Content model;
    bool hostConnected = false, drawTitleBar = true;
    std::map<std::string, std::string> hostReasons;
    std::vector<std::string> collapsed;
    int leftW = 298, rackW = 404, dockH = minimumDock, laidOutFor = 0;
    Divider dragging = Divider::none;
    int dragStartSize = 0;
    int pitchDrag = -1, effectDrag = -1;
    bool pitchDragged = false;   // the pitch box pressed has moved
    double pitchDragStart = 0;
    float zoomTextX = 0, zoomInfoX = 0, rackScroll = 0;
    std::shared_ptr<const render::SourcePcm> rangePcm;   // what the sensitivity's range was measured on (checkSensitivityRange)
    std::int64_t rangeStart = -1, rangeEnd = -1;
    int rangeAsked = 0, rangeAnswered = 0;
    bool sameAtAnySetting = false;
    bool showLengthsNote = true, showCustomLabel = true, showKeysLabel = true;
    // clipping containers (they take no clicks themselves): the History card's lists, the rack's components
    juce::Component leftClip, rackClip;
    juce::Viewport historyView;

    // toolbar
    UiButton undo { "\xe2\x86\xb6 Undo", UiButton::Style::normal, "\xe2\x8c\x98Z" }, redo { "\xe2\x86\xb7 Redo", UiButton::Style::normal, "\xe2\x87\xa7\xe2\x8c\x98Z" };
    UiButton save { "Save", UiButton::Style::primary, "\xe2\x8c\x98S" }, saveAs { "Save As\xe2\x80\xa6" }, render { "Render to store", UiButton::Style::normal, "\xe2\x8c\x98R" };
    UiButton exportButton { "Export\xe2\x80\xa6" }, close { "\xe2\x9c\x95 Close", UiButton::Style::ghost };
    UiButton placement { "Separate window" };
    SegmentedControl editOrBreak { { "Edit", "Break" }, 0 };
    juce::Component* cover = nullptr;
    UiButton openOriginal { "Open Original", UiButton::Style::small }, locateOriginal { "Locate Original", UiButton::Style::small };
    UiButton revealOriginal { "Reveal Original in Finder", UiButton::Style::small }, storage { "Storage\xe2\x80\xa6", UiButton::Style::small };
    SourceActions sourceActions;
    juce::Rectangle<float> chipBounds;
    // left
    HistoryList history;
    VersionList versions;
    WavTile tile { "", "Into a folder or app" };
    SaveAndAddSection addSection { tile };
    DestinationPicker picker;
    // centre
    SegmentedControl viewTabs { { "Waveform", "Spectrogram" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    SegmentedControl lanes { { "Stereo", "Mid", "L", "R" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    Toggle snap { "Snap to zero crossings", true };
    OverviewStrip overview;
    WaveformView wave;
    SampleInset inset;
    SegmentedControl sliceMethod { { "Transients", "Beat grid", "Equal" }, 0, Theme::colours().sel, SegmentedControl::Size::small };
    SliderBar sensitivity;
    SegmentedControl equalCount { { "4", "8", "16", "32", "64" }, 2, Theme::colours().sel, SegmentedControl::Size::small };   // SV-BETA-006
    juce::TextEditor equalCustom;
    int equalSlices = 16;
    float equalLabelX = 0;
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
    LoudLineView peakView { "Peak" }, outputView { "Output" };
    LoudPanel loud;                                     // over everything else
    LoudDetails loudNumbers;
    bool loudCanTurnDown = false;
    std::function<void (LoudPanel::Choice)> loudAnswer;
    std::map<int, int> qwertyHeld;                      // computer-keyboard key code -> the note it plays
    std::map<int, int> heldVelocity;                    // held note -> its velocity (the information line)
    // S-6: the processed render for the spectrogram's A side, and the lanes shown
    std::shared_ptr<const render::SourcePcm> processedPcm;
    std::string processedRecipe;
    std::int64_t processedRegionStart = 0, processedRegionEnd = 0;
    double processedRatio = 1;
    bool processedReversed = false;
    std::vector<render::SlicePlace> processedSlices;
    std::vector<int> spectroLaneChannels;
    int qwertyOctave = 0;                               // Z and X: octaves from the root's C
    std::shared_ptr<const render::SourcePcm> lanePcm;   // Mid (amplitude-preserving (L + R) / 2), L or R alone
    std::shared_ptr<const waveform::Levels> laneLevels; // the lane's levels: the source's for L and R, built for Mid
    int laneLevelChannel = 0;
    void showLanes (int selected);                      // Stereo (0), Mid, L, R
    // PB: the parameter body open, and the refusal shown
    std::string paramsOpen;
    ParameterBody paramBody, timeControls;
    std::string refusalText, refusalRecipe, notice;
    std::string bannerText() const { return ! refusalText.empty() ? (hint ? "" : "Refused: ") + refusalText : notice; }
    bool hint = false;                   // refusalText is showHint's
    bool forcedOriginal = false;         // B is selected only because the recipe does not render
    int refusalGeneration = 0;
};

} // namespace sv::editor::gui
