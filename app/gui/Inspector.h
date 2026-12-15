#pragma once
// Right-hand inspector (§11): Info (evidence, metadata and edits), Analysis (measurements), Similar and
// Recipe (later phases). Edits go through AppModel to sv_library, which records them as user values.
#include "AppModel.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class InfoContent;
class NodeInspector;
class SimilarPanel;

class Inspector final : public juce::Component
{
public:
    explicit Inspector (AppModel& m);
    ~Inspector() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void updateFromModel();
    void setTab (int t) { tab = t; nodeTabOn = false; updateFromModel(); }
    /** Stream B, component 9 (screens 01 and 07): the Folder / Collection / Project tab, before Phase 1's
        four, while the browser shows an organisation node; chosen when such a node is opened. */
    NodeInspector& nodeInspector() { return *nodeView; }
    /** Stream E: the Similar tab's panel (duplicates and Find Similar Sounds). */
    SimilarPanel& similarPanel() { return *similarView; }
private:
    juce::Rectangle<float> tabArea (int i) const;
    int tabCount() const;
    juce::String tabLabel (int i) const;
    AppModel& model;
    int tab = 0;
    juce::Viewport viewport;
    std::unique_ptr<InfoContent> content;
    std::unique_ptr<NodeInspector> nodeView;
    std::unique_ptr<SimilarPanel> similarView;   // Stream E (D-51): the Similar tab
    bool nodeTabOn = false;
    std::int64_t shownNode = 0;
};

} // namespace sv::gui
