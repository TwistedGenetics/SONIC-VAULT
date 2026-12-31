#pragma once
// Shared GUI components of the sample editor (D-34), in JUCE, drawn as the approved mockups draw them
// (design/editor/ at 7bb705f: editor.css, editor.js, base.css): Modular Dark tokens, the P-2 extra
// colours, P-1 text sizes, P-3 stage colours, P-4 status words. The window of variant A (D-36, D-42) is
// built from these in EditorWindowA.h. Every control is functional: it changes its own state and reports
// the change through a callback; none is a picture. A control whose engine feature is not built or is
// refused is shown unavailable (dimmed, the reason in its tooltip) and does nothing.
//
// The waveform reads PCM at sample level (sv::render::SourcePcm, i.e. C1 frames), never an overview
// cache: each physical pixel column takes the exact min and max of the frames under it, and below one
// frame per physical pixel each frame is drawn as a dot on the line through the frames. It uses the
// context's physical pixel scale, so it is sharp at Retina 2x.
#include "sv/editor/SpectrogramLanes.h"
#include "sv/render/Render.h"
#include "sv/waveform/Levels.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sv::editor::gui {

// ---------------------------------------------------------------------------------------------- theme
enum class Weight { regular, medium, semibold, bold };

struct Colours
{
    // Modular Dark tokens (design/tokens/modular-dark.json, D-03)
    juce::Colour base { 0xFF1C1F24 }, panel { 0xFF272B32 }, raised { 0xFF323741 }, line { 0xFF434A56 }, well { 0xFF1A1D22 };
    juce::Colour ink { 0xFFF3F5F8 }, ink2 { 0xFFC9CED8 }, ink3 { 0xFFA2A9B6 };
    juce::Colour sel { 0xFF33B9A9 }, selInk { 0xFF0B1B19 }, amber { 0xFFF2AE45 }, coral { 0xFFF2806F }, violet { 0xFFA596F5 }, sky { 0xFF6BBBF3 }, gold { 0xFFD9C46A };
    juce::Colour waveOverview { 0xFFDDE3EC }, waveTile { 0xFFB9C3D3 };
    juce::Colour chipCategoryBg { 0xFF24453F }, chipCategoryInk { 0xFFBFF2E9 }, chipTempoBg { 0xFF4A3B1E }, chipTempoInk { 0xFFFFE2AE };
    juce::Colour warnBg { 0xFF3B2A1A }, warnBorder { 0xFF7A5626 }, warnInk { 0xFFFFE0B0 }, badgeInk { 0xFF2A0E09 }, moduleInk { 0xFF121418 };
    juce::Colour keyWhite { 0xFFE9EDF3 }, keyWhiteBorder { 0xFF59606C }, keyBlack { 0xFF15181C }, keyLabel { 0xFF2A2E35 };
    juce::Colour knobTrack { 0xFF4C5462 }, knobCap { 0xFF262A31 };
    // P-2 (drawn in the approved mockups, proposed for the token file)
    juce::Colour waveOutsideRegion { 0xFF6E7682 }, outsideShade { juce::Colour::fromFloatRGBA (20 / 255.f, 22 / 255.f, 26 / 255.f, 0.55f) };
    juce::Colour sliceTab { 0xFF4A5361 }, rulerBar { 0xFF6A7382 }, keyOutOfZone { 0xFF9AA1AD };
    juce::Colour sliceKeyWhite { 0xFFCDEFEA }, sliceKeyBlack { 0xFF1E4A45 }, primaryShortcut { 0xFF164B44 };
    juce::Colour labelBackplate { juce::Colour::fromFloatRGBA (26 / 255.f, 29 / 255.f, 34 / 255.f, 0.8f) };
};

class Theme
{
public:
    /** The fonts (DM Sans 400/500/600/700) from a folder holding DMSans-Regular/Medium/SemiBold/Bold.ttf
        (resources/fonts); without them the default sans serif is used and the caller is told. */
    static bool loadFonts (const juce::File& folder);
    /** One face from memory (the app embeds the fonts): weight 0 regular, 1 medium, 2 semibold, 3 bold. */
    static void loadFont (int weight, const void* data, std::size_t size);
    /** Drops the faces. Call before JUCE shuts down (the app's shutdown(), the gallery's end): a typeface
        destroyed with the program's statics, after JUCE, locks JUCE's CoreText registry, which is already
        destroyed by then, and macOS aborts ("mutex lock failed: Invalid argument"). */
    static void releaseFonts();
    /** How many faces are held (0 after releaseFonts()). */
    static int loadedFonts();
    static const Colours& colours();
    /** A font whose em size is `px` CSS pixels (P-1 sizes are given in px). */
    static juce::Font font (float px, Weight w = Weight::regular);
    /** Owner item 43 (D-55), PREVIEW ONLY (added by Stream 3): every type size multiplied by this (1 = the
        approved sizes). Set only by the app's hidden --larger-text-preview rendering. */
    static void setTextScaleForPreview (float scale);
};

