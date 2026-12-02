#include "EditorGui.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace sv::editor::gui {

namespace {
juce::Typeface::Ptr faces[4];
const Colours colourSet;
constexpr float pi = juce::MathConstants<float>::pi;

juce::Colour rgba (int r, int g, int b, float a) { return juce::Colour ((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }

// Text in a box, vertically centred, as CSS centres a line box.
void text (juce::Graphics& g, const std::string& s, juce::Rectangle<float> r, float px, Weight w, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setColour (c);
    g.setFont (Theme::font (px, w));
    g.drawText (juce::String::fromUTF8 (s.c_str()), r, j, false);
}

float textWidth (const std::string& s, float px, Weight w)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (Theme::font (px, w), juce::String::fromUTF8 (s.c_str()), 0, 0);
    return ga.getBoundingBox (0, -1, true).getWidth();
}
} // namespace

bool Theme::loadFonts (const juce::File& folder)
{
    const char* files[] = { "DMSans-Regular.ttf", "DMSans-Medium.ttf", "DMSans-SemiBold.ttf", "DMSans-Bold.ttf" };
    bool all = true;
    for (int i = 0; i < 4; ++i)
    {
        juce::MemoryBlock mb;
        if (folder.getChildFile (files[i]).loadFileAsData (mb)) faces[i] = juce::Typeface::createSystemTypefaceFor (mb.getData(), mb.getSize());
        else all = false;
    }
    return all;
}

const Colours& Theme::colours() { return colourSet; }

juce::Font Theme::font (float px, Weight w)
{
    auto tf = faces[(int) w];
    auto opts = tf != nullptr ? juce::FontOptions().withTypeface (tf) : juce::FontOptions();
    return juce::Font (opts.withPointHeight (px));
}

const char* statusWord (StageState s) { return s == StageState::on ? "On" : s == StageState::off ? "Off" : "Bypassed"; }

// ================================================================================================ waveform
void WaveformView::setSource (std::shared_ptr<const render::SourcePcm> p)
{
    pcm = std::move (p);
    if (pcm && to <= from) setView (0, (double) pcm->frames());
    repaint();
}

void WaveformView::setView (double f, double t)
{
    if (t <= f) return;
    from = f;
    to = t;
    repaint();
}

void WaveformView::zoomAround (double frame, double factor)
{
    const double minSpan = juce::jmax (1, getWidth()) / 16.0;   // 16 logical px per frame at the deepest zoom
    double span = juce::jmax (minSpan, (to - from) * factor);
    if (pcm) span = juce::jmin (span, (double) pcm->frames() * 1.5);
    const double t = (frame - from) / (to - from);
    setView (frame - t * span, frame - t * span + span);
}

std::pair<float, float> WaveformView::columnRange (int ch, int c, int columns) const
{
    if (! pcm || ch >= (int) pcm->channels.size()) return { 0.f, 0.f };
    const auto& x = pcm->channels[(std::size_t) ch];
    const double a = from + (to - from) * c / columns, b = from + (to - from) * (c + 1) / columns;
    // the frames whose sample instants lie in [a, b); at least the nearest frame
    auto i0 = (std::int64_t) std::ceil (a), i1 = (std::int64_t) std::ceil (b);
    if (i1 <= i0) { i0 = (std::int64_t) std::floor (a + 0.5); i1 = i0 + 1; }
    i0 = juce::jmax<std::int64_t> (0, i0);
    i1 = juce::jmin<std::int64_t> ((std::int64_t) x.size(), i1);
    if (i1 <= i0) return { 0.f, 0.f };
    float lo = x[(std::size_t) i0], hi = lo;
    for (auto i = i0 + 1; i < i1; ++i) { lo = std::min (lo, x[(std::size_t) i]); hi = std::max (hi, x[(std::size_t) i]); }
    return { lo, hi };
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const float w = (float) getWidth(), h = (float) getHeight();
    g.fillAll (C.well);
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    // beat and bar grid
    if (marks.bpm > 0 && pcm)
    {
        const double beat = 60.0 / marks.bpm * pcm->sampleRate;
        for (auto b = (std::int64_t) std::ceil (from / beat); (double) b * beat < to; ++b)
        {
            g.setColour (juce::Colours::white.withAlpha (b % 4 == 0 ? 0.16f : 0.06f));
            g.fillRect (std::round (xAtFrame ((double) b * beat)), 0.f, 1.f, h);
        }
    }
    // the selected slice
    const auto& sl = marks.slices;
    auto sliceEnd = [&] (std::size_t i) { return i + 1 < sl.size() ? sl[i + 1] : marks.sliceEnd; };
    if (marks.selectedSlice >= 0 && (std::size_t) marks.selectedSlice < sl.size())
    {
        const float a = xAtFrame ((double) sl[(std::size_t) marks.selectedSlice]), b = xAtFrame ((double) sliceEnd ((std::size_t) marks.selectedSlice));
        g.setColour (rgba (51, 185, 169, 0.22f));
        g.fillRect (a, 0.f, b - a, h);
    }
    const int lanes = pcm ? (int) pcm->channels.size() : 1;
    const float lh = h / (float) lanes;
    for (int li = 0; li < lanes; ++li) paintLane (g, li, { 0.f, li * lh, w, lh }, scale);
    // outside the region: darkened, region edges in ink
    if (marks.region)
    {
        const float a = xAtFrame ((double) marks.region->first), b = xAtFrame ((double) marks.region->second);
        g.setColour (C.outsideShade);
        if (a > 0) g.fillRect (0.f, 0.f, a, h);
        if (b < w) g.fillRect (b, 0.f, w - b, h);
        g.setColour (C.ink);
        for (float x : { a, b }) if (x >= 0 && x <= w) g.fillRect (std::round (x) - 1, 0.f, 2.f, h);
    }
    // loop: a light amber tint, bands top and bottom, edges
    if (marks.loop)
    {
        const float a = xAtFrame ((double) marks.loop->first), b = xAtFrame ((double) marks.loop->second);
        g.setColour (rgba (242, 174, 69, 0.07f));
        g.fillRect (a, 0.f, b - a, h);
        g.setColour (C.amber);
        g.fillRect (a, 0.f, b - a, 5.f);
        g.fillRect (a, h - 5, b - a, 5.f);
        g.fillRect (std::round (a), 0.f, 2.f, h);
        g.fillRect (std::round (b) - 2, 0.f, 2.f, h);
    }
    // fades: a shaded wedge above the equal-power gain curve, per lane
    auto fade = [&] (const std::optional<std::pair<std::int64_t, std::int64_t>>& r, bool out)
    {
        if (! r) return;
        const float a = xAtFrame ((double) r->first), b = xAtFrame ((double) r->second);
        for (int li = 0; li < lanes; ++li)
        {
            const float top = li * lh, bot = top + lh;
            juce::Path curve, wedge;
            for (int k = 0; k <= 40; ++k)
            {
                const float t = k / 40.f, gain = out ? std::cos (t * pi / 2) : std::sin (t * pi / 2);
                const float x = a + (b - a) * t, y = bot - (bot - top) * gain;
                if (k == 0) { curve.startNewSubPath (x, y); wedge.startNewSubPath (x, y); }
                else { curve.lineTo (x, y); wedge.lineTo (x, y); }
            }
            wedge.lineTo (b, top);
            wedge.lineTo (a, top);
            wedge.closeSubPath();
            g.setColour (rgba (20, 22, 26, 0.45f));
            g.fillPath (wedge);
            g.setColour (C.coral);
            g.strokePath (curve, juce::PathStrokeType (2.f));
        }
    };
    fade (marks.fadeIn, false);
    fade (marks.fadeOut, true);
    // slice lines
    for (std::size_t i = 0; i < sl.size(); ++i)
    {
        if ((double) sl[i] < from || (double) sl[i] > to) continue;
        const bool s = (int) i == marks.selectedSlice || (int) i == marks.selectedSlice + 1;
        g.setColour (s ? C.sel : rgba (243, 245, 248, 0.62f));
        g.fillRect (std::round (xAtFrame ((double) sl[i])) - 0.5f, 0.f, 1.f, h);
    }
    if (marks.playhead)
    {
        g.setColour (C.amber);
        g.fillRect (std::round (xAtFrame ((double) *marks.playhead)) - 1, 0.f, 2.f, h);
    }
    paintTags (g);
}

void WaveformView::paintLane (juce::Graphics& g, int ch, juce::Rectangle<float> lane, float scale)
{
    const auto& C = Theme::colours();
    const float cy = lane.getY() + lane.getHeight() / 2, amp = lane.getHeight() / 2 - 6;
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (0.f, std::round (cy), lane.getWidth(), 1.f);
    if (lane.getY() > 0) { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (0.f, std::round (lane.getY()), lane.getWidth(), 1.f); }
    if (! pcm) return;
    const int cols = (int) std::lround (lane.getWidth() * scale);
    const float px = 1.f / scale;
    const auto& sl = marks.slices;
    auto colourAt = [&] (double a, double b)
    {
        if (marks.region && (b <= (double) marks.region->first || a >= (double) marks.region->second)) return C.waveOutsideRegion;
        if (marks.selectedSliceInAccent && marks.selectedSlice >= 0 && (std::size_t) marks.selectedSlice < sl.size())
        {
            const double sa = (double) sl[(std::size_t) marks.selectedSlice];
            const double sb = (std::size_t) marks.selectedSlice + 1 < sl.size() ? (double) sl[(std::size_t) marks.selectedSlice + 1] : (double) marks.sliceEnd;
            if (a >= sa && b <= sb) return C.sel;
        }
        return C.waveOverview;
    };
    const double framesPerColumn = (to - from) / cols;
    if (framesPerColumn >= 1.0)
    {
        for (int c = 0; c < cols; ++c)
        {
            const double a = from + (to - from) * c / cols, b = from + (to - from) * (c + 1) / cols;
            if (b <= 0 || a >= (double) pcm->frames()) continue;
            auto [lo, hi] = columnRange (ch, c, cols);
            const float y0 = cy - std::min (1.f, hi) * amp, y1 = cy - std::max (-1.f, lo) * amp;
            g.setColour (colourAt (a, b));
            g.fillRect (c * px, y0, px, std::max (px, y1 - y0));
        }
        return;
    }
    // below one frame per physical pixel: the line through the frames and a dot on each frame
    const auto& x = pcm->channels[(std::size_t) ch];
    const auto i0 = juce::jmax<std::int64_t> (0, (std::int64_t) std::floor (from) - 1);
    const auto i1 = juce::jmin<std::int64_t> ((std::int64_t) x.size() - 1, (std::int64_t) std::ceil (to) + 1);
    juce::Path line;
    for (auto i = i0; i <= i1; ++i)
    {
        const float xx = xAtFrame ((double) i), yy = cy - juce::jlimit (-1.f, 1.f, x[(std::size_t) i]) * amp;
        if (i == i0) line.startNewSubPath (xx, yy); else line.lineTo (xx, yy);
    }
    g.setColour (C.waveOverview.withAlpha (0.8f));
    g.strokePath (line, juce::PathStrokeType (1.6f));
    const float r = juce::jlimit (1.2f, 2.6f, (float) (0.25 / framesPerColumn / scale));
    for (auto i = i0; i <= i1; ++i)
    {
        const float xx = xAtFrame ((double) i), yy = cy - juce::jlimit (-1.f, 1.f, x[(std::size_t) i]) * amp;
        g.setColour (colourAt ((double) i, (double) i + 1));
        g.fillEllipse (xx - r, yy - r, 2 * r, 2 * r);
    }
}

void WaveformView::paintTags (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const float h = (float) getHeight();
    // .mk: 14.5 px bold, line height 1, padding 4 x 7, radius 4
    auto tag = [&] (const std::string& s, double frame, float top, int align, float dx, juce::Colour bg, juce::Colour ink, float padX = 7, float minW = 0)
    {
        if (frame < from || frame > to) return;
        const float tw = std::max (minW, textWidth (s, 14.5f, Weight::bold) + 2 * padX), th = 14.5f + 8;
        const float x = xAtFrame (frame) + dx;
        const float left = align < 0 ? x - tw : align > 0 ? x : x - tw / 2;
        juce::Rectangle<float> r (left, top, tw, th);
        g.setColour (bg);
        g.fillRoundedRectangle (r, 4.f);
        text (g, s, r, 14.5f, Weight::bold, ink, juce::Justification::centred);
    };
    if (pcm)
    {
        const float lh = h / (float) pcm->channels.size();
        for (std::size_t li = 0; li < pcm->channels.size() && pcm->channels.size() == 2; ++li)
        {
            const std::string name = li == 0 ? "L" : "R";
            const float tw = textWidth (name, 14, Weight::bold) + 12;
            juce::Rectangle<float> r (8, li * lh + 6, tw, 14 * 1.3f + 4);
            g.setColour (C.labelBackplate);
            g.fillRoundedRectangle (r, 4.f);
            text (g, name, r, 14, Weight::bold, C.ink2, juce::Justification::centred);
        }
    }
    if (marks.region)
    {
        tag ("Start", (double) marks.region->first, h / 2 - 13, -1, -3, C.ink, C.panel);
        tag ("End", (double) marks.region->second, h / 2 - 13, 1, 3, C.ink, C.panel);
    }
    if (marks.loop)
    {
        tag ("Loop", (double) marks.loop->first, 9, 1, 3, C.amber, C.moduleInk);
        tag ("Loop end", (double) marks.loop->second, 9, -1, -3, C.amber, C.moduleInk);
    }
    if (marks.fadeOut) tag (marks.fadeOutLabel, (double) marks.fadeOut->second, h - 40 - 22.5f, -1, -4, C.coral, C.badgeInk);
    if (marks.playhead) tag ("\xe2\x96\xb6", (double) *marks.playhead, 34, 0, 0, C.amber, C.moduleInk);
    for (std::size_t i = 0; i < marks.slices.size(); ++i)
    {
        const bool s = (int) i == marks.selectedSlice;
        tag (std::to_string (i + 1), (double) marks.slices[i], h - 8 - 22.5f, 1, 2, s ? C.sel : C.sliceTab, s ? C.selInk : C.ink, 6, 24);
    }
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    if (marks.region)
    {
        if (std::abs (e.position.x - xAtFrame ((double) marks.region->first)) <= 4) drag = Drag::start;
        else if (std::abs (e.position.x - xAtFrame ((double) marks.region->second)) <= 4) drag = Drag::end;
    }
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none || ! marks.region) return;
    const auto f = (std::int64_t) std::llround (frameAtX (e.position.x));
    auto& r = *marks.region;
    if (drag == Drag::start) r.first = juce::jlimit<std::int64_t> (0, r.second - 1, f);
    else r.second = juce::jlimit<std::int64_t> (r.first + 1, pcm ? pcm->frames() : r.first + 1, f);
    if (onRegionChanged) onRegionChanged (r.first, r.second);
    repaint();
}

