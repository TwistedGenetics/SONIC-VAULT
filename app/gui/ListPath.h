#pragma once
// D-61: the strip above each sample list while the Groups area is on: Up, the path of what is listed, and one button for
// each folder inside it. A list of the library goes through a library's folders; the Groups list through a divider's.
// It only says where to go; the owner sets the source. What it reads is small: one folder's own subfolders.
#include "AppModel.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <string>
#include <vector>

namespace sv::gui {

/** What a list shows for this organisation node: its saved order, or what a smart folder's rules give. */
Source sourceOfNode (AppModel&, std::int64_t node);

class ListPath final : public juce::Component, public juce::TooltipClient
{
public:
    ListPath (AppModel&, ListId);
    /** The person wants to go there: a part of the path, a folder button, or Up. For Groups, Source::nodeId 0 is "nothing". */
    std::function<void (const Source&)> onGo;
    /** Goes one level up, as the Up button does; false at the top. */
    bool goUp();
    /** Reads the path again when the list goes somewhere else; `always` when the folders may have changed. */
    void updateFromModel (bool always = false);
    static constexpr int height = 40;
    /** On one line with the list's own heading, where the height is short: the folder buttons are then the menu of the last part
        of the path (it has an arrow). Nothing is cut: the window uses it only when compactWidth() fits. */
    void setCompact (bool on);
    bool isCompact() const { return compact; }
    float compactWidth() const;

    struct Step { juce::String text; Source to; std::string icon; };
    const std::vector<Step>& path() const { return steps; }                    // the top first; the last is where the list is
    const std::vector<Step>& folders() const { return inside; }
    /** Tests: where a folder's button is drawn (empty: behind "more"), and the Up button. */
    juce::Rectangle<float> folderBounds (int i) const { return i >= 0 && i < (int) folderBoxes.size() ? folderBoxes[(std::size_t) i] : juce::Rectangle<float>(); }
    juce::Rectangle<float> upBounds() const { return upBox; }

    void paint (juce::Graphics&) override;
    void resized() override { place(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

private:
    void read();
    void place();
    const Step* at (juce::Point<float>) const;
    AppModel& model;
    const ListId which;
    std::optional<Source> shown;
    std::vector<Step> steps, inside;
    std::vector<juce::Rectangle<float>> stepBoxes, folderBoxes;
    juce::Rectangle<float> upBox, moreBox;
    int hidden = 0;
    bool compact = false;
    void showFolders (juce::Rectangle<float> under, std::size_t first);
    juce::Point<float> mouse { -1, -1 };
};

} // namespace sv::gui