/** Text in a box, vertically centred as CSS centres a line box. */
void drawText (juce::Graphics&, const std::string& s, juce::Rectangle<float> box, float px, Weight, juce::Colour,
               juce::Justification = juce::Justification::centredLeft);
/** The advance width of a line of text. */
float measureText (const std::string& s, float px, Weight);

// ---------------------------------------------------------------------------------------------- waveform
class WaveformView : public juce::Component
{
public:
    struct Marks
    {
        std::optional<std::pair<std::int64_t, std::int64_t>> region, loop, fadeOut, fadeIn;
        std::vector<std::int64_t> slices;
        std::int64_t sliceEnd = 0;
        int selectedSlice = -1;
        bool selectedSliceInAccent = true;
        std::optional<std::int64_t> playhead;
        double bpm = 0;                       // beat and bar grid when > 0
        std::string fadeOutLabel = "Fade out";
        std::vector<std::string> laneNames;   // empty: "L", "R" for two channels, none for one
    };
    /** The audio drawn, and its waveform levels (waveform/2, SV-R32) when there are any: lane `i` is the
        levels' channel firstLevelChannel + i. A view of more than directFramesBudget frames is drawn
        from the levels when they resolve it (Levels::detailAvailable), so a paint costs no pass over a
        long source; a shorter view, or one the levels cannot resolve, reads the PCM it shows. */
    void setSource (std::shared_ptr<const render::SourcePcm> pcm, std::shared_ptr<const waveform::Levels> levels = {}, int firstLevelChannel = 0);
    static constexpr std::int64_t directFramesBudget = 524288;
    /** PCM samples read by the last paint (review 03: a paint of a long source reads none from the PCM). */
    std::int64_t lastPaintSamplesRead() const { return samplesRead; }
    void setMarks (Marks m) { marks = std::move (m); repaint(); }
    /** The visible frames [from, to), any real numbers (sub-frame zoom is allowed). */
    void setView (double from, double to);
    double viewStart() const { return from; }
    double viewEnd() const { return to; }
    /** Zoom by `factor` (< 1 zooms in) keeping `frame` under the same x. The narrowest view is 1/16 frame
        per logical pixel (one dot per frame with room between). */
    void zoomAround (double frame, double factor);
    double frameAtX (float x) const { return from + (to - from) * (double) x / (double) juce::jmax (1, getWidth()); }
    double xAtFrameExact (double f) const { return (f - from) / (to - from) * getWidth(); }
    float xAtFrame (double f) const { return (float) xAtFrameExact (f); }
    double frameAtXExact (double x) const { return from + (to - from) * x / (double) juce::jmax (1, getWidth()); }
    /** Min and max of channel `ch` over physical column `c` of `columns`: exact from the PCM, or from
        the levels when the view is drawn from them (every sample inside, within a quantisation step;
        the column's edges within one finest block). */
    std::pair<float, float> columnRange (int ch, int c, int columns) const;
    /** True when a view with `columns` columns is drawn from the levels. */
    bool drawsFromLevels (int columns) const;

    std::function<void (std::int64_t)> onPlayheadSet;                          // click
    std::function<void (std::int64_t start, std::int64_t end)> onRegionChanged; // drag Start or End
    std::function<void()> onRegionDragEnded;                                     // the drag of Start or End ended
    std::function<void()> onViewChanged;                                       // zoom or scroll
    const Marks& getMarks() const { return marks; }
    /** Rounded corners (variant A's main view: .main { border-radius: 0 0 6px 6px }). */
    void setCornerRadii (float top, float bottom) { radiusTop = top; radiusBottom = bottom; repaint(); }