void WaveformView::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Drag::none && ! e.mouseWasDraggedSinceMouseDown())
    {
        const auto f = (std::int64_t) std::llround (frameAtX (e.position.x));
        marks.playhead = f;
        if (onPlayheadSet) onPlayheadSet (f);
        repaint();
    }
    drag = Drag::none;
}

void WaveformView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    zoomAround (frameAtX (e.position.x), std::pow (2.0, -d.deltaY * 4.0));
}

// ================================================================================================ knob
Knob::Knob (std::string l, juce::Colour a, bool b) : label (std::move (l)), accent (a), bipolar (b) {}

void Knob::setValue (double v, bool notify)
{
    value = juce::jlimit (0.0, 1.0, v);
    if (notify && onChange) onChange (value);
    repaint();
}

void Knob::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const float s = knobSize / 100.f, cx = getWidth() / 2.f, cy = knobSize / 2.f;
    auto arc = [&] (float a0, float a1)
    {
        juce::Path p;
        p.addCentredArc (cx, cy, 42 * s, 42 * s, 0.f, a0 * pi / 180, a1 * pi / 180, true);
        return p;
    };
    const float a0 = -135, a1 = 135, ang = a0 + (a1 - a0) * (float) value, start = bipolar ? 0.f : a0;
    const juce::PathStrokeType stroke (7 * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (C.knobTrack);
    g.strokePath (arc (a0, a1), stroke);
    if (std::abs (ang - start) > 0.01f)
    {
        g.setColour (accent);
        g.strokePath (arc (std::min (start, ang), std::max (start, ang)), stroke);
    }
    g.setColour (C.knobCap);
    g.fillEllipse (cx - 30 * s, cy - 30 * s, 60 * s, 60 * s);
    juce::Path ind;
    ind.startNewSubPath (cx, cy);
    ind.lineTo (cx + 30 * s * std::sin (ang * pi / 180), cy - 30 * s * std::cos (ang * pi / 180));
    g.setColour (C.ink);
    g.strokePath (ind, juce::PathStrokeType (6 * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // label (14 px, ink2) and value (16 px bold, ink), line height 1.3, gap 2
    const float y = knobSize + 2;
    text (g, label, { 0.f, y, (float) getWidth(), 14 * 1.3f }, 14, Weight::regular, C.ink2, juce::Justification::centred);
    text (g, formatValue (value), { 0.f, y + 14 * 1.3f + 2, (float) getWidth(), 16 * 1.3f }, 16, Weight::bold, C.ink, juce::Justification::centred);
}

void Knob::mouseDown (const juce::MouseEvent&) { dragStart = value; }

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    const double sensitivity = e.mods.isShiftDown() ? 1000.0 : 200.0;   // pixels for the full range
    setValue (dragStart - e.getDistanceFromDragStartY() / sensitivity, true);
}

void Knob::mouseDoubleClick (const juce::MouseEvent&) { setValue (defaultValue, true); }

// ================================================================================================ module header
ModuleHeader::ModuleHeader (std::string n, std::string t, juce::Colour c) : number (std::move (n)), title (std::move (t)), colour (c) {}

juce::Rectangle<float> ModuleHeader::powerDotBounds() const { return { getWidth() - 10.f - 17.f, (getHeight() - 17.f) / 2, 17.f, 17.f }; }

void ModuleHeader::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    if (state == StageState::bypassed) g.beginTransparencyLayer (0.62f);   // .mod.byp { opacity: .62 }
    g.setColour (colour);
    g.fillRect (getLocalBounds());
    float x = 10;
    const float h = (float) getHeight();
    // .n badge: min 26 x 22, padding 0 5, radius 5, 14 px bold, background rgba(18,20,24,.18)
    const float bw = std::max (26.f, textWidth (number, 14, Weight::bold) + 10);
    juce::Rectangle<float> badge (x, (h - 22) / 2, bw, 22);
    g.setColour (rgba (18, 20, 24, 0.18f));
    g.fillRoundedRectangle (badge, 5.f);
    text (g, number, badge, 14, Weight::bold, C.moduleInk, juce::Justification::centred);
    x += bw + 8;
    text (g, title, { x, 0.f, getWidth() - x, h }, 16, Weight::bold, C.moduleInk);
    const auto dot = powerDotBounds();
    const std::string word = statusWord (state);
    const float ww = textWidth (word, 14, Weight::bold);
    text (g, word, { dot.getX() - 8 - ww, 0.f, ww + 1, h }, 14, Weight::bold, C.moduleInk, juce::Justification::centredRight);
    // .pw: 17 px circle, 2 px border; filled when on, hollow when bypassed
    g.setColour (C.moduleInk);
    if (state == StageState::on) g.fillEllipse (dot);
    else g.drawEllipse (dot.reduced (1.f), 2.f);
    if (state == StageState::bypassed) g.endTransparencyLayer();
}

