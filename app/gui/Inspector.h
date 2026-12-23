#pragma once
// Right-hand inspector (§11): Info (evidence, metadata and edits), Analysis (measurements), Similar and
// Recipe (later phases). Edits go through AppModel to sv_library, which records them as user values.
#include "AppModel.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class InfoContent;
class NodeInspector;
class VirtualInspector;
class SimilarPanel;
class SearchCombo;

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
    /** Stream B, D-51 (AV-7): the Info tab of a selected virtual sample (its own name, rating, favourite,
        colour and notes), shown in place of Phase 1's sample Info. */
    VirtualInspector& virtualInspector() { return *virtualView; }
    /** Stream D (D-51): scrolls the tab's content to its end. For the suggestions preview of the screenshot mode only. */
    void scrollToEnd();
    /** Stream E: the Similar tab's panel (duplicates and Find Similar Sounds). */
    SimilarPanel& similarPanel() { return *similarView; }
    // Self-tests (SV-BETA-008, 017, 018): the root note field and its message, the category menu, and the buttons of
    // the evidence rows, pressed by the row's label.
    juce::TextEditor& rootField();
    std::string rootMessage() const;
    SearchCombo& categoryBox();
    /** The name at the top of the sample's information as it is on screen; empty while the Folder tab or Similar is. */
    juce::String shownSampleName() const;
    bool folderTabShown() const { return nodeTabOn; }
    void showFolderTab() { nodeTabOn = true; updateFromModel(); }    // as a click on it; nothing without a folder
    juce::Rectangle<float> tabBounds (int i) const { return tabArea (i); }
    bool pressReview (const std::string& label, bool accept);
private:
    juce::Rectangle<float> tabArea (int i) const;
    int tabCount() const;
    juce::String tabLabel (int i) const;
    AppModel& model;
    int tab = 0;
    juce::Viewport viewport;
    std::unique_ptr<InfoContent> content;
    std::unique_ptr<NodeInspector> nodeView;
    std::unique_ptr<VirtualInspector> virtualView;   // Stream B (D-51, AV-7)
    std::unique_ptr<SimilarPanel> similarView;   // Stream E (D-51): the Similar tab
    bool nodeTabOn = false;
    std::uint64_t seenChoice = 0;                    // AppModel::lastChoice
    std::int64_t shownNode = 0;
};

} // namespace sv::gui