    // ---- S-6, the Spectrogram tab: tg.spectrum/2 lanes drawn instead of the waveform, under the same view,
    //      marks, playhead and mouse, so the window's zoom, scroll and selection apply unchanged. Each lane is
    //      computed from PCM by a job (the host's worker), cached per side, view and size class, and drawn
    //      on a log frequency axis; until a lane is ready the last one drawn is shown in its place.
    enum class Display { waveform, spectrogram };
    void setDisplay (Display);
    Display display() const { return shown; }
    /** What the lanes show (the window's A/B choice): each lane a channel of the side's audio, or -1 for
        (L + R) / 2. A side without audio draws the floor. */
    void setSpectrogramSide (editor::SpectroSide side, std::vector<int> laneChannels);
    const editor::SpectroSide& spectrogramSide() const { return spectroSide; }
    /** Runs a lane's job off the message thread and posts its result back to it (the host's worker and
        callAsync). Unset: at once, on the calling thread (the gallery, tests). */
    std::function<void (std::function<void()>)> runSpectrogramJob, postToMessageThread;
    /** Every lane of the current view and size is drawn from its own computation. */
    bool spectrogramReady() const;
    int spectrogramJobsInFlight() const { return (int) spectroInFlight.size(); }
    /** The request made for lane i of the current view (tests). */
    editor::SpectroRequest spectrogramRequest (int lane) const;
    /** The lane drawn for lane i (possibly an earlier view's, until the current one is ready); null if none. */
    const editor::SpectroLane* spectrogramLane (int lane) const;
    /** The colour of a level on the map: the floor (the well) at or below spectroFloorDb, through the accent and
        gold to the ink at 0 dB (design tokens; the luminance rises with the level). */
    static juce::Colour spectrogramColour (float db);
    /** The y of a frequency in a lane (top 0, height h) on its log axis from minHz to maxHz. */
    static float spectrogramY (double hz, double minHz, double maxHz, float laneHeight);
    /** The frequencies labelled on the axis of a lane of this height (Hz), and their labels' text. */
    static std::vector<std::pair<double, std::string>> spectrogramLabels (float laneHeight, double maxHz);
    static constexpr float spectrogramLabelPx = 15.0f;   // the design's largest ruler text (bar numbers)
    // ---- direct manipulation (SV-BETA-003, 004, 020). The white Start and End tabs are the handles, wherever they are
    //      drawn: beside their line, inside the view when they would fall off it, and held at the view's edge (with an
    //      arrow) when their line is out of view. A slice's number is the handle of its marker.
    std::function<void (std::int64_t frame)> onSliceAdd;                            // double-click
    std::function<void (int slice)> onSliceSelected;                                // press on a marker
    std::function<void (int slice, std::int64_t from, std::int64_t to)> onSliceMoved;   // every step of a drag; from: where it began
    std::function<void()> onSliceDragEnded;
    std::function<void (int slice)> onSliceMenu;                                    // right-click on a marker
    struct Handle
    {
        enum class Kind { none, start, end, slice } kind = Kind::none;
        int slice = -1;
        bool operator== (const Handle&) const = default;
    };
    /** Where a handle's tab is drawn now (empty: not drawn). */
    juce::Rectangle<float> handleBounds (Handle) const;
    /** The handle a press at p takes hold of. */
    Handle handleAt (juce::Point<float> p) const;
    static constexpr float handleMargin = 5.0f;   // a tab is taken hold of this far outside it; a line this far beside it
    /** Snap applied to a dragged Start or End (e.g. to a zero crossing); identity when unset. */
    std::function<std::int64_t (std::int64_t)> snapFrame;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    std::string handleText (Handle) const;
    std::int64_t handleFrame (Handle) const;
    std::int64_t snappedTo (double frame) const;
    void paintLane (juce::Graphics&, int ch, juce::Rectangle<float> lane, float scale);
    void paintTags (juce::Graphics&);
    void resized() override { requestSpectrogram(); }
    void requestSpectrogram();
    void paintSpectrogramLane (juce::Graphics&, int lane, juce::Rectangle<float> r);
    struct SpectroImage { editor::SpectroLane lane; juce::Image image; };
    void storeSpectrogram (const std::string& key, std::shared_ptr<const SpectroImage>);
    std::shared_ptr<const render::SourcePcm> pcm;
    std::shared_ptr<const waveform::Levels> levels;
    int levelChannel = 0;
    mutable std::int64_t samplesRead = 0;
    mutable std::vector<waveform::Levels::Column> scratch;
    Marks marks;
    double from = 0, to = 1;
    float radiusTop = 0, radiusBottom = 0;
    Handle drag, hover;
    double grabOffset = 0;               // px from the marker to where it was taken hold of
    std::int64_t dragFrom = 0;
    bool dragMoved = false, menuPress = false;
    // S-6
    Display shown = Display::waveform;
    editor::SpectroSide spectroSide;
    std::vector<int> spectroChannels { -1 };
    std::vector<editor::SpectroRequest> laneRequests;
    std::vector<std::string> laneKeys;
    std::vector<std::shared_ptr<const SpectroImage>> laneShown;
    std::map<std::string, std::shared_ptr<const SpectroImage>> spectroCache;   // at most spectroCacheSize, oldest dropped first
    std::deque<std::string> spectroOrder;
    std::set<std::string> spectroInFlight;
    static constexpr std::size_t spectroCacheSize = 16;
};

