#include "MeasurePanel.h"
#include "Theme.h"
#include "Widgets.h"

namespace sv::gui {

MeasurePanel::MeasurePanel (AppModel& m) : model (m)
{
    addAndMakeVisible (action);
    action.onClick = [this]
    {
        if (now.running) model.cancelScan();
        else closed = now.serial;
        update();
    };
    setVisible (false);
    startTimerHz (10);
}

juce::String MeasurePanel::text() const
{
    if (! now.running) return juce::String::fromUTF8 (now.summary.c_str());
    if (now.cancelling) return juce::String::fromUTF8 ("Cancelling after the samples in progress\xE2\x80\xA6");
    if (now.waiting) return "Looking for new and changed files first";
    return "Measuring tempo, key and root note: " + juce::String (now.done) + " of " + juce::String (now.total);
}

void MeasurePanel::update()
{
    auto next = model.measuring();
    const bool show = next.serial > 0 && next.serial != closed;
    const bool relayout = next.running != now.running || next.serial != now.serial || next.skipped.size() != now.skipped.size();
    const bool changed = relayout || next.done != now.done || next.total != now.total || next.waiting != now.waiting || next.cancelling != now.cancelling || next.summary != now.summary;
    now = std::move (next);
    if (show != isVisible()) setVisible (show);
    if (! show || ! changed) return;
    action.setButtonText (now.running ? "Cancel" : "Close");
    action.setEnabled (! now.cancelling);
    if (relayout) place (area);
    toFront (false);
    repaint();
}

void MeasurePanel::place (juce::Rectangle<int> a)
{
    area = a;
    const int lines = now.running ? 0 : std::min<int> (6, (int) now.skipped.size()) + (now.skipped.size() > 6 ? 1 : 0);
    const int w = std::min (440, std::max (200, a.getWidth() - 24)), h = 104 + (now.running ? 0 : 20) + lines * 22;
    setBounds (a.getRight() - w - 12, a.getBottom() - h - 12, w, h);
    resized();
}

void MeasurePanel::resized() { action.setBounds (getWidth() - 14 - action.idealWidth(), getHeight() - 46, action.idealWidth(), 32); }

void MeasurePanel::paint (juce::Graphics& g)
{
    const auto& t = theme();
    const auto b = getLocalBounds().toFloat();
    g.setColour (t.colour (C::panel)); g.fillRoundedRectangle (b, 10);
    g.setColour (t.colour (C::line)); g.drawRoundedRectangle (b.reduced (0.5f), 10, 1);
    const float w = b.getWidth() - 28;
    g.setColour (t.colour (C::ink)); g.setFont (t.font (F::body, Weight::semibold));
    g.drawFittedText (text(), juce::Rectangle<float> (14, 10, w, now.running ? 24.0f : 44.0f).toNearestInt(), juce::Justification::centredLeft, 2, 0.9f);
    float y = now.running ? 40.0f : 58.0f;
    if (now.running)
    {
        const juce::Rectangle<float> bar (14, y, w, 7);
        g.setColour (t.colour (C::well)); g.fillRoundedRectangle (bar, 3.5f);
        if (now.total > 0) { g.setColour (t.colour (C::sel)); g.fillRoundedRectangle (bar.withWidth (w * (float) juce::jlimit (0.0, 1.0, (double) now.done / (double) now.total)), 3.5f); }
    }
    else
    {
        g.setFont (t.font (F::secondary)); g.setColour (t.colour (C::ink2));
        for (std::size_t i = 0; i < std::min<std::size_t> (6, now.skipped.size()); ++i, y += 22)
            g.drawFittedText (juce::String::fromUTF8 (now.skipped[i].c_str()), juce::Rectangle<float> (14, y, w, 20).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        if (now.skipped.size() > 6) g.drawText ("and " + juce::String ((int) now.skipped.size() - 6) + " more", juce::Rectangle<float> (14, y, w, 20), juce::Justification::centredLeft);
    }
    g.setFont (t.font (F::secondary)); g.setColour (t.colour (C::ink2));
    g.drawFittedText ("Shown as suggestions. Your own values are not changed.", juce::Rectangle<float> (14, b.getHeight() - 46, w - (float) action.getWidth() - 10, 32).toNearestInt(), juce::Justification::centredLeft, 2, 0.9f);
}

} // namespace sv::gui
