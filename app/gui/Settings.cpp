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
}

juce::String Settings::windowState() const { return props->getValue ("window.state"); }
void Settings::setWindowState (const juce::String& s) { props->setValue ("window.state", s); }
int Settings::view (int fallback) const { return juce::jlimit (0, 4, props->getIntValue ("browser.view", fallback)); }
void Settings::setView (int v) { props->setValue ("browser.view", v); }
float Settings::volume (float fallback) const { return juce::jlimit (0.0f, 1.0f, (float) props->getDoubleValue ("audition.volume", fallback)); }
void Settings::setVolume (float v) { props->setValue ("audition.volume", (double) v); }
bool Settings::middleC4 (bool fallback) const { return props->getBoolValue ("notes.middleC4", fallback); }
void Settings::setMiddleC4 (bool c4) { props->setValue ("notes.middleC4", c4); }

} // namespace sv::gui
