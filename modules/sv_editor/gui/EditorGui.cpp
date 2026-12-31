#include "EditorGui.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace sv::editor::gui {

namespace {
juce::Typeface::Ptr faces[4];
float previewTextScale = 1.0f;   // owner item 43 preview only (Theme::setTextScaleForPreview; Stream 3)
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

void Theme::loadFont (int weight, const void* data, std::size_t size)
{
    if (weight >= 0 && weight < 4 && data != nullptr && size > 0) faces[weight] = juce::Typeface::createSystemTypefaceFor (data, size);
}

void Theme::releaseFonts() { for (auto& f : faces) f = nullptr; }

int Theme::loadedFonts()
{
    int n = 0;
    for (const auto& f : faces) n += f != nullptr ? 1 : 0;
    return n;
}

const Colours& Theme::colours() { return colourSet; }

void drawText (juce::Graphics& g, const std::string& s, juce::Rectangle<float> r, float px, Weight w, juce::Colour c, juce::Justification j) { text (g, s, r, px, w, c, j); }
float measureText (const std::string& s, float px, Weight w) { return textWidth (s, px, w); }

juce::Font Theme::font (float px, Weight w)
{
    auto tf = faces[(int) w];
    auto opts = tf != nullptr ? juce::FontOptions().withTypeface (tf) : juce::FontOptions();
    return juce::Font (opts.withPointHeight (px * previewTextScale));
}

void Theme::setTextScaleForPreview (float scale) { previewTextScale = scale > 0 ? scale : 1.0f; }

const char* statusWord (StageState s) { return s == StageState::on ? "On" : s == StageState::off ? "Off" : "Bypassed"; }

// ================================================================================================ waveform
void WaveformView::setSource (std::shared_ptr<const render::SourcePcm> p, std::shared_ptr<const waveform::Levels> l, int firstLevelChannel)
{
    pcm = std::move (p);
    levels = std::move (l);
    levelChannel = firstLevelChannel;
    if (pcm && to <= from) setView (0, (double) pcm->frames());
    repaint();
}

void WaveformView::setView (double f, double t)
{
    if (t <= f) return;
    from = f;
    to = t;
    if (onViewChanged) onViewChanged();
    requestSpectrogram();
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

bool WaveformView::drawsFromLevels (int columns) const
{
    if (! levels || ! pcm || columns <= 0 || levels->frames != pcm->frames()) return false;
    const double span = to - from;
    return span > (double) directFramesBudget && levels->detailAvailable (span / columns);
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
    if (drawsFromLevels (columns))
    {
        levels->envelope (i0, i1, 1, levelChannel + ch, scratch);
        if (scratch.empty() || scratch[0].empty) return { 0.f, 0.f };
        return { scratch[0].min, scratch[0].max };
    }
    samplesRead += i1 - i0;
    float lo = x[(std::size_t) i0], hi = lo;
    for (auto i = i0 + 1; i < i1; ++i) { lo = std::min (lo, x[(std::size_t) i]); hi = std::max (hi, x[(std::size_t) i]); }
    return { lo, hi };
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const float w = (float) getWidth(), h = (float) getHeight();
    if (radiusTop > 0 || radiusBottom > 0)
    {
        juce::Path clip;
        const float r = std::max (radiusTop, radiusBottom);
        clip.addRoundedRectangle (0.f, 0.f, w, h, r, r, radiusTop > 0, radiusTop > 0, radiusBottom > 0, radiusBottom > 0);
        g.reduceClipRegion (clip);
    }
    g.fillAll (C.well);
    samplesRead = 0;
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
    const bool spectro = shown == Display::spectrogram;
    const int lanes = spectro ? (int) spectroChannels.size() : pcm ? (int) pcm->channels.size() : 1;
    const float lh = h / (float) std::max (1, lanes);
    for (int li = 0; li < lanes; ++li)
    {
        if (spectro) paintSpectrogramLane (g, li, { 0.f, li * lh, w, lh });
        else paintLane (g, li, { 0.f, li * lh, w, lh }, scale);
    }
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
    if (! spectro)   // the fade wedges describe the waveform's amplitude; the spectrogram shows the fades in its levels
    {
        fade (marks.fadeIn, false);
        fade (marks.fadeOut, true);
    }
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
    samplesRead += juce::jmax<std::int64_t> (0, i1 - i0 + 1);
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

// ------------------------------------------------------------------------------------------ S-6 spectrogram
void WaveformView::setDisplay (Display d)
{
    if (shown == d) return;
    shown = d;
    requestSpectrogram();
    repaint();
}

void WaveformView::setSpectrogramSide (editor::SpectroSide side, std::vector<int> laneChannels)
{
    if (laneChannels.empty()) laneChannels = { -1 };
    spectroSide = std::move (side);
    spectroChannels = std::move (laneChannels);
    laneShown.clear();   // another side or other lanes: nothing earlier stands in for them
    requestSpectrogram();
    repaint();
}

juce::Colour WaveformView::spectrogramColour (float db)
{
    // the map from the design's tokens: the well (floor), the accent teal, gold, then the ink at the top
    const auto& C = Theme::colours();
    const float u = editor::spectroUnit (db);
    if (u <= 0.0f) return C.well;
    struct Stop { float at; juce::Colour c; };
    const Stop stops[] = { { 0.0f, C.well }, { 0.45f, C.sel.darker (0.6f) }, { 0.7f, C.sel }, { 0.88f, C.gold }, { 1.0f, C.ink } };
    for (std::size_t i = 1; i < sizeof (stops) / sizeof (stops[0]); ++i)
        if (u <= stops[i].at)
            return stops[i - 1].c.interpolatedWith (stops[i].c, (u - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
    return C.ink;
}

float WaveformView::spectrogramY (double hz, double minHz, double maxHz, float laneHeight)
{
    return laneHeight * (1.0f - (float) editor::spectroAxisPosition (hz, minHz, maxHz));
}

std::vector<std::pair<double, std::string>> WaveformView::spectrogramLabels (float laneHeight, double maxHz)
{
    // decades always; 2 and 5 between them when the lane has room for every label (24 px apart at least)
    std::vector<std::pair<double, std::string>> all = { { 50, "50 Hz" }, { 100, "100 Hz" }, { 200, "200 Hz" }, { 500, "500 Hz" }, { 1000, "1 kHz" },
                                                        { 2000, "2 kHz" }, { 5000, "5 kHz" }, { 10000, "10 kHz" }, { 20000, "20 kHz" } };
    std::vector<std::pair<double, std::string>> out;
    const double span = std::log (maxHz / 20.0);
    const bool dense = span > 0 && laneHeight * std::log (2.0) / span >= 24.0 && laneHeight * std::log (2.5) / span >= 24.0;
    for (const auto& [hz, text] : all)
    {
        if (hz >= maxHz * 0.97) continue;   // no label at the very top
        const bool decade = hz == 100 || hz == 1000 || hz == 10000;
        if (decade || dense) out.emplace_back (hz, text);
    }
    return out;
}

void WaveformView::requestSpectrogram()
{
    if (shown != Display::spectrogram || getWidth() <= 0 || getHeight() <= 0 || to <= from) return;
    const int lanes = (int) spectroChannels.size();
    laneRequests.assign ((std::size_t) lanes, {});
    laneKeys.assign ((std::size_t) lanes, {});
    laneShown.resize ((std::size_t) lanes);
    const float lh = (float) getHeight() / (float) lanes;
    for (int i = 0; i < lanes; ++i)
    {
        editor::SpectroRequest r;
        r.viewStart = from;
        r.viewEnd = to;
        r.columns = editor::spectroSizeClass (getWidth(), 64, 2048);              // size classes: small resizes reuse a lane
        r.bands = editor::spectroSizeClass ((int) std::lround (lh / 2), 32, 256);
        r.channel = spectroChannels[(std::size_t) i];
        const auto key = editor::spectroKey (spectroSide, r);
        laneRequests[(std::size_t) i] = r;
        laneKeys[(std::size_t) i] = key;
        if (const auto hit = spectroCache.find (key); hit != spectroCache.end()) { laneShown[(std::size_t) i] = hit->second; continue; }
        if (spectroInFlight.count (key) != 0) continue;
        spectroInFlight.insert (key);
        juce::Component::SafePointer<WaveformView> safe (this);
        auto deliver = [safe, key] (std::shared_ptr<const SpectroImage> image) { if (safe != nullptr) safe->storeSpectrogram (key, std::move (image)); };
        auto job = [side = spectroSide, r, deliver, post = postToMessageThread]
        {
            // off the message thread: the lane, then its image (a software image may be made on any thread)
            auto lane = editor::computeSpectroLane (side, r);
            juce::Image image (juce::Image::ARGB, std::max (1, lane.columns), std::max (1, lane.bands), true, juce::SoftwareImageType());
            {
                juce::Image::BitmapData px (image, juce::Image::BitmapData::writeOnly);
                for (int c = 0; c < lane.columns; ++c)
                    for (int b = 0; b < lane.bands; ++b)
                        px.setPixelColour (c, lane.bands - 1 - b, spectrogramColour (lane.db[(std::size_t) c * (std::size_t) lane.bands + (std::size_t) b]));
            }
            auto result = std::make_shared<const SpectroImage> (SpectroImage { std::move (lane), image });
            if (post) post ([deliver, result] { deliver (result); });
            else deliver (result);
        };
        if (runSpectrogramJob) runSpectrogramJob (std::move (job));
        else job();
    }
}

void WaveformView::storeSpectrogram (const std::string& key, std::shared_ptr<const SpectroImage> image)
{
    spectroInFlight.erase (key);
    if (spectroCache.count (key) == 0)
    {
        spectroCache[key] = image;
        spectroOrder.push_back (key);
        while (spectroOrder.size() > spectroCacheSize) { spectroCache.erase (spectroOrder.front()); spectroOrder.pop_front(); }
    }
    for (std::size_t i = 0; i < laneKeys.size(); ++i)
        if (laneKeys[i] == key) laneShown[i] = image;
    repaint();
}

bool WaveformView::spectrogramReady() const
{
    if (shown != Display::spectrogram || laneKeys.empty()) return false;
    for (std::size_t i = 0; i < laneKeys.size(); ++i)
        if (i >= laneShown.size() || laneShown[i] == nullptr || spectroCache.count (laneKeys[i]) == 0 || spectroCache.at (laneKeys[i]) != laneShown[i]) return false;
    return true;
}

editor::SpectroRequest WaveformView::spectrogramRequest (int lane) const
{
    return lane >= 0 && (std::size_t) lane < laneRequests.size() ? laneRequests[(std::size_t) lane] : editor::SpectroRequest {};
}

const editor::SpectroLane* WaveformView::spectrogramLane (int lane) const
{
    return lane >= 0 && (std::size_t) lane < laneShown.size() && laneShown[(std::size_t) lane] ? &laneShown[(std::size_t) lane]->lane : nullptr;
}

void WaveformView::paintSpectrogramLane (juce::Graphics& g, int li, juce::Rectangle<float> r)
{
    const auto& C = Theme::colours();
    g.setColour (C.well);
    g.fillRect (r);
    const auto image = (std::size_t) li < laneShown.size() ? laneShown[(std::size_t) li] : nullptr;
    if (image && image->lane.columns > 0 && image->lane.viewEnd > image->lane.viewStart)
    {
        // the lane's own view mapped onto the current one: exact when ready, stretched or shifted until then
        const float x0 = xAtFrame (image->lane.viewStart), x1 = xAtFrame (image->lane.viewEnd);
        juce::Graphics::ScopedSaveState keep (g);
        g.reduceClipRegion (r.toNearestInt());
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImage (image->image, (int) std::floor (x0), (int) std::floor (r.getY()), std::max (1, (int) std::ceil (x1 - x0)), (int) std::ceil (r.getHeight()),
                     0, 0, image->image.getWidth(), image->image.getHeight());
    }
    else if (spectroSide.pcm == nullptr)
    {
        // A · Processed while its render is being made (or when there is none): the floor and why
        drawText (g, "Processed render not ready yet", r.reduced (12), spectrogramLabelPx, Weight::semibold, C.ink3, juce::Justification::centred);
    }
    if (li > 0) { g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (0.f, std::round (r.getY()), r.getWidth(), 1.f); }
    // the frequency axis on the right: faint lines and labels at the design's largest ruler size, on backplates
    const double maxHz = spectroSide.pcm ? spectroSide.pcm->sampleRate / 2.0 : (pcm ? pcm->sampleRate / 2.0 : 22050.0);
    for (const auto& [hz, label] : spectrogramLabels (r.getHeight(), maxHz))
    {
        const float y = r.getY() + spectrogramY (hz, 20.0, maxHz, r.getHeight());
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.fillRect (0.f, std::round (y), r.getWidth(), 1.f);
        const float tw = textWidth (label, spectrogramLabelPx, Weight::semibold) + 12, th = spectrogramLabelPx * 1.3f + 4;
        juce::Rectangle<float> box (r.getRight() - 8 - tw, juce::jlimit (r.getY() + 2, r.getBottom() - th - 2, y - th / 2), tw, th);
        g.setColour (C.labelBackplate);
        g.fillRoundedRectangle (box, 4.f);
        text (g, label, box, spectrogramLabelPx, Weight::semibold, C.ink, juce::Justification::centred);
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
        std::vector<std::string> names = marks.laneNames;
        if (names.empty() && pcm->channels.size() == 2) names = { "L", "R" };
        for (std::size_t li = 0; li < pcm->channels.size() && li < names.size(); ++li)
        {
            const std::string& name = names[li];
            const float tw = textWidth (name, 14, Weight::bold) + 12;
            juce::Rectangle<float> r (8, li * lh + 6, tw, 14 * 1.3f + 4);
            g.setColour (C.labelBackplate);
            g.fillRoundedRectangle (r, 4.f);
            text (g, name, r, 14, Weight::bold, C.ink2, juce::Justification::centred);
        }
    }
    if (marks.region)
        for (const auto kind : { Handle::Kind::start, Handle::Kind::end })   // white tabs; the accent while the pointer is on one or drags it
        {
            const Handle hd { kind, -1 };
            const auto r = handleBounds (hd);
            const bool hot = hover == hd || drag == hd;
            g.setColour (hot ? C.sel : C.ink);
            g.fillRoundedRectangle (r, 4.f);
            text (g, handleText (hd), r, 14.5f, Weight::bold, hot ? C.selInk : C.panel, juce::Justification::centred);
        }
    if (marks.loop)
    {
        tag ("Loop", (double) marks.loop->first, 9, 1, 3, C.amber, C.moduleInk);
        tag ("Loop end", (double) marks.loop->second, 9, -1, -3, C.amber, C.moduleInk);
    }
    if (marks.fadeOut) tag (marks.fadeOutLabel, (double) marks.fadeOut->second, h - 40 - 22.5f, -1, -4, C.coral, C.badgeInk);
    if (marks.playhead) tag ("\xe2\x96\xb6", (double) *marks.playhead, 34, 0, 0, C.amber, C.moduleInk);
    // slice numbers: where they would run into each other only the selected one and those with room are drawn
    float free = -1e9f;
    const auto chosen = handleBounds ({ Handle::Kind::slice, marks.selectedSlice });
    auto sliceTab = [&] (int i, juce::Rectangle<float> r)
    {
        const Handle hd { Handle::Kind::slice, i };
        const bool on = i == marks.selectedSlice, hot = hover == hd || drag == hd;
        g.setColour (on || hot ? C.sel : C.sliceTab);
        g.fillRoundedRectangle (r, 4.f);
        text (g, handleText (hd), r, 14.5f, Weight::bold, on || hot ? C.selInk : C.ink, juce::Justification::centred);
        if (hot) { g.setColour (C.ink); g.drawRoundedRectangle (r.reduced (0.5f), 4.f, 1.f); }
    };
    for (int i = 0; i < (int) marks.slices.size(); ++i)
    {
        const auto r = handleBounds ({ Handle::Kind::slice, i });
        if (r.isEmpty() || i == marks.selectedSlice || r.getX() < free || (! chosen.isEmpty() && r.intersects (chosen))) continue;
        sliceTab (i, r);
        free = r.getRight() + 1;
    }
    if (! chosen.isEmpty()) sliceTab (marks.selectedSlice, chosen);
}

// ---------------------------------------------------------------------------------------------- handles
std::int64_t WaveformView::handleFrame (Handle hd) const
{
    if (hd.kind == Handle::Kind::start && marks.region) return marks.region->first;
    if (hd.kind == Handle::Kind::end && marks.region) return marks.region->second;
    if (hd.kind == Handle::Kind::slice && hd.slice >= 0 && hd.slice < (int) marks.slices.size()) return marks.slices[(std::size_t) hd.slice];
    return 0;
}

std::string WaveformView::handleText (Handle hd) const
{
    if (hd.kind == Handle::Kind::slice) return std::to_string (hd.slice + 1);
    const std::string name = hd.kind == Handle::Kind::start ? "Start" : "End";
    const double x = xAtFrameExact ((double) handleFrame (hd));
    return x < 0 ? "\xe2\x80\xb9 " + name : x > getWidth() ? name + " \xe2\x80\xba" : name;   // the line is out of view on that side
}

juce::Rectangle<float> WaveformView::handleBounds (Handle hd) const
{
    const float w = (float) getWidth(), h = (float) getHeight(), th = 14.5f + 8;
    if (hd.kind == Handle::Kind::slice)
    {
        if (hd.slice < 0 || hd.slice >= (int) marks.slices.size()) return {};
        const double f = (double) marks.slices[(std::size_t) hd.slice];
        if (f < from || f > to) return {};
        const float tw = std::max (24.f, textWidth (handleText (hd), 14.5f, Weight::bold) + 12);
        return { std::min (xAtFrame (f) + 2, std::max (0.f, w - tw)), h - 8 - 22.5f, tw, th };
    }
    if (hd.kind == Handle::Kind::none || ! marks.region) return {};
    auto place = [&] (Handle k)
    {
        const float tw = textWidth (handleText (k), 14.5f, Weight::bold) + 14, x = (float) juce::jlimit (-1e6, 1e6, xAtFrameExact ((double) handleFrame (k)));
        // beside the line, outside the region, as the design draws them; inside it where that would leave the view
        float left = k.kind == Handle::Kind::start ? x - 3 - tw : x + 3;
        if (k.kind == Handle::Kind::start && left < 0) left = x + 3;
        if (k.kind == Handle::Kind::end && left + tw > w) left = x - 3 - tw;
        // in the middle; in a view lower than 72 px higher up, so that a second row is still inside it (D-74: the lowest editor's waveform has 60)
        return juce::Rectangle<float> (juce::jlimit (0.f, std::max (0.f, w - tw), left), std::max (0.f, std::min (h / 2 - 13, h - 2 * th - 4)), tw, th);
    };
    auto r = place (hd);
    // a region narrower than its two tabs: End goes one row down, so that each can be taken hold of
    if (hd.kind == Handle::Kind::end && r.expanded (2, 0).intersects (place ({ Handle::Kind::start, -1 }))) r.translate (0, th + 4);
    return r;
}

WaveformView::Handle WaveformView::handleAt (juce::Point<float> p) const
{
    const Handle start { Handle::Kind::start, -1 }, end { Handle::Kind::end, -1 };
    // the tabs first (the one under the pointer before one that is only near it), then the lines
    for (const float margin : { 0.f, handleMargin })
    {
        for (const auto& hd : { start, end })
            if (const auto r = handleBounds (hd); ! r.isEmpty() && r.expanded (margin).contains (p)) return hd;
        if (const Handle chosen { Handle::Kind::slice, marks.selectedSlice }; ! handleBounds (chosen).isEmpty() && handleBounds (chosen).expanded (margin).contains (p)) return chosen;
        for (int i = 0; i < (int) marks.slices.size(); ++i)
            if (const auto r = handleBounds ({ Handle::Kind::slice, i }); ! r.isEmpty() && r.expanded (margin).contains (p)) return { Handle::Kind::slice, i };
    }
    Handle best;
    double near = handleMargin + 1e-6;
    auto line = [&] (Handle hd)
    {
        const double d = std::abs (p.x - xAtFrameExact ((double) handleFrame (hd)));
        if (d < near) { near = d; best = hd; }
    };
    if (marks.region) { line (start); line (end); }
    for (int i = 1; i < (int) marks.slices.size(); ++i) line ({ Handle::Kind::slice, i });   // the first slice's line is Start's
    return best;
}

std::int64_t WaveformView::snappedTo (double frame) const
{
    const std::int64_t last = pcm ? pcm->frames() : (std::int64_t) 1 << 62;
    const auto f = juce::jlimit<std::int64_t> (0, last, (std::int64_t) std::llround (juce::jlimit (0.0, (double) last, frame)));
    if (f == 0 || f == last) return f;   // the sample's own ends are always reachable, whatever Snap would choose
    return snapFrame ? snapFrame (f) : f;
}

void WaveformView::mouseMove (const juce::MouseEvent& e)
{
    const auto hd = handleAt (e.position);
    if (hd == hover) return;
    hover = hd;
    const bool moves = hd.kind != Handle::Kind::none;
    setMouseCursor (moves ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void WaveformView::mouseExit (const juce::MouseEvent&)
{
    if (hover.kind == Handle::Kind::none) return;
    hover = {};
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

void WaveformView::mouseDown (const juce::MouseEvent& e)
{
    drag = handleAt (e.position);
    dragMoved = false;
    menuPress = e.mods.isPopupMenu();
    if (menuPress)
    {
        const auto hd = drag;
        drag = {};
        if (hd.kind == Handle::Kind::slice && onSliceMenu) onSliceMenu (hd.slice);
        return;
    }
    if (drag.kind == Handle::Kind::slice)
    {
        if (onSliceSelected) onSliceSelected (drag.slice);
        if (drag.slice == 0) drag = { Handle::Kind::start, -1 };   // the first slice starts where the region does
    }
    if (drag.kind == Handle::Kind::none) return;
    dragFrom = handleFrame (drag);
    // where it was taken hold of stays under the pointer; a tab held at the view's edge brings its marker to the pointer
    const double x = xAtFrameExact ((double) dragFrom);
    grabOffset = x >= 0 && x <= getWidth() ? e.position.x - x : 0.0;
    repaint();
}

void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag.kind == Handle::Kind::none || menuPress) return;
    if (! dragMoved && std::abs (e.getDistanceFromDragStartX()) < 2) return;   // a click moves nothing
    dragMoved = true;
    const auto f = snappedTo (frameAtXExact ((double) e.position.x - grabOffset));
    if (drag.kind == Handle::Kind::slice)
    {
        const auto i = (std::size_t) drag.slice;
        if (i >= marks.slices.size()) return;
        // between its neighbours: a marker keeps its number while it is moved
        const auto low = marks.slices[i - 1] + 1, high = (i + 1 < marks.slices.size() ? marks.slices[i + 1] : marks.sliceEnd) - 1;
        if (low > high) return;
        const auto to2 = juce::jlimit (low, high, f);
        if (to2 == marks.slices[i]) return;
        marks.slices[i] = to2;
        if (onSliceMoved) onSliceMoved (drag.slice, dragFrom, to2);
        repaint();
        return;
    }
    if (! marks.region) return;
    auto& r = *marks.region;
    if (drag.kind == Handle::Kind::start) r.first = juce::jlimit<std::int64_t> (0, r.second - 1, f);
    else r.second = juce::jlimit<std::int64_t> (r.first + 1, pcm ? pcm->frames() : r.first + 1, f);
    if (onRegionChanged) onRegionChanged (r.first, r.second);
    repaint();
}

void WaveformView::mouseUp (const juce::MouseEvent& e)
{
    if (menuPress) { menuPress = false; return; }
    if (drag.kind == Handle::Kind::none && ! e.mouseWasDraggedSinceMouseDown())
    {
        const auto f = (std::int64_t) std::llround (frameAtX (e.position.x));
        marks.playhead = f;
        if (onPlayheadSet) onPlayheadSet (f);
        repaint();
    }
    const auto ended = drag;   // the gesture ends here
    drag = {};
    if (ended.kind == Handle::Kind::slice) { if (dragMoved && onSliceDragEnded) onSliceDragEnded(); }
    else if (ended.kind != Handle::Kind::none && onRegionDragEnded) onRegionDragEnded();
    repaint();
}

void WaveformView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || handleAt (e.position).kind != Handle::Kind::none) return;   // on a marker there is one already
    if (onSliceAdd) onSliceAdd ((std::int64_t) std::llround (frameAtX (e.position.x)));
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

void ModuleHeader::setUnavailable (std::string reason)
{
    unavailable = std::move (reason);
    setTooltip (juce::String::fromUTF8 (unavailable.c_str()));
    repaint();
}

void ModuleHeader::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const bool dim = state == StageState::bypassed || ! unavailable.empty();
    if (dim) g.beginTransparencyLayer (0.62f);   // .mod.byp { opacity: .62 }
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
    if (collapsed)   // not drawn in the mockups (nothing is collapsed there): a chevron marks a collapsed module
    {
        juce::Path chev;
        chev.startNewSubPath (x + 1, h / 2 - 5); chev.lineTo (x + 6, h / 2); chev.lineTo (x + 1, h / 2 + 5);
        g.setColour (C.moduleInk);
        g.strokePath (chev, juce::PathStrokeType (2.f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        x += 14;
    }
    text (g, title, { x, 0.f, getWidth() - x, h }, 16, Weight::bold, C.moduleInk);
    if (! hint.empty())   // .hs without a power dot: 14 px bold, right
    {
        const float ww = textWidth (hint, 14, Weight::bold);
        text (g, hint, { getWidth() - 10 - ww - 1, 0.f, ww + 1, h }, 14, Weight::bold, C.moduleInk, juce::Justification::centredRight);
        if (dim) g.endTransparencyLayer();
        return;
    }
    const auto dot = powerDotBounds();
    const std::string word = unavailable.empty() ? statusWord (state) : "Unavailable";
    const float ww = textWidth (word, 14, Weight::bold);
    text (g, word, { dot.getX() - 8 - ww, 0.f, ww + 1, h }, 14, Weight::bold, C.moduleInk, juce::Justification::centredRight);
    // .pw: 17 px circle, 2 px border; filled when on, hollow when bypassed
    g.setColour (C.moduleInk);
    if (state == StageState::on && unavailable.empty()) g.fillEllipse (dot);
    else g.drawEllipse (dot.reduced (1.f), 2.f);
    if (dim) g.endTransparencyLayer();
}

void ModuleHeader::mouseUp (const juce::MouseEvent& e)
{
    if (! hint.empty() || ! powerDotBounds().expanded (4).contains (e.position))
    {
        if (onHeaderClicked) onHeaderClicked (e.position);
        return;
    }
    if (! unavailable.empty()) return;
    state = state == StageState::on ? StageState::bypassed : StageState::on;
    if (onStateChange) onStateChange (state);
    repaint();
}

// ================================================================================================ segmented control, chip
SegmentedControl::SegmentedControl (std::vector<std::string> o, int s, juce::Colour a, Size z) : options (std::move (o)), selected (s), accent (a), size (z) {}

void SegmentedControl::setUnavailable (int i, std::string reason)
{
    if (i < 0 || i >= (int) options.size()) return;
    reasons.resize (options.size());
    reasons[(std::size_t) i] = std::move (reason);
    repaint();
}

bool SegmentedControl::isAvailable (int i) const { return reasonFor (i).empty(); }

std::string SegmentedControl::reasonFor (int i) const
{
    return i >= 0 && (std::size_t) i < reasons.size() ? reasons[(std::size_t) i] : std::string();
}

juce::String SegmentedControl::getTooltip()
{
    const auto p = getMouseXYRelative().toFloat();
    for (int i = 0; i < (int) options.size(); ++i)
        if (segmentBounds (i).contains (p)) return juce::String::fromUTF8 (reasonFor (i).c_str());
    return {};
}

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
    if (stretch)
    {
        const float n = (float) options.size(), each = (getWidth() - 6 - 2 * (n - 1)) / n;
        return { 3 + i * (each + 2), (getHeight() - h) / 2, each, h };
    }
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
        const bool on = i == selected, available = isAvailable (i);
        if (on && available) { g.setColour (accent); g.fillRoundedRectangle (b, 6.f); }
        if (on && ! available)   // requested by the recipe but refused: warning colours
        {
            g.setColour (C.warnBg);
            g.fillRoundedRectangle (b, 6.f);
            g.setColour (C.warnBorder);
            g.drawRoundedRectangle (b.reduced (0.5f), 6.f, 1.f);
        }
        juce::Colour ink = on ? (accent == C.sel ? C.selInk : C.moduleInk) : C.ink2;
        if (! available) ink = on ? C.warnInk : C.ink3.withAlpha (0.55f);
        text (g, options[(std::size_t) i], b, px, on ? Weight::bold : Weight::semibold, ink, juce::Justification::centred);
    }
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) options.size(); ++i)
        if (segmentBounds (i).contains (e.position)) { if (isAvailable (i)) setSelected (i, true); return; }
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

juce::String Transport::getTooltip()
{
    const auto p = getMouseXYRelative().toFloat();
    if (buttonBounds (0).contains (p)) return playing ? "Playing. Click to stop." : "Play";
    if (buttonBounds (1).contains (p)) return "Stop";
    if (buttonBounds (2).contains (p))
        return looping ? "Repeat playback is on: what you hear starts again when it ends. This does not change the sample; the sample's own loop is stage 7, Loop."
                       : "Repeat playback is off: what you hear plays once. This does not change the sample; the sample's own loop is stage 7, Loop.";
    return {};
}

void Transport::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < 4; ++i)
    {
        if (! buttonBounds (i).contains (e.position)) continue;
        // Play and Repeat ask; the host answers with setPlaying and setLooping when it is so (SV-BETA-019, 021)
        if (i == 0 && onPlay) onPlay (! playing);
        if (i == 1 && onStop) onStop();
        if (i == 2 && onLoop) onLoop (! looping);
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
        juce::Rectangle<float> r (0.f, i * (rowHeight + 2.f), (float) getWidth(), (float) rowHeight);   // min-height, gap 2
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
            const Weight dwt = current ? Weight::bold : Weight::regular;   // li.cur { font-weight: 700 } reaches .d
            dw = textWidth (s.detail, 14, dwt) + 1;
            text (g, s.detail, row.removeFromRight (dw), 14, dwt, current ? C.selInk : C.ink2, juce::Justification::centredRight);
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
    const int i = (int) (e.position.y / (rowHeight + 2.f));
    if (i >= 0 && i < (int) steps.size() && onStepClicked) onStepClicked (i);
}

void VersionList::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    for (int i = 0; i < (int) versions.size(); ++i)
    {
        juce::Rectangle<float> r (0.f, i * (rowHeight + 2.f), (float) getWidth(), (float) rowHeight);   // min-height, gap 2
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
    const int i = (int) (e.position.y / (rowHeight + 2.f));
    if (i >= 0 && i < (int) versions.size() && onVersionClicked) onVersionClicked (i);
}

// ================================================================================================ WAV tile
WavTile::WavTile (std::string f, std::string h, std::string b) : fileName (std::move (f)), hint (std::move (h)), badge (std::move (b)) {}

void WavTile::setUnavailable (std::string reason)
{
    unavailable = std::move (reason);
    setTooltip (juce::String::fromUTF8 (unavailable.c_str()));
    repaint();
}

void WavTile::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const auto r = getLocalBounds().toFloat().reduced (1.f);
    if (! unavailable.empty()) g.beginTransparencyLayer (0.4f);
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
    if (! unavailable.empty()) g.endTransparencyLayer();
}

void WavTile::mouseDrag (const juce::MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 4 || ! unavailable.empty()) return;
    started = true;
    if (internalDrag && internalDrag()) return;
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
    const float top = keysTop, h = getHeight() - top, ww = getWidth() / (float) whites.size();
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
    auto isSlice = [&] (int m) { return layout.slices && m >= layout.slices->first && m < layout.slices->first + layout.slices->second; };
    bool first = true;
    for (int m = layout.from; m <= layout.to; ++m)
    {
        if (isBlack (m)) continue;
        auto r = keyBounds (m);
        juce::Path key;
        key.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 3.f, 3.f, false, false, true, true);
        g.setColour (isOn (m) ? C.sel : isSlice (m) ? C.sliceKeyWhite : outside (m) ? C.keyOutOfZone : C.keyWhite);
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
        g.setColour (isOn (m) ? C.sel : isSlice (m) ? C.sliceKeyBlack : C.keyBlack);
        g.fillPath (key);
    }
    // slice numbers above the keys (.knum: 14 px bold, 27 px above the key tops; the one playing in the accent)
    if (layout.slices)
        for (int m = layout.slices->first; m < layout.slices->first + layout.slices->second && m <= layout.to; ++m)
        {
            if (m < layout.from) continue;
            const auto r = keyBounds (m);
            const std::string n = std::to_string (m - layout.slices->first + 1);
            juce::Rectangle<float> box (r.getCentreX() - 10, keysTop - 27, 20, 18);
            if (isOn (m)) { g.setColour (C.sel); g.fillRoundedRectangle (box, 4.f); }
            text (g, n, box, 14, Weight::bold, isOn (m) ? C.selInk : C.chipCategoryInk, juce::Justification::centred);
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
            g.fillRoundedRectangle ({ a.getX(), keysTop - 9, b.getRight() - a.getX(), 5.f }, 3.f);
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

// ================================================================================================ button, toggle, slider
UiButton::UiButton (std::string t, Style s, std::string k) : text (std::move (t)), shortcut (std::move (k)), style (s) {}

void UiButton::setUnavailable (std::string r)
{
    reason = std::move (r);
    setTooltip (juce::String::fromUTF8 (reason.c_str()));
    repaint();
}

float UiButton::preferredWidthExact() const
{
    const bool sm = style == Style::small || style == Style::smallAccent;
    const float px = sm ? 15.f : 16.f, pad = sm ? 10.f : 14.f;
    const Weight w = style == Style::primary ? Weight::bold : Weight::semibold;
    float wd = textWidth (drawn(), px, w) + 2 * pad + 2;
    if ((shortcutShown && ! shortcut.empty())) wd += 8 + textWidth (shortcut, 13.5f, Weight::semibold);
    return wd;
}

void UiButton::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    const bool sm = style == Style::small || style == Style::smallAccent;
    const auto r = getLocalBounds().toFloat();
    const float radius = sm ? 7.f : 8.f, px = sm ? 15.f : 16.f;
    if (! reason.empty()) g.beginTransparencyLayer (0.4f);
    juce::Colour bg = C.raised, border = C.line, ink = C.ink, kInk = C.ink3;
    if (style == Style::primary) { bg = C.sel; border = C.sel; ink = C.selInk; kInk = C.primaryShortcut; }
    if (style == Style::smallAccent) { border = C.sel; ink = C.chipCategoryInk; }
    if (style != Style::ghost) { g.setColour (bg); g.fillRoundedRectangle (r, radius); }
    g.setColour (border);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.f);
    const Weight w = style == Style::primary ? Weight::bold : Weight::semibold;
    const float tw = textWidth (drawn(), px, w), kw = ! shortcutShown || shortcut.empty() ? 0.f : 8 + textWidth (shortcut, 13.5f, Weight::semibold);
    const float x = r.getCentreX() - (tw + kw) / 2;
    sv::editor::gui::text (g, drawn(), { x, 0.f, tw + 1, r.getHeight() }, px, w, ink);
    if ((shortcutShown && ! shortcut.empty())) sv::editor::gui::text (g, shortcut, { x + tw + 8, 0.f, kw, r.getHeight() }, 13.5f, Weight::semibold, kInk);
    if (! reason.empty()) g.endTransparencyLayer();
}

