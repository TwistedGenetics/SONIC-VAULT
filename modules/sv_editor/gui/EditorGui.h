#pragma once
// Shared GUI components of the sample editor (D-34), in JUCE, drawn as the approved mockups draw them
// (design/editor/ at 7bb705f: editor.css, editor.js, base.css): Modular Dark tokens, the P-2 extra
// colours, P-1 text sizes, P-3 stage colours, P-4 status words. Used by all three variants; no window
// layout is fixed here (no variant is selected). Every control is functional: it changes its own state
// and reports the change through a callback; none is a picture.
//
// The waveform reads PCM at sample level (sv::render::SourcePcm, i.e. C1 frames), never an overview
// cache: each physical pixel column takes the exact min and max of the frames under it, and below one
// frame per physical pixel each frame is drawn as a dot on the line through the frames. It uses the
// context's physical pixel scale, so it is sharp at Retina 2x.
#include "sv/render/Render.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>
#include <optional>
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
    static const Colours& colours();
    /** A font whose em size is `px` CSS pixels (P-1 sizes are given in px). */
    static juce::Font font (float px, Weight w = Weight::regular);
};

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
    };
    void setSource (std::shared_ptr<const render::SourcePcm> pcm);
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
    /** Min and max of channel `ch` over physical column `c` of `columns` (exact, from PCM). */
    std::pair<float, float> columnRange (int ch, int c, int columns) const;

    std::function<void (std::int64_t)> onPlayheadSet;                          // click
    std::function<void (std::int64_t start, std::int64_t end)> onRegionChanged; // drag Start or End

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void paintLane (juce::Graphics&, int ch, juce::Rectangle<float> lane, float scale);
    void paintTags (juce::Graphics&);
    std::shared_ptr<const render::SourcePcm> pcm;
    Marks marks;
    double from = 0, to = 1;
    enum class Drag { none, start, end } drag = Drag::none;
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

class ModuleHeader : public juce::Component
{
public:
    ModuleHeader (std::string number, std::string title, juce::Colour stageColour);
    void setState (StageState s) { state = s; repaint(); }
    StageState getState() const { return state; }
    /** Clicking the power dot toggles between On and Bypassed. */
    std::function<void (StageState)> onStateChange;
    /** The power dot's bounds (for tests and hit testing). */
    juce::Rectangle<float> powerDotBounds() const;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::string number, title;
    juce::Colour colour;
    StageState state = StageState::on;
};

// ---------------------------------------------------------------------------------------------- segmented control, chip
class SegmentedControl : public juce::Component
{
public:
    enum class Size { normal, small };
    SegmentedControl (std::vector<std::string> options, int selected = 0, juce::Colour accent = Theme::colours().sel, Size size = Size::normal);
    void setSelected (int i, bool notify = false);
    int getSelected() const { return selected; }
    std::function<void (int)> onChange;
    /** The width the mockup's CSS gives (content widths), for layout. */
    int preferredWidth() const;
    int preferredHeight() const { return (size == Size::small ? 28 : 32) + 6; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> segmentBounds (int i) const;
    std::vector<std::string> options;
    int selected;
    juce::Colour accent;
    Size size;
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
class Transport : public juce::Component
{
public:
    Transport();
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
    bool playing = true, looping = true, following = true, showPosition = true;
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
    int preferredHeight() const { return (int) steps.size() * 33 - 2; }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::vector<Step> steps;
    int cur = -1;
};

class VersionList : public juce::Component
{
public:
    struct Version { std::string label, when, action; };
    void setVersions (std::vector<Version> v, int open) { versions = std::move (v); openIndex = open; repaint(); }
    std::function<void (int)> onVersionClicked;
    int preferredHeight() const { return (int) versions.size() * 30 - 2; }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    std::vector<Version> versions;
    int openIndex = 0;
};

// ---------------------------------------------------------------------------------------------- WAV drag tile
class WavTile : public juce::Component
{
public:
    WavTile (std::string fileName, std::string hint, std::string badge = "WAV");
    /** Called when a drag starts: returns the rendered file to drag out (C6 render store), or nothing. */
    std::function<std::optional<juce::File>()> fileToDrag;
    bool dragStarted() const { return started; }
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { started = false; }
private:
    std::string fileName, hint, badge;
    bool started = false;
};

// ---------------------------------------------------------------------------------------------- keyboard, MIDI input line
class KeyboardView : public juce::Component
{
public:
    struct Layout { int from = 41, to = 79, root = 60; std::optional<std::pair<int, int>> zone; bool c3is60 = true; };
    void setLayout (Layout l) { layout = l; repaint(); }
    void setNotesOn (std::vector<int> notes) { on = std::move (notes); repaint(); }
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
};

class MidiInputLine : public juce::Component
{
public:
    void setState (std::string device, int channel, std::vector<bool> activity) { dev = std::move (device); ch = channel; act = std::move (activity); repaint(); }
    void paint (juce::Graphics&) override;
private:
    std::string dev = "Keystation 49";
    int ch = 1;
    std::vector<bool> act { true, true, true, false };
};

} // namespace sv::editor::gui
