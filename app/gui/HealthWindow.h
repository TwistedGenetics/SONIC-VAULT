#pragma once
// Library Health window (SV-R15): a resizable window with one section per kind of problem, a
// searchable list of the files behind each number, details, Reveal in Finder, Retry Analysis and a
// privacy-safe export. It only reads the catalogue; Retry Analysis only marks files for the scanner.
#include "AppModel.h"

namespace sv::gui {

class HealthWindow final : public juce::DocumentWindow
{
public:
    explicit HealthWindow (AppModel& model);
    ~HealthWindow() override;
    void closeButtonPressed() override { setVisible (false); }
    /** Re-reads counts and the current list (called when shown and by Refresh). */
    void refresh();
    /** Shows one section (menu, and screenshots for review). */
    void selectSection (HealthSection s);
    /** Screenshots for review only: shows one section with its results read on this thread, so the
        rendering is not taken while the asynchronous query is still loading. */
    void selectSectionForRendering (HealthSection s);

private:
    class Content;
    std::unique_ptr<Content> content;
};

} // namespace sv::gui
