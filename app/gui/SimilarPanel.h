#pragma once
// The inspector's Similar tab (Stream E, D-51; session of 15 December 2026): duplicates of the selected sample
// and Find Similar Sounds, from sv_similarity_service. Follows the approved "Similar sounds" screen
// (design/mockups/screens/similar.html) where it applies to a panel this size: the reference, "Compare by"
// chips and the ranked list of closest matches (name, details, score). Since SV-BETA-010 (D-57) it says first, in words,
// whether the sample has exact copies and where, and the six classes have their own places (deviation SIM-3). The map, the threshold slider, the
// filter chips and the A/B compare area are not part of this tab (deviation SIM-1 in
// docs/parallel/owner-questions/E.md). Duplicates use the approved wording (D-43). Every query runs on a
// worker with its own read-only connection (SV-R26); only your pair decisions are written from here, through
// the interface's connection, as other edits are.
#include "AppModel.h"
#include "sv/similarity_service/LibrarySimilarity.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <filesystem>
#include <functional>
#include <map>

namespace sv::gui {

class SimilarPanel final : public juce::Component, private juce::Timer
{
public:
    explicit SimilarPanel (AppModel& model);
    ~SimilarPanel() override;
    /** The selected sample (nothing: no sample selected). Queries again when it changes. */
    void setSample (std::optional<std::int64_t> id);
    void resized() override;
    void visibilityChanged() override;

    // ---- for the self-test (the same state the panel draws) ---------------------------------------------
    using CompareBy = similarity::service::CompareBy;
    void setMode (CompareBy m);
    CompareBy mode() const { return compareBy; }
    bool waitingForResults() const { return pending; }
    const std::optional<similarity::service::DuplicateResult>& duplicates() const { return dup; }
    const std::optional<similarity::service::SimilarResult>& similar() const { return sim; }
    /** D-44, D-45: "Repitched copy" and "Same sound, other note" (a second, slower query: it decodes). */
    const std::optional<similarity::service::PitchResult>& pitchRelations() const { return pitch; }
    bool waitingForPitch() const { return pitchPending; }
    /** The one "experimental suggestions" switch (D-52, D-58): near duplicates, repitched copies and other notes; as its pill sets it. */
    void setNearDuplicateSuggestions (bool on);
    /** What "experimental" means, in plain words, shown under the switch while it is on. */
    static constexpr const char* experimentalExplanation =
        "Experimental means: near duplicates, repitched copies and other notes are found by methods that have only been "
        "tested on computer-generated sounds, not on real sample libraries. They can suggest sounds that are not copies, "
        "especially different notes of the same instrument. They are suggestions only: nothing is ever deleted, moved or "
        "changed, and you decide.";
    /** What is hidden and why, shown under the switch while it is off (D-58, owner item 3). */
    static constexpr const char* hiddenExplanation =
        "Hidden: near duplicates, repitched copies, and other notes of the same sound. Why: the methods that find them have "
        "only been tested on computer-generated sounds, and they can suggest sounds that are not copies. Identical files and "
        "same audio, above, are certain and always shown.";
    /** SV-BETA-010: whether the selected sample has exact copies, said first and in words. */
    struct Answer { bool any = false; std::string headline, where; };
    Answer duplicateAnswer() const;
    /** The main window's part: the library-wide review (at the selected sample), and showing a sample in the browser. */
    std::function<void (std::optional<std::int64_t>)> onReviewDuplicates;
    std::function<void (std::int64_t)> onShowInBrowser;
    /** D-45's own filter: show or hide "Same sound, other note". */
    void setShowOtherNotes (bool on);
    bool showingOtherNotes() const { return showOtherNotes; }
    int pitchQueriesMade() const { return pitchQueries; }
    /** Clicks a near-duplicate row's button: 0 "Not a duplicate", 1 "Is a duplicate" (confirm), 2 "Undo" (withdraw). */
    std::optional<std::string> pressDecision (std::int64_t otherSampleId, int button);
    std::string statusLine() const;
    int queriesMade() const { return queries; }
    void refresh();

private:
    class Content;
    void timerCallback() override;
    void apply (std::uint64_t serial, similarity::service::DuplicateResult d, similarity::service::SimilarResult s);
    void applyPitch (std::uint64_t serial, similarity::service::PitchResult p);
    /** The pitch relationship shown for a sample, if any (it takes precedence over "Near duplicate", D-44). */
    const similarity::service::PitchEntry* pitchEntry (std::int64_t sampleId) const;
    void dropPitch();
    AppModel& model;
    juce::Viewport viewport;
    std::unique_ptr<Content> content;
    std::optional<std::int64_t> sampleId;
    CompareBy compareBy = CompareBy::spectral;
    std::optional<similarity::service::DuplicateResult> dup;
    std::optional<similarity::service::SimilarResult> sim;
    std::optional<similarity::service::PitchResult> pitch;
    struct Place { bool available = true; std::string reason; std::filesystem::path path; };
    std::map<std::int64_t, Place> places;   // the listed exact copies
    bool hashed = false;                    // the scan has recorded this file's content hash: its exact copies are known
    bool pitchPending = false, showOtherNotes = true;
    std::uint64_t pitchSerial = 0;
    std::optional<std::pair<std::int64_t, std::uint64_t>> pitchKey;   // the sample and index generation queried
    int pitchQueries = 0;
    std::uint64_t serial = 0, shownGeneration = 0;
    juce::uint32 lastRefreshMs = 0;
    bool pending = false;
    int queries = 0;
    std::string lastError;
    friend class Content;
};

} // namespace sv::gui
