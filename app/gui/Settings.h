#pragma once
// Interface preferences kept between sessions (SV-R08): panel sizes and visibility, window position,
// browser view, audition volume and the note-naming preference. Stored as XML in the app data folder,
// never next to the user's samples. The screenshot mode does not use it, so baselines use the defaults.
#include "MainComponent.h"
#include <filesystem>
#include <memory>

namespace sv::gui {

class Settings
{
public:
    explicit Settings (const std::filesystem::path& file);
    ~Settings();

    PanelLayout panelLayout() const;
    void setPanelLayout (const PanelLayout& layout);
    juce::String windowState() const;
    void setWindowState (const juce::String& state);
    int view (int fallback) const;
    void setView (int view);
    float volume (float fallback) const;
    void setVolume (float volume);
    bool middleC4 (bool fallback) const;
    void setMiddleC4 (bool c4);
    void save();

private:
    std::unique_ptr<juce::PropertiesFile> props;
};

} // namespace sv::gui
