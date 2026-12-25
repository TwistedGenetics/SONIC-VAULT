#include "Widgets.h"
#include <algorithm>
#include <cmath>

namespace sv::gui {

float textWidth (const juce::Font& f, const juce::String& s)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, 0, 0);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

void drawWaveBars (juce::Graphics& g, juce::Rectangle<float> a, const audio::OverviewPeaks* p, juce::Colour wave, juce::Colour mid)
{
    const float cy = a.getCentreY();
    g.setColour (mid);
    g.fillRect (a.getX(), std::round (cy), a.getWidth(), 1.0f);
    if (p == nullptr || p->columns() == 0) return;
    const int n = std::max (8, (int) (a.getWidth() / 4.0f));
    const float bw = a.getWidth() / (float) n, amp = a.getHeight() * 0.46f;
    g.setColour (wave);
    for (int x = 0; x < n; ++x)
    {
        const int c0 = x * p->columns() / n, c1 = std::max (c0 + 1, (x + 1) * p->columns() / n);
        int lo = 0, hi = 0;
        for (int c = c0; c < c1 && c < p->columns(); ++c) { lo = std::min (lo, (int) p->minv[(size_t) c]); hi = std::max (hi, (int) p->maxv[(size_t) c]); }
        const float bh = std::max (1.0f, (float) (hi - lo) / 127.0f * amp);
        g.fillRect (a.getX() + (float) x * bw + 0.5f, cy - bh / 2.0f, std::max (1.0f, bw - 1.5f), bh);
    }
}

void drawWaveFilled (juce::Graphics& g, juce::Rectangle<float> a, const audio::OverviewPeaks* p, juce::Colour wave, juce::Colour mid,
                     float playhead, juce::Colour playColour)
{
    const float cy = a.getCentreY(), amp = a.getHeight() * 0.46f;
    g.setColour (mid);
    g.fillRect (a.getX(), std::round (cy), a.getWidth(), 1.0f);
    if (p != nullptr && p->columns() > 0)
    {
        const int w = (int) a.getWidth();
        g.setColour (wave);
        for (int x = 0; x < w; ++x)
        {
            const int c0 = x * p->columns() / w, c1 = std::max (c0 + 1, (x + 1) * p->columns() / w);
            int lo = 127, hi = -127;
            for (int c = c0; c < c1 && c < p->columns(); ++c) { lo = std::min (lo, (int) p->minv[(size_t) c]); hi = std::max (hi, (int) p->maxv[(size_t) c]); }
            const float top = cy - (float) hi / 127.0f * amp, bottom = cy - (float) lo / 127.0f * amp;
            g.fillRect (a.getX() + (float) x, top, 1.3f, std::max (1.0f, bottom - top));
        }
    }
    if (playhead >= 0.0f && playhead <= 1.0f)
    {
        g.setColour (playColour);
        g.fillRect (a.getX() + playhead * a.getWidth() - 1.0f, a.getY(), 2.0f, a.getHeight());
    }
}

juce::TextLayout waveNoteLayout (const juce::String& note, float width, juce::Colour colour)
{
    juce::AttributedString s;
    s.setJustification (juce::Justification::horizontallyCentred);
    s.append (note, theme().font (F::secondary), colour);
    juce::TextLayout l;
    l.createLayout (s, width);
    return l;
}

