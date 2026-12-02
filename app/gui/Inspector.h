#pragma once
// Right-hand inspector (§11): Info (evidence, metadata and edits), Analysis (measurements), Similar and
// Recipe (later phases). Edits go through AppModel to sv_library, which records them as user values.
#include "AppModel.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class InfoContent;

class Inspector final : public juce::Component
{
public:
    explicit Inspector (AppModel& m);
    ~Inspector() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void updateFromModel();
    void setTab (int t) { tab = t; updateFromModel(); }
private:
    juce::Rectangle<float> tabArea (int i) const;
    AppModel& model;
    int tab = 0;
    juce::Viewport viewport;
    std::unique_ptr<InfoContent> content;
};

} // namespace sv::gui