void ModuleHeader::mouseUp (const juce::MouseEvent& e)
{
    if (! powerDotBounds().expanded (4).contains (e.position)) return;
    state = state == StageState::on ? StageState::bypassed : StageState::on;
    if (onStateChange) onStateChange (state);
    repaint();
}

// ================================================================================================ segmented control, chip
SegmentedControl::SegmentedControl (std::vector<std::string> o, int s, juce::Colour a, Size z) : options (std::move (o)), selected (s), accent (a), size (z) {}

void SegmentedControl::setSelected (int i, bool notify)
{
    if (i < 0 || i >= (int) options.size()) return;
    selected = i;
    if (notify && onChange) onChange (i);
    repaint();
}

int SegmentedControl::preferredWidth() const
{
    const float px = size == Size::small ? 14.5f : 15.f, pad = size == Size::small ? 9.f : 11.f;
    float w = 2 + 2 + 2;   // border 1 + padding 2 on each side, minus the last gap
    for (std::size_t i = 0; i < options.size(); ++i)
        w += textWidth (options[i], px, (int) i == selected ? Weight::bold : Weight::semibold) + 2 * pad + (i + 1 < options.size() ? 2 : 0);
    return (int) std::ceil (w);
}

juce::Rectangle<float> SegmentedControl::segmentBounds (int i) const
{
    const float px = size == Size::small ? 14.5f : 15.f, pad = size == Size::small ? 9.f : 11.f, h = size == Size::small ? 28.f : 32.f;
    float x = 3;
    for (int k = 0; k < i; ++k) x += textWidth (options[(std::size_t) k], px, k == selected ? Weight::bold : Weight::semibold) + 2 * pad + 2;
    return { x, (getHeight() - h) / 2, textWidth (options[(std::size_t) i], px, i == selected ? Weight::bold : Weight::semibold) + 2 * pad, h };
}