// ---------------------------------------------------------------------------------------------- knob
class Knob : public juce::Component
{
public:
    Knob (std::string label, juce::Colour accent, bool bipolar = false);
    void setValue (double v01, bool notify = false);
    double getValue() const { return value; }
    std::function<std::string (double)> formatValue = [] (double v) { return std::to_string ((int) std::lround (v * 100)); };
    std::function<void (double)> onChange;
    /** Diameter of the knob itself (the mockups: 50 px in Pitch, 46 px in effects). */
    void setKnobSize (float px) { knobSize = px; repaint(); }
    double defaultValue = 0.5;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    std::string label;
    juce::Colour accent;
    bool bipolar;
    double value = 0.5, dragStart = 0;
    float knobSize = 50;
};

// ---------------------------------------------------------------------------------------------- module header
enum class StageState { on, off, bypassed };
const char* statusWord (StageState s);   // P-4: "On", "Off", "Bypassed"

class ModuleHeader : public juce::Component, public juce::SettableTooltipClient
{
public:
    ModuleHeader (std::string number, std::string title, juce::Colour stageColour);
    void setState (StageState s) { state = s; repaint(); }
    StageState getState() const { return state; }
    /** Clicking the power dot toggles between On and Bypassed. */
    std::function<void (StageState)> onStateChange;
    /** A click on the header outside the power dot, at that point (the window collapses the module). */
    std::function<void (juce::Point<float>)> onHeaderClicked;
    /** The stage cannot run (not built or refused): the status word is "Unavailable", the dot is hollow,
        the header is dimmed, the dot does nothing, and the reason is the tooltip. Empty: available. */
    void setUnavailable (std::string reason);
    const std::string& unavailableReason() const { return unavailable; }
    /** A header without a power dot shows this hint on the right instead (Effects: "drag to reorder · + Add"). */
    void setHint (std::string h) { hint = std::move (h); repaint(); }
    void setCollapsed (bool c) { collapsed = c; repaint(); }
    /** The power dot's bounds (for tests and hit testing). */
    juce::Rectangle<float> powerDotBounds() const;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::string number, title, unavailable, hint;
    juce::Colour colour;
    StageState state = StageState::on;
    bool collapsed = false;
};

