#pragma once
// A drop-down for a long list (SV-BETA-017): it opens as a list with a search field. Typing filters it and
// highlights the best match; the arrow, Page, Home and End keys move, Return chooses, Escape closes without a
// change, a click outside closes. The hierarchy stays: a match is shown under its parents, with its children.
#include "MenuSearch.h"
#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace sv::gui {

class SearchMenuPanel;

class SearchCombo : public juce::ComboBox
{
public:
    ~SearchCombo() override;
    /** The entries, in order. The box's own items (setSelectedId, onChange) are made from them. */
    void setEntries (std::vector<menusearch::Entry> list);
    /** Entries with an id for which `recentWanted` is true are listed again under "Recent" once chosen
        (this session, newest first, at most five). */
    std::function<bool (int)> recentWanted;
    void showPopup() override;
    bool keyPressed (const juce::KeyPress&) override;
    /** The open list, or nothing (self-tests). */
    SearchMenuPanel* openPanel() const;
private:
    friend class SearchMenuPanel;
    void open (const juce::String& typed);
    std::vector<menusearch::Entry> entries;
    std::vector<int> recent;
    juce::Component::SafePointer<juce::Component> panel;
};

class SearchMenuPanel final : public juce::Component, private juce::TextEditor::Listener
{
public:
    SearchMenuPanel (SearchCombo& owner, const juce::String& typed);
    ~SearchMenuPanel() override;
    juce::TextEditor& field() { return search; }
    /** Self-tests: as typing `text` does. */
    void type (const juce::String& text) { search.setText (text, false); refilter(); }
    juce::StringArray shownTexts() const;
    juce::String highlightedText() const;
    juce::Rectangle<int> box() const { return bounds; }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void close();
private:
    struct Rows;
    void textEditorTextChanged (juce::TextEditor&) override;
    void refilter();
    void move (int by);
    void choose (int row);
    juce::Component::SafePointer<SearchCombo> combo;
    std::vector<menusearch::Entry> all;                // with the recent ones first
    std::size_t recentCount = 0;
    menusearch::Result result;
    juce::TextEditor search;
    std::unique_ptr<juce::KeyListener> keys;
    juce::Viewport view;
    std::unique_ptr<Rows> rows;
    juce::Rectangle<int> bounds;
    static constexpr int rowH = 30, fieldH = 34;
};

} // namespace sv::gui