void SegmentedControl::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat();
    g.setColour (C.well);
    g.fillRoundedRectangle (r, 8.f);
    g.setColour (C.line);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.f, 1.f);
    const float px = size == Size::small ? 14.5f : 15.f;
    for (int i = 0; i < (int) options.size(); ++i)
    {
        const auto b = segmentBounds (i);
        const bool on = i == selected;
        if (on) { g.setColour (accent); g.fillRoundedRectangle (b, 6.f); }
        const juce::Colour ink = on ? (accent == C.sel ? C.selInk : C.moduleInk) : C.ink2;
        text (g, options[(std::size_t) i], b, px, on ? Weight::bold : Weight::semibold, ink, juce::Justification::centred);
    }
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) options.size(); ++i)
        if (segmentBounds (i).contains (e.position)) { setSelected (i, true); return; }
}

Chip::Chip (std::string t, Kind k) : text (std::move (t)), kind (k) {}

int Chip::preferredWidth() const { return (int) std::ceil (textWidth (text, 15, Weight::semibold) + 20); }

void Chip::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat();
    juce::Colour bg = C.chipCategoryBg, ink = C.chipCategoryInk;
    if (kind == Kind::tempo) { bg = C.chipTempoBg; ink = C.chipTempoInk; }
    if (kind == Kind::neutral) { bg = C.raised; ink = C.ink; }
    if (kind == Kind::warning) { bg = C.warnBg; ink = C.warnInk; }
    g.setColour (bg);
    g.fillRoundedRectangle (r, r.getHeight() / 2);
    if (kind == Kind::warning) { g.setColour (C.warnBorder); g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() / 2, 1.f); }
    sv::editor::gui::text (g, text, r.reduced (10, 0), 15, Weight::semibold, ink);
}

