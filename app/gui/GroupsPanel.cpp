#include "GroupsPanel.h"

namespace sv::gui {
// First version: the interface for stream L, a heading and nothing else yet (D-59 stream G).
struct GroupsPanel::Impl
{
    AppModel& model;
    bool open = true;
    std::int64_t chosen = 0;
};
GroupsPanel::GroupsPanel (AppModel& m) : impl (new Impl { m }) {}
GroupsPanel::~GroupsPanel() = default;
std::int64_t GroupsPanel::chosen() const { return impl->chosen; }
void GroupsPanel::setChosen (std::int64_t node) { impl->chosen = node; repaint(); }
void GroupsPanel::reveal (std::int64_t node) { setOpen (true); setChosen (node); }
void GroupsPanel::setOpen (bool o) { if (impl->open == o) return; impl->open = o; if (onOpenChanged) onOpenChanged (o, true); }
bool GroupsPanel::isOpen() const { return impl->open; }
int GroupsPanel::headingHeight() const { return 40; }
void GroupsPanel::springOpenForDrag() {}
void GroupsPanel::dragEnded (bool) {}
void GroupsPanel::refresh() { repaint(); }
void GroupsPanel::focusTree() { grabKeyboardFocus(); }
void GroupsPanel::paint (juce::Graphics& g)
{
    const auto& t = theme();
    g.fillAll (t.colour (C::panel));
    g.setColour (t.colour (C::ink));
    g.setFont (t.font (F::body, Weight::semibold));
    g.drawText ("Groups", getLocalBounds().removeFromTop (headingHeight()).withTrimmedLeft (14), juce::Justification::centredLeft);
}
void GroupsPanel::resized() {}
void GroupsPanel::mouseDown (const juce::MouseEvent&) {}
void GroupsPanel::mouseDrag (const juce::MouseEvent&) {}
void GroupsPanel::mouseUp (const juce::MouseEvent&) {}
void GroupsPanel::mouseMove (const juce::MouseEvent&) {}
void GroupsPanel::mouseExit (const juce::MouseEvent&) {}
void GroupsPanel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) {}
bool GroupsPanel::keyPressed (const juce::KeyPress&) { return false; }
juce::String GroupsPanel::getTooltip() { return {}; }
bool GroupsPanel::isInterestedInFileDrag (const juce::StringArray&) { return false; }
void GroupsPanel::fileDragMove (const juce::StringArray&, int, int) {}
void GroupsPanel::fileDragExit (const juce::StringArray&) {}
void GroupsPanel::filesDropped (const juce::StringArray&, int, int) {}
bool GroupsPanel::isInterestedInDragSource (const SourceDetails&) { return false; }
void GroupsPanel::itemDragMove (const SourceDetails&) {}
void GroupsPanel::itemDragExit (const SourceDetails&) {}
void GroupsPanel::itemDropped (const SourceDetails&) {}
} // namespace sv::gui