void drawWaveform (juce::Graphics& g, juce::Rectangle<float> a, const waveform::Levels* L, WaveDetail detail, juce::Colour wave, juce::Colour mid,
                   float playhead, juce::Colour playColour, const juce::String& note, juce::Colour noteColour)
{
    const float scale = std::max (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const float px = 1.0f / scale;                                           // one device pixel
    // Align to device pixels so each column is exactly one device pixel wide (no blurred seams).
    const float x0 = std::round (a.getX() * scale) / scale, x1 = std::round (a.getRight() * scale) / scale;
    const int columns = std::max (1, (int) std::lround ((x1 - x0) * scale));
    const int channels = L ? L->channels : 1;
    const bool perChannel = L && detail != WaveDetail::thumbnail && channels > 1 && channels <= 8
                            && a.getHeight() / (float) channels >= (detail == WaveDetail::large ? 24.0f : 22.0f);
    const int lanes = perChannel ? channels : 1;
    const float gap = lanes > 1 ? 4.0f : 0.0f;
    const float laneH = (a.getHeight() - gap * (float) (lanes - 1)) / (float) lanes;
    static thread_local std::vector<waveform::Levels::Column> env;
    // a note too long for one line takes the waveform's whole place, without the centre line through it
    const bool longNote = L == nullptr && note.isNotEmpty() && textWidth (theme().font (F::secondary), note) > a.getWidth();
    for (int lane = 0; lane < lanes && ! longNote; ++lane)
    {
        const float top = a.getY() + (float) lane * (laneH + gap);
        const float cy = std::round ((top + laneH / 2.0f) * scale) / scale, amp = laneH * 0.48f;
        g.setColour (mid);
        g.fillRect (x0, cy, x1 - x0, px);
        if (L == nullptr || L->frames <= 0) continue;
        const int channel = perChannel ? lane : (channels == 1 ? 0 : -1);
        auto y = [&] (float v) { return cy - std::clamp (v, -1.04f, 1.04f) * amp; };
        g.setColour (wave);
        const double framesPerColumn = (double) L->frames / columns;
        if (L->sampleExact() && framesPerColumn <= 0.5)
        {
            // Fewer samples than columns: the samples themselves, joined by straight lines one device
            // pixel wide, with a dot on each when there is room. Folded lanes draw every channel.
            const float w = x1 - x0;
            for (int ch = channel < 0 ? 0 : channel; ch < (channel < 0 ? channels : channel + 1); ++ch)
            {
                juce::Path p;
                for (std::int64_t f = 0; f < L->frames; ++f)
                {
                    const float x = x0 + ((float) f + 0.5f) / (float) L->frames * w;
                    if (f == 0) p.startNewSubPath (x, y (L->sample (f, ch))); else p.lineTo (x, y (L->sample (f, ch)));
                }
                g.strokePath (p, juce::PathStrokeType (std::max (px, 1.0f)));
                if (w / (float) L->frames >= 6.0f)
                    for (std::int64_t f = 0; f < L->frames; ++f)
                        g.fillEllipse (x0 + ((float) f + 0.5f) / (float) L->frames * w - 2.0f, y (L->sample (f, ch)) - 2.0f, 4.0f, 4.0f);
            }
        }
        else
        {
            L->envelope (0, L->frames, columns, channel, env);
            juce::RectangleList<float> rects;
            rects.ensureStorageAllocated (columns);
            for (int c = 0; c < columns; ++c)
            {
                const auto& e = env[(size_t) c];
                if (e.empty) continue;
                float t = y (e.max), b = y (e.min);
                if (b - t < px) { const float m = (t + b) / 2.0f; t = m - px / 2.0f; b = m + px / 2.0f; }   // at least one device pixel
                rects.addWithoutMerging ({ x0 + (float) c * px, t, px, b - t });
            }
            g.fillRectList (rects);
        }
        if (detail == WaveDetail::large && perChannel)
        {
            // The lane's channel, on a small chip so it stays legible over the waveform.
            const auto label = channels == 2 ? juce::String (lane == 0 ? "L" : "R") : juce::String (lane + 1);
            const auto chip = juce::Rectangle<float> (x0 + 2, top + 1, 18, 16);
            g.setColour (theme().colour (C::well).withAlpha (0.85f));
            g.fillRoundedRectangle (chip, 3.0f);
            g.setColour (noteColour.isTransparent() ? mid : noteColour);
            g.setFont (theme().font (F::label, Weight::bold));
            g.drawText (label, chip, juce::Justification::centred, false);
        }
    }
    if (longNote)
    {
        const auto l = waveNoteLayout (note, a.getWidth(), noteColour);
        const juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (a.getSmallestIntegerContainer());
        l.draw (g, a.withTrimmedTop (std::max (0.0f, (a.getHeight() - l.getHeight()) / 2.0f)));
    }
    else if (L == nullptr && note.isNotEmpty())
    {
        g.setColour (noteColour);
        g.setFont (theme().font (F::secondary));
        g.drawText (note, a.withSizeKeepingCentre (a.getWidth(), 18).translated (0, -14), juce::Justification::centred, true);
    }
    if (playhead >= 0.0f && playhead <= 1.0f)
    {
        g.setColour (playColour);
        g.fillRect (a.getX() + playhead * a.getWidth() - 1.0f, a.getY(), 2.0f, a.getHeight());
    }
}

float pillWidth (const juce::String& text, const juce::Font& font, float padding) { return textWidth (font, text) + 2 * padding; }

void drawPill (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& text, juce::Colour bg, juce::Colour ink, const juce::Font& font)
{
    g.setColour (bg);
    g.fillRoundedRectangle (a, a.getHeight() / 2.0f);
    g.setColour (ink);
    g.setFont (font);
    g.drawText (text, a, juce::Justification::centred, false);
}

juce::Path starPath (juce::Rectangle<float> a)
{
    juce::Path p;
    p.addStar (a.getCentre(), 5, a.getWidth() * 0.22f, a.getWidth() * 0.5f, 0.0f);
    return p;
}

void drawStars (juce::Graphics& g, juce::Rectangle<float> a, int rating, juce::Colour on, juce::Colour off)
{
    const float s = a.getHeight();
    for (int i = 0; i < 5; ++i)
    {
        auto r = juce::Rectangle<float> (a.getX() + (float) i * (s + 1.0f), a.getY(), s, s);
        auto p = starPath (r.reduced (0.5f));
        if (i < rating) { g.setColour (on); g.fillPath (p); }
        else { g.setColour (off); g.strokePath (p, juce::PathStrokeType (1.2f)); }
    }
}

void drawHeart (juce::Graphics& g, juce::Rectangle<float> a, bool filled, juce::Colour c)
{
    juce::Path p;
    const float x = a.getX(), y = a.getY(), w = a.getWidth(), h = a.getHeight();
    p.startNewSubPath (x + w * 0.5f, y + h * 0.95f);
    p.cubicTo (x - w * 0.1f, y + h * 0.55f, x + w * 0.05f, y - h * 0.05f, x + w * 0.5f, y + h * 0.28f);
    p.cubicTo (x + w * 0.95f, y - h * 0.05f, x + w * 1.1f, y + h * 0.55f, x + w * 0.5f, y + h * 0.95f);
    p.closeSubPath();
    g.setColour (c);
    if (filled) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1.6f));
}

juce::String shortCategoryName (const std::string& name, const std::string& slug)
{
    juce::String n (name);
    const auto parent = juce::String (slug.substr (0, slug.find ('.')));
    if (n.containsChar (' ') && ! juce::CharacterFunctions::isDigit (n[0]))
    {
        const auto last = n.fromLastOccurrenceOf (" ", false, false).toLowerCase();
        if (last == parent || last == "loop" || last == "kick" || last == "bass") n = n.upToLastOccurrenceOf (" ", false, false);
    }
    return n;
}

juce::String formatSeconds (double s)
{
    if (s < 60.0) return juce::String (s, 2) + " s";
    const int m = (int) (s / 60.0);
    return juce::String (m) + ":" + juce::String (s - m * 60.0, 1).paddedLeft ('0', 4);
}

} // namespace sv::gui
