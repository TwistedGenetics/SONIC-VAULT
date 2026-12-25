#pragma once
// D-61: what the Collections tab offers, above the upper samples: collections, smart folders, song projects, loose folders and
// pack projects, with those inside a divider named with their path. The Sidebar has no rows for them while Groups is apart
// (AppModel::setGroupsBelow). A click chooses, a right click has the row menu of the Sidebar, samples and pictures are dropped on
// it, and tiles are dragged into another order or into a folder.
#include "AppModel.h"
#include "OrgNodes.h"
#include "Organisation.h"
#include <functional>
#include <memory>
#include <optional>

namespace sv::gui {

class CollectionsBar final : public juce::Component, public juce::TooltipClient, public juce::FileDragAndDropTarget, public juce::DragAndDropTarget,
                             private juce::Timer, private juce::ScrollBar::Listener
{
public:
    explicit CollectionsBar (AppModel&);
    ~CollectionsBar() override;
    /** Chosen by the person: show it in the library list (the window sets that list's source). */
    std::function<void (std::int64_t node)> onChoose;
    void setChosen (std::int64_t node);
    std::int64_t chosen() const;
    /** The organisation changed. Cheap when nothing did. */
    void refresh();
    /** The height everything would take at this width; less is scrolled inside the bar. */
    int idealHeight (int width);
    std::function<void (std::int64_t editorToken, std::int64_t node)> onEditorTileDropped;
    std::function<void (std::int64_t node, std::string name)> onExportNode;

    // ---- the names the Sidebar and GroupsPanel have too
    juce::Rectangle<int> rowBounds (std::int64_t node);
    bool scrollToRow (std::int64_t node);
    OrgMenu* showNodeMenu (std::int64_t node, std::optional<juce::Point<int>> at = {});
    ColourIconPopover* showColourIcon (std::int64_t node);
    void startRename (std::int64_t node);
    juce::TextEditor* renameField() const;
    int rowCount();
    juce::PopupMenu newMenu();
    std::optional<std::int64_t> create (std::optional<std::int64_t> parent, virt::NodeKind kind);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    juce::String getTooltip() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

private:
    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    struct Impl;
    std::unique_ptr<Impl> impl;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CollectionsBar)
};

} // namespace sv::gui
