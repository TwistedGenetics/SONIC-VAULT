#pragma once
// Drawing helpers shared by the panels. All colours and sizes come from Theme.
#include "Theme.h"
#include "sv/audio_io/Peaks.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

/** Mirrored vertical bars, as the mockup's tiles (4 px pitch). */
void drawWaveBars (juce::Graphics&, juce::Rectangle<float> area, const audio::OverviewPeaks* peaks, juce::Colour wave, juce::Colour mid);
/** Filled min/max columns with an optional playhead (0..1), as the mockup's overview panel. */
void drawWaveFilled (juce::Graphics&, juce::Rectangle<float> area, const audio::OverviewPeaks* peaks, juce::Colour wave, juce::Colour mid,
                     float playhead = -1.0f, juce::Colour playColour = {});
void drawPill (juce::Graphics&, juce::Rectangle<float> area, const juce::String& text, juce::Colour bg, juce::Colour ink, const juce::Font& font);
float pillWidth (const juce::String& text, const juce::Font& font, float padding = 8.0f);
void drawStars (juce::Graphics&, juce::Rectangle<float> area, int rating, juce::Colour on, juce::Colour off);
juce::Path starPath (juce::Rectangle<float> area);
void drawHeart (juce::Graphics&, juce::Rectangle<float> area, bool filled, juce::Colour c);
/** Short label for a category pill ("Reese bass" -> "Reese", keeps "808 bass"). */
juce::String shortCategoryName (const std::string& name, const std::string& slug);
juce::String formatSeconds (double s);
float textWidth (const juce::Font& f, const juce::String& s);

} // namespace sv::gui
