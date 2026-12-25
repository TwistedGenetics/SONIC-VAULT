#pragma once
// D-62: where a person's work is kept, in plain words, with how much room it takes. From the sample editor ("Storage…") and from Audio, MIDI and
// Preferences. It only looks: nothing is deleted, moved or changed (owner decision D-10: files dragged out are kept until the person deletes them).
#include "AppModel.h"
#include <filesystem>

namespace sv::gui {

/** Where the WAV files made for a drag out of the sample editor are kept. */
std::filesystem::path draggedAudioFolder();

struct StorageFigures
{
    std::filesystem::path database, dragged;
    std::uintmax_t databaseBytes = 0, draggedBytes = 0;      // the database with the files SQLite keeps beside it
    std::int64_t editedSamples = 0;                          // those not deleted; asked on the message thread
    std::size_t draggedFiles = 0;
    std::string draggedProblem;                              // why the folder could not be read to its end, or empty
};
/** Walks the folder: on a worker. */
StorageFigures measureStorage (std::filesystem::path database, std::filesystem::path dragged);

class StoragePanel final : public juce::Component
{
public:
    StoragePanel (AppModel& model, std::filesystem::path dragged);
    void paint (juce::Graphics&) override;
    void resized() override;
    const std::optional<StorageFigures>& figures() const { return known; }
    /** What it says, as text. */
    juce::String text() const;
    juce::TextButton showDatabase { "Show in Finder" }, showDragged { "Show in Finder" };
    std::function<void (const juce::File&)> revealFile = [] (const juce::File& f) { f.revealToUser(); };    // replaced by tests
private:
    struct Part { juce::String title, body, path; };
    std::vector<Part> parts() const;
    AppModel& model;
    std::filesystem::path database, dragged;
    std::int64_t edits = 0;
    std::optional<StorageFigures> known;
    std::vector<juce::Rectangle<int>> areas;
};

/** Opens the window; returns what is in it (for tests). */
StoragePanel* showStorage (AppModel& model, std::filesystem::path dragged);

} // namespace sv::gui