// ---------------------------------------------------------------------------------------------- segmented control, chip
class SegmentedControl : public juce::Component, public juce::TooltipClient
{
public:
    enum class Size { normal, small };
    SegmentedControl (std::vector<std::string> options, int selected = 0, juce::Colour accent = Theme::colours().sel, Size size = Size::normal);
    void setSelected (int i, bool notify = false);
    void clearSelected() { selected = -1; repaint(); }   // no segment is the current value
    /** Segment i cannot be chosen (its engine feature is not built or is refused): dimmed, not selectable,
        the reason as its tooltip. If it is the selected one (a recipe that asks for it), it is drawn in the
        warning colours: requested, refused. An empty reason makes it available again. */
    void setUnavailable (int i, std::string reason);
    bool isAvailable (int i) const;
    std::string reasonFor (int i) const;
    /** Segments share the width equally (.dtp .seg span { flex: 1 }). */
    void setStretch (bool s) { stretch = s; repaint(); }
    juce::String getTooltip() override;
    int getSelected() const { return selected; }
    std::function<void (int)> onChange;
    /** The width the mockup's CSS gives (content widths), for layout. */
    int preferredWidth() const;
    int preferredHeight() const { return (size == Size::small ? 28 : 32) + 6; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> segmentBounds (int i) const;
    std::vector<std::string> options, reasons;
    int selected;
    juce::Colour accent;
    Size size;
    bool stretch = false;
};

class Chip : public juce::Component
{
public:
    enum class Kind { category, tempo, neutral, warning };
    Chip (std::string text, Kind kind = Kind::category);
    int preferredWidth() const;
    void paint (juce::Graphics&) override;
private:
    std::string text;
    Kind kind;
};

// ---------------------------------------------------------------------------------------------- transport
/** Play, Stop, Repeat playback and Follow. Play and Repeat are lit only while the host says so (setPlaying,
    setLooping): the buttons show the transport's real state and never guess it (SV-BETA-019, SV-BETA-021).
    A click asks the host (onPlay, onLoop); the host then shows what is true. Repeat is the playback's: it does
    not change the sample, whose own loop is stage 7. */
class Transport : public juce::Component, public juce::TooltipClient
{
public:
    Transport();
    void setPlaying (bool b) { if (playing != b) { playing = b; repaint(); } }
    void setLooping (bool b) { if (looping != b) { looping = b; repaint(); } }
    const std::string& positionText() const { return pos; }
    juce::String getTooltip() override;
    bool isPlaying() const { return playing; }
    bool isLooping() const { return looping; }
    bool isFollowing() const { return following; }
    void setPosition (std::string position, std::string detail) { pos = std::move (position); posDetail = std::move (detail); repaint(); }
    std::function<void (bool)> onPlay, onLoop, onFollow;
    std::function<void()> onStop;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void setShowsPosition (bool b) { showPosition = b; repaint(); }
private:
    juce::Rectangle<float> buttonBounds (int i) const;   // 0 play, 1 stop, 2 loop, 3 follow
    bool playing = false, looping = false, following = true, showPosition = true;
    std::string pos, posDetail;
};

// ---------------------------------------------------------------------------------------------- history, versions
class HistoryList : public juce::Component
{
public:
    struct Step { std::string title, detail; };
    void setSteps (std::vector<Step> s, int current) { steps = std::move (s); cur = current; repaint(); }
    int current() const { return cur; }
    /** Clicking a step asks to go to it (undo or redo up to it). */
    std::function<void (int)> onStepClicked;
    int preferredHeight() const { return (int) steps.size() * (rowHeight + 2) - 2; }
    /** Row height (.hist li min-height: 31 in the base CSS, 29 in variant A); rows are 2 px apart. */
    void setRowHeight (int h) { rowHeight = h; repaint(); }
    const std::vector<Step>& getSteps() const { return steps; }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::vector<Step> steps;
    int cur = -1, rowHeight = 31;
};

class VersionList : public juce::Component
{
public:
    struct Version { std::string label, when, action; };
    void setVersions (std::vector<Version> v, int open) { versions = std::move (v); openIndex = open; repaint(); }
    std::function<void (int)> onVersionClicked;
    int preferredHeight() const { return (int) versions.size() * (rowHeight + 2) - 2; }
    /** Row height (.vers li min-height: 28 in the base CSS, 27 in variant A); rows are 2 px apart. */
    void setRowHeight (int h) { rowHeight = h; repaint(); }
    int openVersion() const { return openIndex; }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::vector<Version> versions;
    int openIndex = 0, rowHeight = 28;
};

// ---------------------------------------------------------------------------------------------- WAV drag tile
class WavTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    WavTile (std::string fileName, std::string hint, std::string badge = "WAV");
    void setFileName (std::string f) { fileName = std::move (f); repaint(); }
    /** No rendered file can exist (e.g. the recipe does not render): dimmed, no drag, the reason as tooltip. */
    void setUnavailable (std::string reason);
    bool isAvailable() const { return unavailable.empty(); }
    /** Called when a drag starts: returns the rendered file to drag out (C6 render store), or nothing. */
    std::function<std::optional<juce::File>()> fileToDrag;
    /** Called first when a drag starts: true when the host started a drag of its own instead (the app drags
        the virtual sample onto a sidebar folder or collection, doc 10; hook added by Stream A, A-virtual). */
    std::function<bool()> internalDrag;
    /** The pointer came onto the tile: the host starts making the file a drag to another app will need (SV-BETA-016). */
    std::function<void()> onPointerOver;
    void mouseEnter (const juce::MouseEvent&) override { if (onPointerOver && unavailable.empty()) onPointerOver(); }
    bool dragStarted() const { return started; }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { started = false; }
private:
    std::string fileName, hint, badge, unavailable;
    bool started = false;
};