void UiButton::mouseUp (const juce::MouseEvent& e)
{
    if (reason.empty() && getLocalBounds().toFloat().contains (e.position) && onClick) onClick();
}

Toggle::Toggle (std::string l, bool o) : label (std::move (l)), on (o) {}

void Toggle::setOn (bool b, bool notify)
{
    on = b;
    if (notify && onChange) onChange (on);
    repaint();
}

void Toggle::setUnavailable (std::string r)
{
    reason = std::move (r);
    setTooltip (juce::String::fromUTF8 (reason.c_str()));
    repaint();
}

int Toggle::preferredWidth() const { return (int) std::ceil (36 + 8 + textWidth (label, 15, Weight::regular)); }

void Toggle::paint (juce::Graphics& g)
{
    const auto& C = Theme::colours();
    if (! reason.empty()) g.beginTransparencyLayer (0.4f);
    const float h = (float) getHeight();
    juce::Rectangle<float> sw (0, (h - 20) / 2, 36, 20);   // .tog i: 36 x 20, radius 10; knob 14 px, 3 px in
    g.setColour (on ? C.sel : C.knobTrack);
    g.fillRoundedRectangle (sw, 10.f);
    g.setColour (on ? C.selInk : C.ink2);
    g.fillEllipse (sw.getX() + (on ? 19.f : 3.f), sw.getY() + 3, 14, 14);
    sv::editor::gui::text (g, label, { 44.f, 0.f, getWidth() - 44.f, h }, 15, Weight::regular, C.ink2);
    if (! reason.empty()) g.endTransparencyLayer();
}

