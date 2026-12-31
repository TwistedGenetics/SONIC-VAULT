#pragma once
// Automated export validation (F-21 as automated validation; D-51): after an export, every file it wrote is
// read back and checked against the plan and the job's outcomes. Read-only: the checks open files for
// reading through ExportFs and never write, rename or delete anything.
//
// Per audio item written (`done`):
//  - present: the file is in the pack (folder), or the entry is in the ZIP;
//  - bytes and sha256: equal to what the export recorded for it (the manifest's output_bytes and
//    output_sha256);
//  - content_hash (copies): the xxh3-128 of the written bytes equals the source's, as the catalogue pinned
//    it, so a copy is byte for byte its source;
//  - container, sample_rate, bit_depth, float, channels: read from the file's own RIFF header (this module's
//    reader, not the writer's code) and compared with the format the plan said the item is written in
//    (outputFormatFor). For a copy in a container this module has no header reader for (AIFF, FLAC), they
//    are shown by the content hash: the bytes are the source's. A copy of a WAV whose format the reader does not
//    read (ADPCM and others) is checked by its bytes only (0.2): when they are the source's, notRun says "copied
//    exactly; its format is not checked"; when they are not, the file fails as before;
//  - frames: the header's length against the plan's: a copy, the source's frames; a conversion of an
//    original, round-half-even(frames x output rate / source rate) (the documented rule, computed here, not
//    taken from the renderer); a virtual sample's render has no length rule here (the recipe's length is
//    the renderer's), so its check is that the header and the decoder agree;
//  - decode (folder exports, when a decoder is given; C1's PcmReader at integration): the file decodes,
//    with the header's channels, rate and frames.
// Per program written: present, bytes and sha256 as recorded, and every sample it names exists in the pack. A MIDI file
// (Break Out, D-73) names none: it must begin as a MIDI file instead.
// The manifest: present where the settings put it, JSON of format export-manifest/1.1, listing every item.
// A ZIP is read sequentially (local headers; the exporter writes sizes there): each entry's CRC-32 is
// checked as well, and nothing is extracted to disk.
//
// Missing data is an error, never a pass (rule 5): an expected value the plan does not have (a copy whose
// source content hash was not pinned, an unknown source rate) is an `error` check. A check that cannot run
// at all is listed in `notRun` with its reason, and is never counted as passed.
#include "sv/export/Exporter.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

inline constexpr const char* exportVerifyVersion = "export-verify/0.2";

/** ExtraFile::kind of a MIDI file. */
inline constexpr const char* midiProgramKind = "mid";

/** What an independent decoder reads from a written file. */
struct DecodedAudio
{
    int channels = 0;
    double sampleRate = 0;
    std::int64_t frames = 0;
};
using AudioDecoder = std::function<Result<DecodedAudio> (const std::filesystem::path&)>;

enum class VerifyOutcome { pass, fail, error };
const char* verifyOutcomeName (VerifyOutcome);

struct VerifyCheck
{
    std::string check;            // present, bytes, sha256, crc32, content_hash, container, sample_rate, bit_depth,
                                  // float, channels, frames, frames_consistent, decode, references, manifest
    VerifyOutcome outcome = VerifyOutcome::error;
    std::string expected, found;  // as text, for the report
};

struct VerifiedFile
{
    std::optional<std::size_t> item;   // the plan item; empty for a program or the manifest
    std::string path;                  // relative to the destination: "<root>/<relative path>", or the beside manifest's name
    std::string kind;                  // audio, program, manifest
    std::vector<VerifyCheck> checks;
    bool passed() const;
};

struct VerifyReport
{
    std::string version = exportVerifyVersion;
    std::vector<VerifiedFile> files;
    std::vector<std::string> notRun;   // checks that did not run, each with its reason
    std::size_t checks = 0, failed = 0, errors = 0;
    std::size_t filesPassed() const;
    /** Every file passed, nothing failed or errored, and at least one file was checked. */
    bool passed() const;
    /** One line: "<n> files read back: <n> passed, <n> checks failed, <n> errors". */
    std::string summary() const;
    /** The report as JSON (exportVerifyVersion), for the job report and the app's results. */
    std::string json() const;
};

/** Reads back what `report` says was written. `decode` may be empty: the decode check then does not run
 *  and notRun says so. Nothing is written. */
VerifyReport verifyExport (const ExportPlan&, const ExportReport&, TargetKind, ExportFs&, const AudioDecoder& decode);

/** Round half to even of frames x to / from: the length of a sample-rate conversion (the documented rule). */
std::int64_t convertedLength (std::int64_t frames, double fromRate, double toRate);

} // namespace sv::exp
