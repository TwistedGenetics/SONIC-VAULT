#pragma once
// Synthetic libraries for benchmarks, tests and screenshots: generated names and audio only.
#include <cstdint>
#include <filesystem>
#include <string>

namespace sv::db { class Database; }

#include <vector>

namespace svault {
/** What the generator put in each synthetic row: the ground truth search results are checked
    against (SV-R21). Deterministic for a given count and seed. */
struct SyntheticRow
{
    int kind = 0;               // index into the generator's kinds
    std::string slug;           // its category
    std::string genre;          // genre taxonomy slug, from the pack folder
    std::string adjective;      // first word of the name
    int bpm = 0;                // 0 = none
    int rootMidi = -1;          // -1 = none
    std::int64_t durationMs = 0;
    bool favourite = false;
};
std::vector<SyntheticRow> syntheticTruth (int count, unsigned seed);
/** Inserts `count` analysed-looking sample rows (no audio files) for search benchmarks, with
    category, genre (from the pack folder), tempo and root-note labels. Returns the ground truth. */
std::vector<SyntheticRow> generateRows (sv::db::Database& db, int count, unsigned seed);
/** The number of rows each standard benchmark query must return on this ground truth, computed
    from the generator's own record, not by the search engine. -1 for a query it does not know. */
std::int64_t expectedMatches (const std::vector<SyntheticRow>& truth, const std::string& benchmarkCaseName);
/** Writes `count` short generated WAV files with realistic names into `root`. */
void generateLibrary (const std::filesystem::path& root, int count, unsigned seed);
/** Writes the small library used for GUI screenshots (names from the approved mockup). */
void generateShowcase (const std::filesystem::path& root);
/** SV-R32: the waveform evidence set (before-and-after renderings): an impulse, a closed hat, a snare,
    a kick, an 808, a stereo Reese, a break, an asymmetric stereo sound and a ten-minute recording,
    as 16-bit WAV files. The same signal definitions as tests/unit/test_waveform.cpp. */
void generateWaveformSet (const std::filesystem::path& root);
/** Demo collections for screenshots: the groups, projects and smart folders shown in the mockup's
    sidebar, filled with showcase samples (run after scanning the showcase library). */
void seedShowcaseCollections (sv::db::Database& db);
}
