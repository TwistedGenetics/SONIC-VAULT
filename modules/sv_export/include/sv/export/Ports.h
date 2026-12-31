#pragma once
// What sv_export needs from other modules. The collection tree is contract C3 (collections/1.0, Stream B),
// used directly through sv_contracts; the item catalogue is a port owned here, filled at integration by
// the lead's adapter over sample_files and Stream C's virtual_samples.
#include "sv/contracts/Collections.h"
#include "sv/export/Errors.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

// ---- C3 collections/1.0 (provider: Stream B) ----
using NodeKind = contracts::NodeKind;
using NodeId = contracts::NodeId;
using ItemRef = contracts::ItemRef;
using NodeInfo = contracts::NodeInfo;
using CollectionStore = contracts::CollectionStore;

// ---- Item descriptions (catalogue rows from the lead, virtual samples from Stream C) ----

/** Phase 1 measurements of a source file, as the catalogue holds them (sample_features); a value is
 *  absent when Phase 1 did not measure it. They describe the source's own audio, so they apply to a copy
 *  (byte for byte the source) and not to a render or a conversion. Used by pack QA (F-21). */
struct SourceMeasurements
{
    std::optional<double> truePeakDbtp;            // true_peak_dbtp
    std::optional<double> loudnessMaxMomentary;    // loudness_max_momentary, LUFS (measured for short one-shots too)
    std::optional<double> dcOffset;                // dc_offset: mean, linear, worst channel
    std::optional<std::int64_t> clippedSamples;    // clipped_samples: runs at or above full scale
    std::optional<double> leadSilenceMs;           // lead_silence_ms
};

struct ItemInfo
{
    ItemRef ref;
    std::string name;                     // virtual sample name, or the original's file name without extension
    std::string originalFileName;         // the source file's name with extension
    std::filesystem::path sourcePath;     // absolute path of the source file (read-only)
    std::string sourceContentHash;        // C1 hash text "xxh3-128:<32 hex>" of the file's bytes (sample_files.content_hash)
    std::string sourcePcmHash;            // C1 hash text of the canonical PCM (sample_files.audio_hash, sv-pcm-f32le/1)
    std::string recipeHash;               // virtual samples: SHA-256 hex of the canonical recipe
    /** Virtual samples (D-59, ADR-0037): the established root note of the source, before the recipe moves it; what the file states when
        the recipe holds none. rootMidi is that note as the file states it, moved by the recipe (names, kits, programs, pack QA). */
    std::optional<int> sourceRoot;
    /** Virtual samples with a rootMidi: that note before the recipe's repitch (the recipe's own root, else sourceRoot). Only the automatic
        program layout reads it, so that hits which share a root stay a drum kit however each was repitched (lead, 23 December 2026). */
    std::optional<int> rootBeforeRepitch;
    std::optional<std::string> category;
    std::optional<double> tempo;
    std::optional<std::string> key;
    std::optional<int> rootMidi;
    std::optional<std::string> type;      // one-shot, loop, ...
    std::string container = "wav";       // source container, lower case
    double sampleRate = 44100;
    int bitDepth = 16;
    bool isFloat = false;
    int channels = 2;
    std::int64_t frames = 0;
    std::uint64_t bytes = 0;              // source file size
    bool online = true;
    /** An edited sound that is not in the library (a break's slices on their way out, D-74): the original it is made from. ref.id is then
        negative, means nothing outside this export, and is never written to the database. */
    std::optional<std::int64_t> unsavedOf;
    std::optional<SourceMeasurements> measured;   // originals the catalogue has measured; never for virtual samples
};

class ItemCatalogue
{
public:
    virtual ~ItemCatalogue() = default;
    virtual Result<ItemInfo> describe (const ItemRef&) const = 0;
};

} // namespace sv::exp
