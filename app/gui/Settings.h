#pragma once
// Interface preferences kept between sessions (SV-R08): panel sizes and visibility, window position,
// browser view, audition volume, the note-naming preference, list columns, waveform row size and
// interface size. Stored as XML in the app data folder,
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
    /** Stream 2 (similarity): the "experimental near-duplicate suggestions" switch, once the user has set it. */
    bool experimentalNearDuplicates (bool fallback) const;
    void setExperimentalNearDuplicates (bool on);
    /** List columns, waveform row size and rack waveform (SV-R17). Defaults reproduce the approved design. */
    BrowserPrefs browserPrefs() const;
    void setBrowserPrefs (const BrowserPrefs& prefs);
    /** DC offset levels (round 4, Q2; provisional). */
    sv::analysis::DcThresholds dcThresholds() const;
    void setDcThresholds (const sv::analysis::DcThresholds& t);
    /** Scroll bars (D-24): 0 follow macOS, 1 always show, 2 on hover. */
    int scrollBars() const;
    void setScrollBars (int mode);
    /** Interface size: 1.0, 1.15, 1.3 or 1.5 (SV-R17). */
    float interfaceScale() const;
    void setInterfaceScale (float scale);
    /** D-61: sample editors open in windows of their own even where the main window has room. */
    bool editorInWindow() const;
    void setEditorInWindow (bool own);
    /** Where the person put an editor's own window last; empty: never moved. */
    juce::Rectangle<int> editorWindowPlace() const;
    void setEditorWindowPlace (juce::Rectangle<int> place);
    void save();

private:
    std::unique_ptr<juce::PropertiesFile> props;
};

} // namespace sv::gui