// ================================================================================================ transport
Transport::Transport() = default;

juce::Rectangle<float> Transport::buttonBounds (int i) const
{
    // .tp: three 46 x 42 buttons, gap 6, then the Follow button filling the rest (height 42)
    const float h = 42;
    if (i < 3) return { i * 52.f, 0.f, 46.f, h };
    return { 156.f, 0.f, juce::jmax (40.f, getWidth() - 156.f), h };
}

void Transport::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    auto button = [&] (juce::Rectangle<float> r, bool on, float radius)
    {
        g.setColour (on ? C.sel : C.raised);
        g.fillRoundedRectangle (r, radius);
        g.setColour (on ? C.sel : C.line);
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.f);
        return on ? C.selInk : C.ink;
    };
    // play (filled triangle, viewBox 20), stop (rounded square), loop (stroked arrows, viewBox 24); icons 20 px
    {
        auto r = buttonBounds (0);
        g.setColour (button (r, playing, 8));
        const auto c = r.getCentre();
        juce::Path p;
        p.addTriangle (c.x - 5, c.y - 7, c.x + 7, c.y, c.x - 5, c.y + 7);
        g.fillPath (p);
    }
    {
        auto r = buttonBounds (1);
        g.setColour (button (r, false, 8));
        g.fillRoundedRectangle (juce::Rectangle<float> (12, 12).withCentre (r.getCentre()), 1.f);
    }
    {
        auto r = buttonBounds (2);
        g.setColour (button (r, looping, 8));
        const auto c = r.getCentre();
        const float k = 20.f / 24.f;
        auto P = [&] (float x, float y) { return juce::Point<float> (c.x + (x - 12) * k, c.y + (y - 12) * k); };
        juce::Path p;
        p.startNewSubPath (P (17, 2)); p.lineTo (P (20, 5)); p.lineTo (P (17, 8));
        p.startNewSubPath (P (4, 11)); p.lineTo (P (4, 9)); p.quadraticTo (P (4, 5), P (8, 5)); p.lineTo (P (20, 5));
        p.startNewSubPath (P (7, 22)); p.lineTo (P (4, 19)); p.lineTo (P (7, 16));
        p.startNewSubPath (P (20, 13)); p.lineTo (P (20, 15)); p.quadraticTo (P (20, 19), P (16, 19)); p.lineTo (P (4, 19));
        g.strokePath (p, juce::PathStrokeType (2.2f * k, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    {
        auto r = buttonBounds (3);   // .btn.sm (radius 7, 15 px semibold)
        const auto ink = button (r, false, 7);
        text (g, following ? "Follow \xe2\x9c\x93" : "Follow", r, 15, Weight::semibold, ink, juce::Justification::centred);
    }
    if (showPosition && getHeight() > 60)
    {
        // .pos: 22 px bold, tabular; small part 15 px ink2 (51 px below the buttons in the mockup)
        const float y = 51;
        const float w1 = textWidth (pos + " ", 22, Weight::bold);
        text (g, pos, { 0.f, y, w1, 28.6f }, 22, Weight::bold, C.ink);
        text (g, posDetail, { w1, y + 3, getWidth() - w1, 28.6f }, 15, Weight::medium, C.ink2);
    }
}

void Transport::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < 4; ++i)
    {
        if (! buttonBounds (i).contains (e.position)) continue;
        if (i == 0) { playing = ! playing; if (onPlay) onPlay (playing); }
        if (i == 1) { playing = false; if (onStop) onStop(); }
        if (i == 2) { looping = ! looping; if (onLoop) onLoop (looping); }
        if (i == 3) { following = ! following; if (onFollow) onFollow (following); }
        repaint();
        return;
    }
}

