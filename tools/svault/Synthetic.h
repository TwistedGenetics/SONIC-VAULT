#pragma once
// Synthetic libraries for benchmarks, tests and screenshots: generated names and audio only.
#include <cstdint>
#include <filesystem>
#include <string>

namespace sv::db { class Database; }

namespace svault {
/** Inserts `count` analysed-looking sample rows (no audio files) for search benchmarks. */
void generateRows (sv::db::Database& db, int count, unsigned seed);
/** Writes `count` short generated WAV files with realistic names into `root`. */
void generateLibrary (const std::filesystem::path& root, int count, unsigned seed);
/** Writes the small library used for GUI screenshots (names from the approved mockup). */
void generateShowcase (const std::filesystem::path& root);
/** Demo collections for screenshots: the groups, projects and smart folders shown in the mockup's
    sidebar, filled with showcase samples (run after scanning the showcase library). */
void seedShowcaseCollections (sv::db::Database& db);
}
