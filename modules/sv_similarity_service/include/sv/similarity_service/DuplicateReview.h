#pragma once
// The library-wide duplicate review (SV-BETA-010, D-57): every group of files that are certainly the same, in the two
// exact classes only, which are never mixed:
// - "Identical file": the same bytes (equal content hash);
// - "Same audio": the same decoded audio (equal audio hash) in files whose bytes differ (tags, another container). A
//   group lists every file with that audio and says which of them are byte for byte the same (`version`).
// Near duplicates, repitched copies, other notes and similar sounds are never listed here (E-Q3 is not answered).
//
// It reads the catalogue only: hashes a scan recorded, so a file changed since then is listed as it was. Files marked
// missing, files in the trash and disabled libraries are left out, as Library Health and the Similar tab do; a file on a
// drive that is not connected is listed and says so. Nothing here deletes, moves or replaces
// a file or changes its name.
//
// "Keep this one" is a note to yourself: at most one file per group. It is remembered in the library database (app_meta,
// key "duplicate_choice/<class>/<hash>", value the sample's uuid, empty when taken back), so a backup has it. It has no
// effect on any file, and a note about a file that has left the group is not shown.
#include "sv/core/Result.h"
#include "sv/similarity/Classification.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::similarity::service {

struct ReviewCopy
{
    std::int64_t sampleId = 0, libraryId = 0;
    std::string uuid, filename, folder, library;   // folder: library-relative, "" at the library's top
    std::filesystem::path path;                    // where Reveal in Finder points
    bool available = false;                        // false: its drive is not connected, or its alias leads nowhere
    std::string unavailableReason;                 // then: why, in plain words
    std::int64_t sizeBytes = -1, durationMs = -1;
    int version = 1;                               // same audio: files with the same number have the same bytes
    bool chosen = false;                           // you marked it "keep this one"
};

struct ReviewGroup
{
    Classification kind = Classification::identicalFile;   // identicalFile or sameAudio
    std::string key;                                       // the hash the copies share (hex)
    int versions = 1;                                      // same audio: how many different files (by bytes)
    std::vector<ReviewCopy> copies;                        // two or more, by library and path
};

struct ReviewFilter
{
    std::optional<Classification> kind;    // nothing: both classes, identical files first
    std::string text;                      // a file name, folder or library contains this (any case); the whole group is shown
    std::size_t maxGroups = 5000;
};

struct DuplicateReview
{
    std::vector<ReviewGroup> groups;
    // the whole library, whatever the filter
    std::int64_t identicalGroups = 0, identicalFiles = 0, sameAudioGroups = 0, sameAudioFiles = 0;
    std::int64_t matching = 0;             // groups the filter matches (more than groups.size() when cut at maxGroups)
    std::int64_t notScanned = 0;           // files without a content hash yet: not compared
};

/** Reads the groups. A worker's read-only connection, never the message thread. */
DuplicateReview reviewDuplicates (db::Database& conn, const ReviewFilter& filter = {});

/** Remembers which file of a group you want to keep, or (nothing) takes the note back. Changes no file and no sample.
    Errors: not_in_group (the sample does not have that hash), not_a_class, write_failed. `conn` is a writer. */
sv::Result<void> chooseToKeep (db::Database& conn, Classification kind, const std::string& key, std::optional<std::int64_t> sampleId);

} // namespace sv::similarity::service