// ================================================================================================ history, versions
void HistoryList::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    for (int i = 0; i < (int) steps.size(); ++i)
    {
        juce::Rectangle<float> r (0.f, i * 33.f, (float) getWidth(), 31.f);   // min-height 31, gap 2
        const bool current = i == cur, redo = i > cur;
        if (current) { g.setColour (C.sel); g.fillRoundedRectangle (r, 6.f); }
        const juce::Colour ink = current ? C.selInk : redo ? C.ink3 : C.ink;
        auto row = r.reduced (9, 0);
        text (g, std::to_string (i + 1), row.removeFromLeft (20), 13.5f, Weight::regular, current ? C.selInk : C.ink3, juce::Justification::centredRight);
        row.removeFromLeft (9);
        const auto& s = steps[(std::size_t) i];
        float dw = 0;
        if (! s.detail.empty())
        {
            dw = textWidth (s.detail, 14, Weight::regular) + 1;
            text (g, s.detail, row.removeFromRight (dw), 14, Weight::regular, current ? C.selInk : C.ink2, juce::Justification::centredRight);
        }
        const float tw = textWidth (s.title, 15.5f, current ? Weight::bold : Weight::regular);
        text (g, s.title, row, 15.5f, current ? Weight::bold : Weight::regular, ink);
        if (redo)   // the redo step is struck through
        {
            g.setColour (ink);
            g.fillRect (row.getX(), r.getCentreY() + 1, std::min (tw, row.getWidth()), 1.f);
        }
    }
}

