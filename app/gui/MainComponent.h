#pragma once
#include "AppModel.h"
#include "Inspector.h"
#include "Panels.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

/** The Concept 2 main window: rail | sidebar | browser | inspector over the module rack and the
    audition strip, with the panel sizes taken from the theme tokens. */
class MainComponent final : public juce::Component, private juce::Timer
{
public:
    explicit MainComponent (AppModel& m);
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    Browser& browser() { return browserPanel; }
    Inspector& inspector() { return inspectorPanel; }
    TopBar& topBar() { return top; }
    void refreshAll();
private:
    void timerCallback() override;
    void showTab (int tab);
    AppModel& model;
    TopBar top;
    Rail rail;
    Sidebar sidebar;
    Browser browserPanel;
    Inspector inspectorPanel;
    Rack rack;
    AuditionBar audition;
    juce::String phaseMessage;
    juce::Rectangle<int> phaseArea;
};

} // namespace sv::gui
