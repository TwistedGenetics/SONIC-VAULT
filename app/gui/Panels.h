#pragma once
// The panels of the Concept 2 "Modular" main window (ADR-0008): top bar, section rail, sidebar,
// sample browser, module rack and audition strip. The inspector is in Inspector.h.
#include "AppModel.h"
#include "Organisation.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class TopBar final : public juce::Component, private juce::TextEditor::Listener
{
public:
    explicit TopBar (AppModel& m);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void updateFromModel();
    std::function<void (int)> onTab;
    std::function<void()> onScopeChanged;   // SV-R43: the sidebar shows the new scope
    int activeTab = 0;
    juce::TextEditor& searchField() { return search; }
    void showScopeMenu();
    juce::Rectangle<int> scopeArea() const { return scopeBox; }
private:
    void textEditorTextChanged (juce::TextEditor&) override;
    void textEditorReturnKeyPressed (juce::TextEditor&) override;
    juce::Rectangle<float> tabArea (int i) const;
    AppModel& model;
    juce::TextEditor search;
    juce::Rectangle<int> searchBox, scopeBox;
    juce::String statusLine, cpuLine, scopeText;
    std::int64_t reviewCount = 0;
};

class Rail final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onSelect;
    int active = 0;
    static constexpr const char* icons[] = { "ui.libraries", "ui.collections", "ui.smart", "ui.favourites", "ui.duplicates", "ui.missing" };
    static constexpr const char* tips[] = { "Libraries", "Collections", "Smart folders", "Favourites", "Duplicates", "Missing files" };
private:
    juce::Rectangle<float> button (int i) const;
};

class Sidebar final : public juce::Component, public juce::TooltipClient
{
public:
    explicit Sidebar (AppModel& m) : model (m) {}
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    /** Full names and locations for truncated rows (SV-R17). */
    juce::String getTooltip() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void scrollTo (TreeItem::Kind kind, const std::string& label = {});
    int selectedRow = -1;
    // Organisation sidebar (Stream B): the heading under the pointer shows its "+" (screenshots set it).
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void setHoverLabel (const std::string& label);
private:
    int rowHeight (const TreeItem& t) const;
    void paintOrganisation (juce::Graphics&);
    float organisationTop() const;
    void organisationClick (const juce::MouseEvent&);
    void showAddMenu (const TreeItem& heading);
    void showNodeMenu (const TreeItem& item);
    void openSmartFolderEditor (SmartFolderEditor::Setup setup);
    int hoverRow = -1;
    const TreeItem* itemAt (float y) const;
    void showLibraryMenu (std::int64_t libraryId);
    AppModel& model;
    float scroll = 0;
    std::unique_ptr<juce::FileChooser> chooser;
};

class Browser final : public juce::Component, public juce::TooltipClient, private juce::ScrollBar::Listener
{
public:
    explicit Browser (AppModel& m);
    juce::String getTooltip() override;
    /** Right-click: Reveal in Finder and the content type (SV-R13). */
    void showItemMenu (int index);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void updateFromModel();
    void ensureSelectionVisible();
private:
    void scrollBarMoved (juce::ScrollBar*, double) override;
    juce::Rectangle<int> content() const;
    int columns() const;
    float itemHeight() const;
    juce::Rectangle<float> itemBounds (int index) const;
    int indexAt (juce::Point<int> p) const;
    void paintItem (juce::Graphics&, int index, juce::Rectangle<float> r, bool selected);
    juce::Rectangle<float> viewButton (int i) const;
    AppModel& model;
    juce::ScrollBar scrollBar { true };
    double scrollY = 0;
    bool dragStarted = false;
};

class Rack final : public juce::Component
{
public:
    explicit Rack (AppModel& m) : model (m) {}
    void paint (juce::Graphics&) override;
private:
    AppModel& model;
};

class AuditionBar final : public juce::Component
{
public:
    explicit AuditionBar (AppModel& m);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> transportButton (int i) const;
    juce::Rectangle<float> keyboardArea() const;
    juce::Rectangle<float> midiArea() const;
    AppModel& model;
    juce::Slider volume;
};

} // namespace sv::gui
