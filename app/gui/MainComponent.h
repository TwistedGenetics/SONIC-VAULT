#pragma once
#include "AppModel.h"
#include "Inspector.h"
#include "Panels.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

/** Sizes of the resizable panels. A size of -1 means the theme token's default (the mockup's size).
    Hidden panels keep their size so showing them again restores it (SV-R08). */
struct PanelLayout
{
    int sidebar = -1, inspector = -1, rack = -1;
    bool sidebarHidden = false, inspectorHidden = false, rackHidden = false;
    bool operator== (const PanelLayout&) const = default;
};

class Divider;

class MeasurePanel;

/** The Concept 2 main window: rail | sidebar | browser | inspector over the module rack and the
    audition strip. Panel sizes start at the theme tokens' sizes; dividers between panels resize
    them (drag) and collapse or restore them (double-click). */
class MainComponent final : public juce::Component, private juce::Timer
{
public:
    explicit MainComponent (AppModel& m);
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    Browser& browser() { return browserPanel; }
    Inspector& inspector() { return inspectorPanel; }
    TopBar& topBar() { return top; }
    Rail& railBar() { return rail; }
    /** Organisation screens 01 (deviation 7) and 07 (deviation 4): the rail's highlight and the highlighted tab follow
        what is browsed (the source), not the last icon or tab clicked. No database work here (SV-R26): the node's kind is
        the model's (AppModel::sourceIsCollection, asked once when the source is set). */
    void syncChromeToSource();
    Sidebar& sidebarView() { return sidebar; }
    MeasurePanel& measurePanel() { return *measure; }
    void refreshAll();

    enum class Panel { sidebar, inspector, rack };
    PanelLayout panelLayout() const { return layout; }
    void setPanelLayout (const PanelLayout& l);
    void setPanelHidden (Panel p, bool hidden);
    bool panelHidden (Panel p) const;
    void resetPanelSizes();
    /** Called after the user resizes, hides or shows a panel (to persist the layout). */
    std::function<void()> onLayoutChanged;
    /** E-6: Command-E asks to open the sample editor on the selected sample. */
    std::function<void()> onOpenEditor;
    /** doc 10: the sample editor `editorToken` had its tile dropped on folder or collection `node` (integration-work/A-virtual). */
    std::function<void (std::int64_t editorToken, std::int64_t node)> onEditorTileDropped;

    /** Stream F hook (D-51): the Pack builder tab's content, made when the tab is chosen (none: the tab's message). */
    std::function<std::unique_ptr<juce::Component>()> makePackBuilder;
    /** Stream F hook (D-51, the self-test): shows a top-bar tab as a click on it does. */
    void selectTab (int tab) { showTab (tab); }
private:
    bool paintOpen = false;
    int sizeOf (Panel p) const;
    void dragPanel (Panel p, int startSize, int delta);
    void layoutChanged();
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
    // The tabs (showTab): which one is shown, whether the browser lists Browse's (0) or Review's (3) samples, and what the
    // other of the two had, to go back to.
    struct Listed { Source source; SelectionSet selection; double scroll = 0; };
    int shownTab = 0, listing = 0;
    std::optional<Listed> browseList, reviewList;
    juce::Rectangle<int> phaseArea;
    std::unique_ptr<juce::Component> packBuilder;   // Stream F hook (D-51)
    std::unique_ptr<MeasurePanel> measure;          // workstream C hook (D-57 section 5): progress of a measurement
    PanelLayout layout;
    std::unique_ptr<Divider> sidebarDivider, inspectorDivider, rackDivider;
    /** SV-R35: notes every mouse and key input for the responsiveness report (time since input). */
    struct InputNoter : juce::MouseListener
    {
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    } inputNoter;
    juce::TooltipWindow tooltips { this, 700 };
};

} // namespace sv::gui