void Toggle::mouseUp (const juce::MouseEvent& e)
{
    if (reason.empty() && getLocalBounds().toFloat().contains (e.position)) setOn (! on, true);
}

void SliderBar::setValue (double v, bool notify)
{
    value = juce::jlimit (0.0, 1.0, v);
    if (notify && onChange) onChange (value);
    repaint();
}

void SliderBar::paint (juce::Graphics& g)
{
    // the track is inset 12 px on each side so the thumb (18 px, a 3 px accent ring) is never clipped
    const auto& C = Theme::colours();
    const float w = getWidth() - 24.f, cy = getHeight() / 2.f;
    g.setColour (C.knobTrack);
    g.fillRoundedRectangle (12, cy - 3, w, 6, 3.f);
    g.setColour (C.sel);
    g.fillRoundedRectangle (12, cy - 3, (float) (w * value), 6, 3.f);
    const float x = 12 + (float) (w * value);
    g.setColour (C.sel);
    g.fillEllipse (x - 12, cy - 12, 24, 24);
    g.setColour (C.ink);
    g.fillEllipse (x - 9, cy - 9, 18, 18);
}

void SliderBar::mouseDown (const juce::MouseEvent& e) { setValue ((e.position.x - 12) / juce::jmax (1.f, getWidth() - 24.f), true); }
void SliderBar::mouseDrag (const juce::MouseEvent& e) { setValue ((e.position.x - 12) / juce::jmax (1.f, getWidth() - 24.f), true); }

namespace { std::string midiChannelText (int ch) { return ch > 0 ? "\xc2\xb7 ch " + std::to_string (ch) : std::string ("\xc2\xb7 all ch"); } }

float MidiInputLine::preferredWidth() const
{
    return 17 + textWidth ("MIDI in", 15, Weight::regular) + 7 + textWidth (dev, 15, Weight::bold) + 7
           + textWidth (midiChannelText (ch), 15, Weight::regular) + 7 + 10.f * (float) act.size() - 3;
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
    // .midi is inline-flex with gap 7: its text runs are flex items, so the spaces at their edges collapse
    put ("MIDI in", Weight::regular, C.ink2);
    x += 7;
    put (dev, Weight::bold, C.ink);
    x += 7;
    put (midiChannelText (ch), Weight::regular, C.ink2);
    x += 7;
    for (bool a : act)   // activity: 7 x 15 bars, radius 2, gap 3
    {
        g.setColour (a ? C.sel : C.raised);
        g.fillRoundedRectangle (x, (h - 15) / 2, 7, 15, 2.f);
        x += 10;
    }
}

} // namespace sv::editor::gui
