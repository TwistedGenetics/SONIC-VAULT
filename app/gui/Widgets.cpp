#include "Widgets.h"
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
