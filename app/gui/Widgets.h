#pragma once
// Drawing helpers shared by the panels. All colours and sizes come from Theme.
#include "Theme.h"
#include "sv/audio_io/Peaks.h"
#include "sv/waveform/Levels.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

/** SV-R32: how much a waveform shows. Thumbnail: all channels together (small tiles). Browser: one
    lane per channel when there is room. Large: one lane per channel, labelled. */
enum class WaveDetail { thumbnail, browser, large };
/** SV-R32: the signed minimum and maximum of every device-pixel column (Retina: two or three columns
    per point), from the waveform levels; nothing is averaged, mirrored or smoothed. Where a column
    covers less than a sample (a very short sound in a wide view) the samples themselves are drawn,
    joined by straight lines. Null levels draw the centre line and, if given, a short note. */
void drawWaveform (juce::Graphics&, juce::Rectangle<float> area, const waveform::Levels* levels, WaveDetail detail, juce::Colour wave,
                   juce::Colour mid, float playhead = -1.0f, juce::Colour playColour = {}, const juce::String& note = {}, juce::Colour noteColour = {});
/** D-61: the note of a waveform that is not there, over as many lines as it needs at this width. */
juce::TextLayout waveNoteLayout (const juce::String& note, float width, juce::Colour);
/** Mirrored vertical bars, as the mockup's tiles (4 px pitch). Superseded by drawWaveform (SV-R32). */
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