void HistoryList::mouseUp (const juce::MouseEvent& e)
{
    const int i = (int) (e.position.y / 33.f);
    if (i >= 0 && i < (int) steps.size() && onStepClicked) onStepClicked (i);
}

void VersionList::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    for (int i = 0; i < (int) versions.size(); ++i)
    {
        juce::Rectangle<float> r (0.f, i * 30.f, (float) getWidth(), 28.f);   // min-height 28, gap 2
        const bool open = i == openIndex;
        if (open) { g.setColour (C.sel); g.drawRoundedRectangle (r.reduced (0.5f), 6.f, 1.f); }
        auto row = r.reduced (8, 0);
        const auto& v = versions[(std::size_t) i];
        const float lw = std::max (24.f, textWidth (v.label, 15, Weight::bold));
        text (g, v.label, row.removeFromLeft (lw), 15, Weight::bold, C.ink);
        row.removeFromLeft (8);
        const float dw = textWidth (v.action, 14, open ? Weight::bold : Weight::regular) + 1;
        text (g, v.action, row.removeFromRight (dw), 14, open ? Weight::bold : Weight::regular, open ? C.chipCategoryInk : C.ink2, juce::Justification::centredRight);
        text (g, v.when, row, 15, Weight::regular, C.ink2);
    }
}

void VersionList::mouseUp (const juce::MouseEvent& e)
{
    const int i = (int) (e.position.y / 30.f);
    if (i >= 0 && i < (int) versions.size() && onVersionClicked) onVersionClicked (i);
}

// ================================================================================================ WAV tile
WavTile::WavTile (std::string f, std::string h, std::string b) : fileName (std::move (f)), hint (std::move (h)), badge (std::move (b)) {}

void WavTile::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat().reduced (1.f);
    juce::Path border;
    border.addRoundedRectangle (r, 9.f);
    juce::Path dashed;
    const float dashes[] = { 6.f, 4.f };
    juce::PathStrokeType (2.f).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (C.sel);
    g.fillPath (dashed);
    // the file icon: 38 x 46, the top-right corner cut (polygon 0 0, 72% 0, 100% 22%, 100% 100%, 0 100%)
    juce::Rectangle<float> ico (11.f, (getHeight() - 46.f) / 2, 38.f, 46.f);
    juce::Path p;
    p.startNewSubPath (ico.getX(), ico.getY());
    p.lineTo (ico.getX() + 0.72f * 38, ico.getY());
    p.lineTo (ico.getRight(), ico.getY() + 0.22f * 46);
    p.lineTo (ico.getRight(), ico.getBottom());
    p.lineTo (ico.getX(), ico.getBottom());
    p.closeSubPath();
    g.setColour (C.sel);
    g.fillPath (p);
    text (g, badge, ico, 13.5f, Weight::bold, C.selInk, juce::Justification::centred);
    const float x = ico.getRight() + 10;
    const float cy = getHeight() / 2.f;
    text (g, fileName, { x, cy - 16 * 1.3f, getWidth() - x - 10, 16 * 1.3f }, 16, Weight::bold, C.ink);
    text (g, hint, { x, cy, getWidth() - x - 10, 14 * 1.3f }, 14, Weight::regular, C.ink2);
}

void WavTile::mouseDrag (const juce::MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 4) return;
    started = true;
    if (! fileToDrag) return;
    if (auto f = fileToDrag())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f->getFullPathName() }, false, this);
}

// ================================================================================================ keyboard
namespace {
bool isBlack (int m) { const int k = ((m % 12) + 12) % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
}

std::string KeyboardView::noteName (int m, bool c3is60)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return std::string (names[((m % 12) + 12) % 12]) + std::to_string ((int) std::floor (m / 12.0) - (c3is60 ? 2 : 1));
}

juce::Rectangle<float> KeyboardView::keyBounds (int m) const
{
    std::vector<int> whites;
    for (int k = layout.from; k <= layout.to; ++k) if (! isBlack (k)) whites.push_back (k);
    const float top = (float) zoneSpace, h = getHeight() - top, ww = getWidth() / (float) whites.size();
    if (! isBlack (m))
    {
        const auto it = std::find (whites.begin(), whites.end(), m);
        return { (float) (it - whites.begin()) * ww, top, ww, h };
    }
    const auto it = std::find (whites.begin(), whites.end(), m - 1);
    return { (float) (it - whites.begin() + 1) * ww - ww * 0.31f, top, ww * 0.62f, h * 0.6f };
}

