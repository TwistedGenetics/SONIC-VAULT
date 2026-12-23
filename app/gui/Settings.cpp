#include "Settings.h"

namespace sv::gui {

Settings::Settings (const std::filesystem::path& file)
{
    juce::PropertiesFile::Options o;
    o.storageFormat = juce::PropertiesFile::storeAsXML;
    o.millisecondsBeforeSaving = 1500;
    o.commonToAllUsers = false;
    props = std::make_unique<juce::PropertiesFile> (juce::File (juce::String (file.string())), o);
}

Settings::~Settings() { save(); }
void Settings::save() { if (props) props->saveIfNeeded(); }

PanelLayout Settings::panelLayout() const
{
    PanelLayout l;
    l.sidebar = props->getIntValue ("panel.sidebar.size", -1);
    l.inspector = props->getIntValue ("panel.inspector.size", -1);
    l.rack = props->getIntValue ("panel.rack.size", -1);
    l.sidebarHidden = props->getBoolValue ("panel.sidebar.hidden", false);
    l.inspectorHidden = props->getBoolValue ("panel.inspector.hidden", false);
    l.rackHidden = props->getBoolValue ("panel.rack.hidden", false);
    l.upperShare = juce::jlimit (0.05, 0.95, props->getDoubleValue ("panel.groups.upperShare", 0.5));   // D-61; not in files from before
    l.groupsClosed = props->getBoolValue ("panel.groups.closed", false);
    return l;
}

void Settings::setPanelLayout (const PanelLayout& l)
{
    props->setValue ("panel.sidebar.size", l.sidebar);
    props->setValue ("panel.inspector.size", l.inspector);
    props->setValue ("panel.rack.size", l.rack);
    props->setValue ("panel.sidebar.hidden", l.sidebarHidden);
    props->setValue ("panel.inspector.hidden", l.inspectorHidden);
    props->setValue ("panel.rack.hidden", l.rackHidden);
    props->setValue ("panel.groups.upperShare", l.upperShare);
    props->setValue ("panel.groups.closed", l.groupsClosed);
}

bool Settings::editorInWindow() const { return props->getBoolValue ("editor.ownWindow", false); }
void Settings::setEditorInWindow (bool own) { props->setValue ("editor.ownWindow", own); }
juce::Rectangle<int> Settings::editorWindowPlace() const { return juce::Rectangle<int>::fromString (props->getValue ("editor.windowPlace")); }
void Settings::setEditorWindowPlace (juce::Rectangle<int> r) { props->setValue ("editor.windowPlace", r.isEmpty() ? juce::String() : r.toString()); }
juce::String Settings::windowState() const { return props->getValue ("window.state"); }
void Settings::setWindowState (const juce::String& s) { props->setValue ("window.state", s); }
int Settings::view (int fallback) const { return juce::jlimit (0, 4, props->getIntValue ("browser.view", fallback)); }
void Settings::setView (int v) { props->setValue ("browser.view", v); }
float Settings::volume (float fallback) const { return juce::jlimit (0.0f, 1.0f, (float) props->getDoubleValue ("audition.volume", fallback)); }
void Settings::setVolume (float v) { props->setValue ("audition.volume", (double) v); }
bool Settings::middleC4 (bool fallback) const { return props->getBoolValue ("notes.middleC4", fallback); }
void Settings::setMiddleC4 (bool c4) { props->setValue ("notes.middleC4", c4); }
bool Settings::experimentalNearDuplicates (bool fallback) const { return props->getBoolValue ("similarity.experimentalNearDuplicates", fallback); }
void Settings::setExperimentalNearDuplicates (bool on) { props->setValue ("similarity.experimentalNearDuplicates", on); }

BrowserPrefs Settings::browserPrefs() const
{
    BrowserPrefs p;
    p.colType = props->getBoolValue ("browser.column.type", false);
    p.colFormat = props->getBoolValue ("browser.column.format", false);
    p.colRate = props->getBoolValue ("browser.column.rate", false);
    p.colLibrary = props->getBoolValue ("browser.column.library", false);
    p.colFolder = props->getBoolValue ("browser.column.folder", false);
    p.waveformRowSize = juce::jlimit (1, 3, props->getIntValue ("browser.waveformRowSize", 1));
    p.rackWaveform = props->getBoolValue ("rack.waveform", true);   // D-25
    return p;
}

void Settings::setBrowserPrefs (const BrowserPrefs& p)
{
    props->setValue ("browser.column.type", p.colType);
    props->setValue ("browser.column.format", p.colFormat);
    props->setValue ("browser.column.rate", p.colRate);
    props->setValue ("browser.column.library", p.colLibrary);
    props->setValue ("browser.column.folder", p.colFolder);
    props->setValue ("browser.waveformRowSize", p.waveformRowSize);
    props->setValue ("rack.waveform", p.rackWaveform);
}

sv::analysis::DcThresholds Settings::dcThresholds() const
{
    sv::analysis::DcThresholds t;
    t.info = props->getDoubleValue ("dc.info", t.info);
    t.potential = props->getDoubleValue ("dc.potential", t.potential);
    t.warning = props->getDoubleValue ("dc.warning", t.warning);
    t.significant = props->getDoubleValue ("dc.significant", t.significant);
    return t;
}
void Settings::setDcThresholds (const sv::analysis::DcThresholds& t)
{
    props->setValue ("dc.info", t.info); props->setValue ("dc.potential", t.potential);
    props->setValue ("dc.warning", t.warning); props->setValue ("dc.significant", t.significant);
}
int Settings::scrollBars() const { return juce::jlimit (0, 2, props->getIntValue ("interface.scrollBars", 0)); }
void Settings::setScrollBars (int mode) { props->setValue ("interface.scrollBars", mode); }

float Settings::interfaceScale() const
{
    const double s = props->getDoubleValue ("interface.scale", 1.0);
    for (double v : { 1.0, 1.15, 1.3, 1.5 }) if (std::abs (s - v) < 0.01) return (float) v;
    return 1.0f;
}
void Settings::setInterfaceScale (float s) { props->setValue ("interface.scale", (double) s); }

} // namespace sv::gui
