#pragma once
// Folders dropped from Finder on Libraries (D-59 section 3, D-61; mock-up version 3). A clear layer over the Libraries area
// of the sidebar: while folders are held over it, an outline and what a drop will do; after a drop, "Folders you dropped"
// at the bottom, one line of result per folder, with the progress of their scan and a button that stops it. The rules
// (nested, registered, inside, around, offline, files) are sv_library's addFolders. "Add Library..." is not changed.
// The sidebar passes its file drags on (wants, dragOver, dragEnded, drop); this class takes no drag by itself.
#include "AppModel.h"
#include "Organisation.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sv::gui {

class LibraryDrop final : public juce::Component, private juce::Timer
{
public:
    explicit LibraryDrop (AppModel&);
    ~LibraryDrop() override;
    /** Whether these files are for Libraries: a folder is among them, or the library knows none of them. Samples the
        library knows are not (they can be dropped on a folder or collection, as before). */
    bool wants (const juce::StringArray& files);
    void dragOver (const juce::StringArray& files);
    void dragEnded();
    /** The folders are checked on a worker, then registered; one scan reads them all. */
    void drop (const juce::StringArray& files);
    /** The height the results take at the bottom of this layer; 0 when there are none. */
    int resultsHeight() const;
    std::function<void()> onResultsChanged;

    void paint (juce::Graphics&) override;
    void resized() override;

    // ---- what is shown, for the self-test
    struct Line { std::string folder, text; bool bad = false; };
    std::vector<Line> lines() const;
    juce::String overText() const { return over; }
    bool busy() const;
    juce::Button& stopButton();
    juce::Button& doneButton();

private:
    struct Row
    {
        library::FolderResult result;
        bool checking = true, reading = false, stopped = false, failed = false, waiting = false;
        std::int64_t found = 0, read = 0;
        int quietPolls = 0;
    };
    class Results;
    static Line lineOf (const Row&);
    void checked (std::vector<library::FolderResult>);
    void poll();
    void timerCallback() override { poll(); }
    void changed();
    void classify (const juce::StringArray& files);
    AppModel& model;
    std::vector<Row> rows;
    std::unique_ptr<Results> results;
    juce::StringArray seen;                  // the files classified last
    int folders = 0, others = 0;
    bool wanted = false, checkRunning = false, pollRunning = false;
    std::vector<std::filesystem::path> next; // dropped while the ones before were still being checked
    juce::String over;
};

} // namespace sv::gui