// ---------------------------------------------------------------------------------------------- button, toggle, slider
/** A .btn of the mockups: normal, primary (.pri), ghost, small (.sm), small with the accent outline
    (the slicer's last button); an optional shortcut hint (.k). */
class UiButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Style { normal, primary, ghost, small, smallAccent };
    UiButton (std::string text, Style style = Style::normal, std::string shortcut = {});
    void setText (std::string t) { text = std::move (t); repaint(); }
    const std::string& getText() const { return text; }
    /** The shortcut beside the text (shown at first): left out where a row of buttons is short of room. */
    void setShortcutShown (bool shown) { shortcutShown = shown; repaint(); }
    /** Only the sign before the first space is drawn ("\xe2\x86\xb6"); the words stay in getText(), and the tooltip has them. */
    void setSignOnly (bool sign) { signOnly = sign; repaint(); }
    /** Unavailable: dimmed, a click does nothing, the reason is the tooltip. Empty reason: available. */
    void setUnavailable (std::string reason);
    bool isAvailable() const { return reason.empty(); }
    const std::string& unavailableReason() const { return reason; }
    std::function<void()> onClick;
    int preferredWidth() const { return (int) std::ceil (preferredWidthExact()); }
    /** The CSS width (text, padding 14 or 10, 1 px borders, the shortcut 8 px after the text). */
    float preferredWidthExact() const;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::string text, shortcut, reason;
    std::string drawn() const { return signOnly ? text.substr (0, text.find (' ')) : text; }
    bool shortcutShown = true, signOnly = false;
    Style style;
};

/** .tog: a 36 x 20 switch and its label. */
class Toggle : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Toggle (std::string label, bool on = false);
    bool isOn() const { return on; }
    void setOn (bool b, bool notify = false);
    void setUnavailable (std::string reason);
    bool isAvailable() const { return reason.empty(); }
    std::function<void (bool)> onChange;
    int preferredWidth() const;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::string label, reason;
    bool on;
};

/** .slider: a 6 px track, the filled part in the accent, an 18 px thumb; value 0..1. The track is inset
    12 px on each side of the component (room for the thumb); give it 24 px of height. */
class SliderBar : public juce::Component
{
public:
    void setValue (double v, bool notify = false);
    double getValue() const { return value; }
    std::function<void (double)> onChange;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    double value = 0.5;
};

// ---------------------------------------------------------------------------------------------- keyboard, MIDI input line
class KeyboardView : public juce::Component
{
public:
    /** slices: first note and count of slice keys (Keys play: Slices), numbered above the keys. */
    struct Layout { int from = 41, to = 79, root = 60; std::optional<std::pair<int, int>> zone; bool c3is60 = true; std::optional<std::pair<int, int>> slices; };
    const Layout& getLayout() const { return layout; }
    /** Where the key tops are (the zone bar is drawn 9 px above, slice numbers 27 px above). */
    void setKeysTop (float y) { keysTop = y; repaint(); }
    void setLayout (Layout l) { layout = l; repaint(); }
    void setNotesOn (std::vector<int> notes) { on = std::move (notes); repaint(); }
    /** The keys drawn as held (every one held, in the order pressed). */
    const std::vector<int>& notesOn() const { return on; }
    std::function<void (int note, float velocity)> onNoteOn;
    std::function<void (int note)> onNoteOff;
    /** The MIDI note under a point, or -1. */
    int noteAt (juce::Point<float> p) const;
    /** Space the zone bar needs above the keys (the mockup draws it 9 px above the key tops). */
    static constexpr int zoneSpace = 12;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    static std::string noteName (int midi, bool c3is60);
private:
    juce::Rectangle<float> keyBounds (int midi) const;
    Layout layout;
    std::vector<int> on;
    int pressed = -1;
    float keysTop = (float) zoneSpace;
};

class MidiInputLine : public juce::Component
{
public:
    /** channel 0: every channel ("all ch"). */
    void setState (std::string device, int channel, std::vector<bool> activity) { dev = std::move (device); ch = channel; act = std::move (activity); repaint(); }
    float preferredWidth() const;
    void paint (juce::Graphics&) override;
private:
    std::string dev = "Keystation 49";
    int ch = 1;
    std::vector<bool> act { true, true, true, false };
};

} // namespace sv::editor::gui