int KeyboardView::noteAt (juce::Point<float> p) const
{
    for (int m = layout.from; m <= layout.to; ++m) if (isBlack (m) && keyBounds (m).contains (p)) return m;
    for (int m = layout.from; m <= layout.to; ++m) if (! isBlack (m) && keyBounds (m).contains (p)) return m;
    return -1;
}

void KeyboardView::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    auto isOn = [&] (int m) { return std::find (on.begin(), on.end(), m) != on.end() || m == pressed; };
    auto outside = [&] (int m) { return layout.zone && (m < layout.zone->first || m > layout.zone->second); };
    bool first = true;
    for (int m = layout.from; m <= layout.to; ++m)
    {
        if (isBlack (m)) continue;
        auto r = keyBounds (m);
        juce::Path key;
        key.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 3.f, 3.f, false, false, true, true);
        g.setColour (isOn (m) ? C.sel : outside (m) ? C.keyOutOfZone : C.keyWhite);
        g.fillPath (key);
        g.setColour (C.keyWhiteBorder);   // 1 px border, no left border except on the first key
        g.fillRect (r.getRight() - 1, r.getY(), 1.f, r.getHeight());
        g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1.f);
        g.fillRect (r.getX(), r.getY(), r.getWidth(), 1.f);
        if (first) g.fillRect (r.getX(), r.getY(), 1.f, r.getHeight());
        first = false;
        if (m % 12 == 0)
            text (g, noteName (m, layout.c3is60), { r.getX(), r.getBottom() - 5 - 18, r.getWidth(), 18 }, 14, Weight::semibold, C.keyLabel, juce::Justification::centredBottom);
    }
    for (int m = layout.from; m <= layout.to; ++m)
    {
        if (! isBlack (m)) continue;
        auto r = keyBounds (m);
        juce::Path key;
        key.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 3.f, 3.f, false, false, true, true);
        g.setColour (isOn (m) ? C.sel : C.keyBlack);
        g.fillPath (key);
    }
    // root: a 12 px amber dot 5 px below the key top, with a 2 px dark ring
    if (layout.root >= layout.from && layout.root <= layout.to)
    {
        auto r = keyBounds (layout.root);
        juce::Rectangle<float> dot (r.getCentreX() - 6, r.getY() + 5, 12, 12);
        g.setColour (C.keyBlack);
        g.fillEllipse (dot.expanded (2));
        g.setColour (C.amber);
        g.fillEllipse (dot);
    }
    // the zone: a 5 px bar 9 px above the keys over the playable white keys
    if (layout.zone)
    {
        int lo = -1, hi = -1;
        for (int m = layout.from; m <= layout.to; ++m)
            if (! isBlack (m) && m >= layout.zone->first && m <= layout.zone->second) { if (lo < 0) lo = m; hi = m; }
        if (lo >= 0)
        {
            const auto a = keyBounds (lo), b = keyBounds (hi);
            g.setColour (C.sel);
            g.fillRoundedRectangle ({ a.getX(), (float) zoneSpace - 9, b.getRight() - a.getX(), 5.f }, 3.f);
        }
    }
}

void KeyboardView::mouseDown (const juce::MouseEvent& e)
{
    pressed = noteAt (e.position);
    if (pressed >= 0)
    {
        const auto r = keyBounds (pressed);
        const float velocity = juce::jlimit (0.1f, 1.f, (e.position.y - r.getY()) / r.getHeight());   // lower on the key = louder
        if (onNoteOn) onNoteOn (pressed, velocity);
    }
    repaint();
}

void KeyboardView::mouseUp (const juce::MouseEvent&)
{
    if (pressed >= 0 && onNoteOff) onNoteOff (pressed);
    pressed = -1;
    repaint();
}

void MidiInputLine::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const float h = (float) getHeight();
    float x = 0;
    g.setColour (C.sel);
    g.fillEllipse (x, (h - 10) / 2, 10, 10);
    x += 17;
    auto put = [&] (const std::string& s, Weight w, juce::Colour c)
    {
        const float tw = textWidth (s, 15, w);
        text (g, s, { x, 0.f, tw + 1, h }, 15, w, c);
        x += tw;
    };
    put ("MIDI in ", Weight::regular, C.ink2);
    put (dev, Weight::bold, C.ink);
    put (" \xc2\xb7 ch " + std::to_string (ch), Weight::regular, C.ink2);
    x += 7;
    for (bool a : act)   // activity: 7 x 15 bars, radius 2, gap 3
    {
        g.setColour (a ? C.sel : C.raised);
        g.fillRoundedRectangle (x, (h - 15) / 2, 7, 15, 2.f);
        x += 10;
    }
}

} // namespace sv::editor::gui
