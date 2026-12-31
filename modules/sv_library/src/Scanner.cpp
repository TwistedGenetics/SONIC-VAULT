#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/library/Changes.h"
#include "sv/library/Discovery.h"
#include "sv/library/SamplePaths.h"
#include "sv/library/ml_Suggestions.h"
#include "sv/analysis/Features.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/audio_io/Peaks.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Log.h"
#include "sv/core/ThreadPool.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace sv::library {
namespace fs = std::filesystem;

bool recordsAudioHashSuccessions (db::Database& db)
{
    return db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'audio_hash_successions'") == 1
           && db.scalarInt ("SELECT count(*) FROM pragma_table_info('sample_files') WHERE name IN ('audio_hash_method', 'audio_hash_decoder')") == 2;
}

std::vector<AudioHashSuccession> audioHashSuccessions (db::Database& db, std::int64_t afterId)
{
    std::vector<AudioHashSuccession> out;
    if (! recordsAudioHashSuccessions (db)) return out;
    auto st = db.prepare ("SELECT id, sample_id, content_hash, old_audio_hash, new_audio_hash, COALESCE(old_hash_method, ''), new_hash_method,"
                          " COALESCE(old_decoder, ''), new_decoder, COALESCE(old_decode_version, ''), new_decode_version, evidence, recorded_at"
                          " FROM audio_hash_successions WHERE id > ?1 ORDER BY id");
    st.bind (1, afterId);
    auto copy = [] (const std::vector<std::uint8_t>& b, std::array<std::uint8_t, 16>& to) { if (b.size() == 16) std::copy (b.begin(), b.end(), to.begin()); };
    while (st.step())
    {
        AudioHashSuccession a;
        a.id = st.int64 (0);
        a.sampleId = st.int64 (1);
        copy (st.blob (2), a.contentHash);
        copy (st.blob (3), a.oldAudioHash);
        copy (st.blob (4), a.newAudioHash);
        a.oldHashMethod = st.text (5); a.newHashMethod = st.text (6);
        a.oldDecoder = st.text (7); a.newDecoder = st.text (8);
        a.oldDecodeVersion = st.text (9); a.newDecodeVersion = st.text (10);
        a.evidence = st.text (11);
        a.recordedAt = st.text (12);
        out.push_back (std::move (a));
    }
    return out;
}

double ScanProgress::etaSeconds() const
{
    const double elapsed = analysisElapsed();
    const auto done = analysed.load() + failed.load();
    const auto todo = queued.load() - done;
    if (elapsed <= 0 || done < 8 || todo <= 0) return todo <= 0 ? 0 : -1;
    const double rate = (double) done / std::max (1e-3, elapsed);
    return (double) todo / rate;
}

double ScanProgress::analysisElapsed() const
{
    const double since = analysingSince.load();
    return analysisSeconds.load() + (since > 0 ? monotonicSeconds() - since : 0.0);
}

std::unique_ptr<db::Database> openPeaksDatabase (const fs::path& file)
{
    fs::create_directories (file.parent_path());
    auto db = db::Database::open (file);
    db->exec ("CREATE TABLE IF NOT EXISTS peaks (audio_hash BLOB PRIMARY KEY, version INTEGER NOT NULL, data BLOB NOT NULL) WITHOUT ROWID");
    return db;
}

std::optional<std::vector<std::uint8_t>> readPeaks (db::Database& peaksDb, const std::vector<std::uint8_t>& hash)
{
    auto st = peaksDb.prepare ("SELECT data FROM peaks WHERE audio_hash = ?1 AND version = ?2");
    st.bindBlob (1, hash.data(), hash.size()).bind (2, audio::OverviewPeaks::version);
    if (! st.step()) return std::nullopt;
    return st.blob (0);
}

namespace {

struct WorkItem
{
    std::int64_t sampleId = 0;
    fs::path file;
    std::string relPath, extension;
    std::vector<std::string> folders;
    std::string libraryPurpose = "samples";
    bool remeasure = false;   // unchanged and analysed: queued only because a measurement's version changed (or a full scan)
    std::string storedHashMethod;   // D-46: the method of the row's audio_hash (empty: none, or not recorded)
};

struct Result
{
    WorkItem item;
    bool ok = false;
    std::string errorCode, errorDetail, attempts;   // attempts: decoders tried (SV-R14)
    std::string unexpected;                 // an exception while it was analysed: nothing is stored (SV-ENG-012)
    audio::AudioInfo info;
    Hash128 contentHash, audioHash;
    bool haveContentHash = false;
    std::string hashMethod;                 // D-46: the method of audioHash
    Hash128 storedMethodHash;               // D-46: the stored hash's method over this decode, when computable
    bool haveStoredMethodHash = false;
    std::int64_t fileBytes = 0;
    std::vector<std::uint8_t> peaks;
    analysis::Features features;
    ParsedName parsed;
    ContentTypeResult content;
    std::int64_t headerFrames = -1;     // what the header declared, to spot truncated files
};

std::int64_t mtimeTicks (const fs::path& p) { return fileModificationTicks (p); }   // shared with change checks (SV-R25)

/** The file's size and time as they go into its row. Asked just before the transaction that writes the row, never inside it: a slow drive
    would hold the write lock (SV-R26, D-74). */
struct FileStat { std::int64_t size = 0, mtime = 0; };
FileStat statOf (const db::Database& db, const Result& r, const ScanOptions& opts)
{
    if (opts.onFileStatForTests) opts.onFileStatForTests (db.inTransaction());
    std::error_code ec;
    return { (std::int64_t) fs::file_size (r.item.file, ec), mtimeTicks (r.item.file) };
}

// ---- D-46: audio-hash successions (Stream A; schema/proposed/A-audio-hash-successions.sql) ------------------------
constexpr const char* pcmHashMethod1 = "sv-pcm-f32le/1";   // C1's pcmHash (sv/contracts/PcmAccess.h), the scanner's audio_hash
/** The method this scan hashes decoded audio with. */
std::string scanHashMethod (const ScanOptions& o) { return o.pcmHashMethodForTests.empty() ? std::string (pcmHashMethod1) : o.pcmHashMethodForTests; }
/** Every PCM-hash method that ever shipped stays computable (DECODER-CHANGE-CARRY-OVER.md section 3.1): only
    sv-pcm-f32le/1 so far; in tests also their stand-in for a future method. */
bool computableHashMethod (const std::string& method, const ScanOptions& o) { return method == pcmHashMethod1 || (! o.pcmHashMethodForTests.empty() && method == o.pcmHashMethodForTests); }

/** After the row's update, in the same transaction: the hash's method and decoder, and a succession when the file's
    bytes are unchanged and its audio hash is not. */
void recordSuccession (db::Database& db, const Result& r, bool hadHashes, const std::vector<std::uint8_t>& oldContent, const std::vector<std::uint8_t>& oldAudio,
                       const std::optional<std::string>& oldMethod, const std::optional<std::string>& oldDecoder,
                       const std::optional<std::string>& oldDecode, const std::string& now)
{
    db.prepare ("UPDATE sample_files SET audio_hash_method = ?2, audio_hash_decoder = ?3 WHERE id = ?1")
        .bind (1, r.item.sampleId).bind (2, r.hashMethod).bind (3, r.info.decoder).exec();
    auto same = [] (const std::vector<std::uint8_t>& a, const Hash128& b) { return a.size() == 16 && std::equal (a.begin(), a.end(), b.bytes.begin()); };
    if (! hadHashes || ! r.haveContentHash || ! same (oldContent, r.contentHash) || same (oldAudio, r.audioHash) || oldAudio.size() != 16) return;
    // The evidence: the old method over the new decode. The same method gives the new hash, so the frames changed;
    // another computable method is compared; an unknown or unrecorded one cannot be checked.
    const char* evidence = "not_checked";
    if (oldMethod && *oldMethod == r.hashMethod) evidence = "frames_differ";
    else if (oldMethod && r.haveStoredMethodHash) evidence = same (oldAudio, r.storedMethodHash) ? "frames_identical" : "frames_differ";
    db.prepare ("INSERT INTO audio_hash_successions (sample_id, content_hash, old_audio_hash, new_audio_hash, old_hash_method, new_hash_method,"
                " old_decoder, new_decoder, old_decode_version, new_decode_version, evidence, recorded_at)"
                " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12)")
        .bind (1, r.item.sampleId).bindBlob (2, r.contentHash.bytes.data(), 16).bindBlob (3, oldAudio.data(), 16).bindBlob (4, r.audioHash.bytes.data(), 16)
        .bindOpt (5, oldMethod).bind (6, r.hashMethod).bindOpt (7, oldDecoder).bind (8, r.info.decoder).bindOpt (9, oldDecode)
        .bind (10, std::string (audio::decodeStageVersion)).bind (11, std::string (evidence)).bind (12, now).exec();
}

Result analyseOne (const WorkItem& item, const Vocabulary& vocab, const ScanOptions& opts)
{
    Result r;
    r.item = item;
    std::string stem = pathToUtf8 (item.file.stem());
    r.parsed = parseName (vocab, stem, item.folders);

    std::string err;
    std::unique_ptr<audio::AudioReader> reader;
    std::error_code ec;
    const auto size = fs::file_size (item.file, ec);
    if (! ec) r.fileBytes = (std::int64_t) size;
    const std::uint64_t maxInMemory = opts.maxInMemoryBytes;
    // A cloud placeholder (iCloud Drive, Dropbox, OneDrive online-only) must not be read: reading
    // would download it (SV-R14).
    if (audio::isCloudPlaceholder (item.file))
    {
        r.errorCode = "cloud_placeholder";
        r.errorDetail = "stored in the cloud and not downloaded to this Mac; download it in Finder to analyse it";
        return r;
    }
    audio::OpenFailure failure;
    if (! ec && size <= maxInMemory && audio::canDecodeFromMemory (item.extension))
    {
        if (auto bytes = audio::readFileBytes (item.file, maxInMemory, &err))
        {
            r.contentHash = xxh3_128 ((*bytes)->data(), (*bytes)->size());
            r.haveContentHash = true;
            reader = audio::openRobust (item.file, &*bytes, item.extension, &failure);
        }
        else { r.errorCode = "read_error"; r.errorDetail = err; return r; }
    }
    if (! reader && ! r.haveContentHash)
    {
        // Platform decoders and very large files: hash the bytes in a separate streaming pass.
        std::ifstream in (item.file, std::ios::binary);
        if (in)
        {
            Xxh3Stream h;
            std::vector<char> buf (1 << 20);
            while (in) { in.read (buf.data(), (std::streamsize) buf.size()); if (in.gcount() > 0) h.update (buf.data(), (std::size_t) in.gcount()); }
            r.contentHash = h.digest();
            r.haveContentHash = true;
        }
        reader = audio::openRobust (item.file, nullptr, item.extension, &failure);
    }
    if (! reader) { r.errorCode = failure.code.empty() ? "decode_error" : failure.code; r.errorDetail = failure.detail; r.attempts = failure.attempts; return r; }

    r.info = reader->info();
    r.attempts = "opened with " + r.info.decoder;
    const int ch = std::max (1, r.info.channels);
    // Resource limits: malformed headers must not drive allocation or decode time (SV-R02).
    if (r.info.sampleRate < 1000 || r.info.sampleRate > 768000 || r.info.channels <= 0 || r.info.channels > opts.maxChannels)
    { r.errorCode = "bad_format"; r.errorDetail = "implausible format: " + std::to_string (r.info.channels) + " channels at " + std::to_string (r.info.sampleRate) + " Hz"; return r; }
    // Decoding stops if it runs past what any audio format could store in this many bytes (a
    // malformed stream decoding forever), or past the absolute duration limit (SV-R02, SV-R14).
    const std::int64_t frameLimit = (std::int64_t) (opts.maxDurationSeconds * r.info.sampleRate);
    const std::int64_t plausibleFrames = (std::int64_t) ((double) std::max<std::int64_t> (r.fileBytes, 1) * 256.0 / ch) + (std::int64_t) r.info.sampleRate * 10;
    r.headerFrames = r.info.frames;
    // C1's pcmHash (PcmAccess.h): "<method>:<rate>:<channels>", then the frames. D-46: when the row's audio_hash was
    // made by another method this build can compute, that one is computed over the same frames too, for the
    // succession's evidence.
    r.hashMethod = scanHashMethod (opts);
    Xxh3Stream pcm, stored;
    const auto header = [&] (const std::string& method) { return method + ":" + std::to_string (r.info.sampleRate) + ":" + std::to_string (ch); };
    const std::string mainHeader = header (r.hashMethod);
    pcm.update (mainHeader.data(), mainHeader.size());
    const bool second = ! item.storedHashMethod.empty() && item.storedHashMethod != r.hashMethod && computableHashMethod (item.storedHashMethod, opts);
    if (second) { const std::string storedHeader = header (item.storedHashMethod); stored.update (storedHeader.data(), storedHeader.size()); }
    audio::PeakBuilder peaks (ch);
    const std::string& codec = r.info.codec;
    const bool lossy = codec == "mp3" || codec == "vorbis" || codec == "aac" || codec == "opus" || r.info.container == "mp3" || r.info.container == "ogg";
    analysis::Analyser analyser (r.info.sampleRate, ch, { lossy ? 0 : r.info.bitDepth, r.info.isFloat, lossy });
    std::vector<float> block ((std::size_t) 8192 * (std::size_t) ch);
    std::int64_t frames = 0;
    for (;;)
    {
        const auto got = reader->read (block.data(), 8192);
        if (got <= 0) break;
        if (opts.decodedFramesForTests) opts.decodedFramesForTests (block.data(), got, ch);
        pcm.update (block.data(), (std::size_t) got * (std::size_t) ch * sizeof (float));
        if (second) stored.update (block.data(), (std::size_t) got * (std::size_t) ch * sizeof (float));
        peaks.add (block.data(), got);
        analyser.add (block.data(), got);
        frames += got;
        if (frames > frameLimit)
        { r.errorCode = "too_long"; r.errorDetail = "longer than the " + std::to_string ((int) (opts.maxDurationSeconds / 3600)) + "-hour analysis limit"; return r; }
        if (frames > plausibleFrames)
        { r.errorCode = "decode_error"; r.errorDetail = "the decoder produced more audio than a file of this size can hold (malformed stream)"; return r; }
    }
    if (frames == 0) { r.errorCode = "empty"; r.errorDetail = "no audio frames"; return r; }
    r.info.frames = frames;
    r.audioHash = pcm.digest();
    if (second) { r.storedMethodHash = stored.digest(); r.haveStoredMethodHash = true; }
    r.peaks = peaks.finish().encode();
    r.features = analyser.finish();
    r.content = classifyContent ({ stem, &item.folders, r.features.durationMs, item.libraryPurpose, &r.parsed,
                                   r.info.embeddedRootMidi.has_value() || r.info.embeddedBpm.has_value() || r.info.embeddedOneShot.has_value()
                                   || r.info.embeddedLoopJson.has_value() });
    r.ok = true;
    return r;
}

void writeResult (db::Database& db, const Result& r, std::int64_t jobId, bool c4IsMiddleC, bool withPeaks, bool successions, const FileStat& file)
{
    const auto now = nowIso();
    if (! r.ok)
    {
        // 'unsupported': a readable file in a format or state the app cannot analyse; 'corrupt'
        // (shown as unreadable): damaged, truncated or unreadable files (SV-R14).
        db.prepare ("UPDATE sample_files SET status = CASE WHEN ?2 IN ('too_long', 'codec_unsupported', 'cloud_placeholder', 'not_audio') THEN 'unsupported' ELSE 'corrupt' END,"
                    " error_code = ?2, error_detail = ?3, size_bytes = ?4, mtime_ns = ?5, last_probed_at = ?6 WHERE id = ?1")
            .bind (1, r.item.sampleId).bind (2, r.errorCode).bind (3, r.errorDetail).bind (4, file.size).bind (5, file.mtime).bind (6, now).exec();
        db.prepare ("INSERT INTO scan_errors (job_id, sample_id, rel_path, stage, error_code, detail, at) VALUES (?1, ?2, ?3, 'decode', ?4, ?5, ?6)")
            .bind (1, jobId).bind (2, r.item.sampleId).bind (3, r.item.relPath).bind (4, r.errorCode).bind (5, r.errorDetail).bind (6, now).exec();
        // The name is still classified (without a duration), so the file is findable and typed.
        auto user = db.prepare ("SELECT COALESCE(s.content_type_user, ''), l.purpose FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE s.id = ?1");
        user.bind (1, r.item.sampleId);
        const bool hasRow = user.step();
        const std::string userType = hasRow ? user.text (0) : std::string(), purpose = hasRow ? user.text (1) : std::string ("samples");
        const std::string stem = pathToUtf8 (r.item.file.stem());
        const auto ct = classifyContent ({ stem, &r.item.folders, -1.0, purpose, &r.parsed, false });
        db.prepare ("UPDATE sample_files SET content_type = ?2, content_type_confidence = ?3, content_type_reason = ?4 WHERE id = ?1")
            .bind (1, r.item.sampleId).bind (2, ct.type).bind (3, ct.confidence).bind (4, ct.reason).exec();
        ResolveInput in { r.item.sampleId, &r.parsed, nullptr, nullptr, c4IsMiddleC, userType.empty() ? ct.type : userType };
        in.referenceLibrary = purpose == "reference";
        resolveSample (db, in);
        refreshSearchText (db, r.item.sampleId);
        // SV-R22: the failure is recorded with the decode version and what was tried, so an error
        // from an older build is shown as outdated and retried, never as a current diagnosis.
        recordStage (db, r.item.sampleId, "decode", "failed",
                     r.errorCode + (r.errorDetail.empty() ? "" : ": " + r.errorDetail) + (r.attempts.empty() ? "" : "; tried: " + r.attempts));
        recordStage (db, r.item.sampleId, "filename", "complete");
        recordStage (db, r.item.sampleId, "folder", "complete");
        recordStage (db, r.item.sampleId, "content_type", ct.type == "unknown" ? "unavailable" : "complete", ct.reason);
        return;
    }
    // D-46: the row as the previous decode left it, read before the update, in the same transaction.
    struct Before { bool have = false; std::vector<std::uint8_t> content, audio; std::optional<std::string> method, decoder, decode; };
    Before old;
    if (successions)
    {
        auto o = db.prepare ("SELECT content_hash, audio_hash, audio_hash_method, audio_hash_decoder,"
                             " (SELECT version FROM analysis_stages WHERE sample_id = ?1 AND stage = 'decode') FROM sample_files WHERE id = ?1");
        o.bind (1, r.item.sampleId);
        if (o.step() && ! o.isNull (0) && ! o.isNull (1))
        {
            old.have = true;
            old.content = o.blob (0);
            old.audio = o.blob (1);
            old.method = o.optText (2);
            old.decoder = o.optText (3);
            old.decode = o.optText (4);
        }
    }
    const auto& i = r.info;
    auto up = db.prepare ("UPDATE sample_files SET size_bytes = ?2, mtime_ns = ?3, content_hash = ?4, audio_hash = ?5, container = ?6, codec = ?7,"
                          " sample_rate = ?8, bit_depth = ?9, is_float = ?10, channels = ?11, frames = ?12, duration_ms = ?13,"
                          " embedded_root_midi = ?14, embedded_bpm = ?15, embedded_loop = ?16, status = 'analysed', scan_stage = 3,"
                          " last_seen_at = ?17, last_probed_at = ?17, last_analysed_at = ?17, error_code = NULL, error_detail = NULL,"
                          " peaks_version = ?18, content_type = ?19, content_type_confidence = ?20, content_type_reason = ?21 WHERE id = ?1");
    up.bind (1, r.item.sampleId).bind (2, file.size).bind (3, file.mtime);
    up.bindBlob (4, r.contentHash.bytes.data(), 16).bindBlob (5, r.audioHash.bytes.data(), 16);
    up.bind (6, i.container).bind (7, i.codec).bind (8, i.sampleRate);
    if (i.bitDepth > 0) up.bind (9, i.bitDepth); else up.bindNull (9);
    up.bind (10, i.isFloat ? 1 : 0).bind (11, i.channels).bind (12, i.frames).bind (13, (std::int64_t) std::llround (r.features.durationMs));
    up.bindOpt (14, i.embeddedRootMidi).bindOpt (15, i.embeddedBpm).bindOpt (16, i.embeddedLoopJson).bind (17, now).bind (18, audio::OverviewPeaks::version);
    up.bind (19, r.content.type).bind (20, r.content.confidence).bind (21, r.content.reason);
    up.exec();
    if (successions) recordSuccession (db, r, old.have, old.content, old.audio, old.method, old.decoder, old.decode, now);

    const auto& f = r.features;
    auto fe = db.prepare ("INSERT OR REPLACE INTO sample_features (sample_id, algo_version, analysed_at, peak_dbfs, true_peak_dbtp, rms_dbfs, loudness_lufs,"
                          " loudness_max_momentary, loudness_range_lu, crest_factor_db, dc_offset, clipped_samples, lead_silence_ms, tail_silence_ms,"
                          " f0_hz, f0_confidence, pitch_stability_cents, detected_midi, pitch_gate, extra_json,"
                          " clip_status, full_scale_samples, max_full_scale_run, hard_clip_events,"
                          " clip_event_density, clip_affected_pct, clip_longest_ms, dc_uncertainty, dc_method)"
                          " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17, ?18, ?19, ?20, ?21, ?22, ?23, ?24,"
                          " ?25, ?26, ?27, ?28, ?29)");
    fe.bind (1, r.item.sampleId).bind (2, f.algoVersion).bind (3, now).bindOpt (4, f.peakDbfs).bindOpt (5, f.truePeakDbtp).bindOpt (6, f.rmsDbfs)
      .bindOpt (7, f.loudnessLufs).bindOpt (8, f.loudnessMaxMomentary).bindOpt (9, f.loudnessRangeLu).bindOpt (10, f.crestFactorDb)
      .bind (11, f.dcOffset).bind (12, f.clippedSamples).bind (13, f.leadSilenceMs).bind (14, f.tailSilenceMs)
      .bindOpt (15, f.f0Hz).bindOpt (16, f.f0Confidence).bindOpt (17, f.pitchStabilityCents).bindOpt (18, f.detectedMidi).bind (19, f.pitchGate)
      .bind (20, [&]
      {
          // SV-R12: how loudness was measured, and why integrated loudness may be missing.
          json::Value x = json::Value::object();
          x.set ("decoder", i.decoder);
          // Mono is measured as dual mono (+3.01 dB against a single channel); see docs/registers/engineering-issues.md.
          x.set ("loudness_convention", i.channels == 1 ? "BS.1770-4, dual mono" : i.channels == 2 ? "BS.1770-4, stereo" : "BS.1770-4, multichannel");
          if (f.durationMs < 400) x.set ("loudness_note", "under 400 ms: no gating block");
          else if (f.durationMs < 3000) x.set ("loudness_note", "under 3 s: few gating blocks");
          // SV-R14: valid audio is analysed even when the header promised more than the file holds.
          if (r.headerFrames > 0 && i.frames < r.headerFrames - std::max<std::int64_t> (r.headerFrames / 100, 64))
              x.set ("warning", "truncated: the header declares " + std::to_string (r.headerFrames) + " frames, the file holds " + std::to_string (i.frames));
          // Round 4 (Q1, Q2): measurements per channel.
          json::Value chans = json::Value::array();
          for (const auto& c : f.channels)
          {
              json::Value o = json::Value::object();
              o.set ("peak", c.peak);
              if (c.truePeakDbtp) o.set ("true_peak_dbtp", *c.truePeakDbtp);
              o.set ("dc", c.dc); o.set ("dc_uncertainty", c.dcUncertainty); o.set ("dc_method", c.dcMethod);
              o.set ("clip_events", c.clipEvents); o.set ("clip_samples", c.clipSamples);
              o.set ("longest_plateau", c.longestPlateau); o.set ("full_scale_samples", c.fullScaleSamples);
              chans.push (std::move (o));
          }
          x.set ("channels", std::move (chans));
          return json::write (x);
      }());
    fe.bind (21, f.clipStatus).bind (22, f.fullScaleSamples).bind (23, f.maxFullScaleRun).bind (24, f.hardClipEvents)
      .bind (25, f.clipEventDensity).bind (26, f.clipAffectedPercent).bind (27, f.clipLongestMs).bind (28, f.dcUncertainty);
    if (f.dcMethod.empty()) fe.bindNull (29); else fe.bind (29, f.dcMethod);
    fe.exec();

    ResolveInput in { r.item.sampleId, &r.parsed, &r.info, &r.features, c4IsMiddleC, {} };
    // A type you set wins over the automatic one (SV-R13), here as in search.
    auto user = db.prepare ("SELECT content_type_user FROM sample_files WHERE id = ?1 AND content_type_user IS NOT NULL");
    user.bind (1, r.item.sampleId);
    in.contentType = user.step() ? user.text (0) : r.content.type;
    in.referenceLibrary = r.item.libraryPurpose == "reference";
    resolveSample (db, in);
    refreshSearchText (db, r.item.sampleId);

    // SV-R22: every result of this pass, at this build's versions.
    recordStage (db, r.item.sampleId, "decode", "complete", r.attempts);
    recordStage (db, r.item.sampleId, "filename", "complete");
    recordStage (db, r.item.sampleId, "folder", "complete");
    recordStage (db, r.item.sampleId, "content_type", r.content.type == "unknown" ? "unavailable" : "complete", r.content.reason);
    recordStage (db, r.item.sampleId, "pitch", f.pitchGate == "too_short" || f.pitchGate == "silent" ? "unavailable" : "complete", f.pitchGate);
    recordStage (db, r.item.sampleId, "clipping", f.clipStatus == "inconclusive" ? "unavailable" : "complete", f.clipStatus);
    recordStage (db, r.item.sampleId, "dc", "complete", f.dcMethod);
    recordStage (db, r.item.sampleId, "loudness", f.loudnessLufs ? "complete" : "unavailable", f.loudnessLufs ? "" : "too short or silent for integrated loudness");
    if (withPeaks) recordStage (db, r.item.sampleId, "peaks", "complete");
}

} // namespace

Scanner::Scanner (fs::path file, ScanOptions o) : dbFile (std::move (file)), opts (std::move (o)) {}
Scanner::~Scanner() { cancel(); wait(); }

void Scanner::start (std::int64_t libraryId)
{
    wait();
    cancelFlag = false; pauseFlag = false;
    prog.discovered = 0; prog.queued = 0; prog.analysed = 0; prog.skipped = 0; prog.failed = 0; prog.missing = 0; prog.bytes = 0; prog.finishedAt = 0;
    prog.metadataTotal = 0; prog.metadataDone = 0; prog.metadataFailed = 0; prog.remeasured = 0; prog.failedUnchanged = 0;
    prog.analysisSeconds = 0; prog.discoverySeconds = 0; prog.metadataSeconds = 0; prog.workerLimitReductions = 0;
    prog.directoriesVisited = 0; prog.directoriesUnreadable = 0; prog.filesSeen = 0; prog.excludedFiles = 0; prog.recognisedByContent = 0;
    prog.suggesting = false; prog.suggestionTotal = 0; prog.suggestionDone = 0; prog.suggestionSeconds = 0;
    prog.state = 1; prog.startedAt = monotonicSeconds(); prog.analysingSince = 0;
    { std::lock_guard<std::mutex> l (m); error.clear(); warningList.clear(); }
    thread = std::thread ([this, libraryId] { run (libraryId); });
}
void Scanner::pause() { pauseFlag = true; if (prog.state == 2) prog.state = 3; }
void Scanner::resume() { pauseFlag = false; if (prog.state == 3) prog.state = 2; }
void Scanner::cancel() { cancelFlag = true; pauseFlag = false; }
void Scanner::wait() { if (thread.joinable()) thread.join(); }
bool Scanner::running() const { const int s = prog.state; return (s >= 1 && s <= 3) || s == 7; }
std::string Scanner::lastError() const { std::lock_guard<std::mutex> l (m); return error; }
std::vector<std::string> Scanner::warnings() const { std::lock_guard<std::mutex> l (m); return warningList; }

/** Analyse Selected Samples (D-57 section 5): the suggestion pass, with its frozen methods, for the chosen files. */
void Scanner::measureSelected (db::Database& db)
{
    MeasureReport r;
    r.requested = (std::int64_t) opts.measureOnly.size();
    const auto due = outdatedSuggestionSamples (db, opts.measureOnly);
    r.alreadyMeasured = r.requested - (std::int64_t) due.size();
    prog.state = pauseFlag ? 3 : 2;
    prog.suggesting = true;
    workerMax = (int) (opts.threads ? opts.threads : ThreadPool::defaultThreadCount());
    if (workerLimit.load() <= 0 || workerLimit.load() > workerMax.load()) workerLimit = workerMax.load();
    const double t0 = monotonicSeconds();
    const std::unordered_set<std::int64_t> only (due.begin(), due.end());
    if (! only.empty() && ! cancelFlag)
    {
        SuggestionControl c;
        c.threads = opts.threads;
        c.cancel = &cancelFlag; c.pause = &pauseFlag;
        c.workerLimit = &workerLimit; c.activeWorkers = &activeWorkers;
        c.total = &prog.suggestionTotal; c.done = &prog.suggestionDone;
        c.onlySamples = &only;
        runSuggestionPass (db, c);
    }
    const auto left = outdatedSuggestionSamples (db, due);
    r.measured = (std::int64_t) (due.size() - left.size());
    r.cancelled = cancelFlag;
    // Every file that was asked for and not measured is named, with the reason.
    std::set<std::int64_t> online;
    for (const auto& l : listLibraries (db)) if (l.online) online.insert (l.id);
    SamplePaths paths (db);
    auto st = db.prepare ("SELECT s.filename, s.status, s.library_id, l.name, l.enabled, s.audio_hash IS NULL FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE s.id = ?1");
    std::error_code ec;
    for (auto id : left)
    {
        st.reset(); st.bind (1, id);
        if (! st.step()) { r.skipped.push_back ({ "A sample", "it is no longer in the library" }); continue; }
        std::string why;
        if (! online.count (st.int64 (2))) why = "its library \"" + st.text (3) + "\" is offline";
        else if (st.int32 (4) == 0) why = "its library \"" + st.text (3) + "\" is turned off";
        else if (st.text (1) == "missing" || ! paths.sample (id).available() || ! std::filesystem::exists (paths.sample (id).path, ec)) why = "the file is missing";
        else if (st.text (1) == "corrupt" || st.text (1) == "unsupported") why = "the file could not be read";
        else if (st.text (1) != "analysed" || st.int32 (5) != 0) why = "it has not been scanned yet";
        else if (r.cancelled) continue;                                     // not reached: counted, not a fault of the file
        else why = "the file changed since the last scan, or could not be read; scan its library first";
        r.skipped.push_back ({ st.text (0), why });
    }
    prog.suggestionSeconds = monotonicSeconds() - t0;
    prog.suggesting = false;
    std::lock_guard<std::mutex> l (m);
    measured = std::move (r);
}

void Scanner::run (std::int64_t onlyLibrary)
{
    std::unique_ptr<db::Database> db;
    try
    {
        db = db::openLibraryDatabase (dbFile);
        db->keepStatements();                 // the same statements for every file, compiled once and not with the lock held (D-74)
        std::unique_ptr<db::Database> peaksDb;
        if (! opts.peaksDatabase.empty()) peaksDb = openPeaksDatabase (opts.peaksDatabase);
        refreshVolumeStates (*db);
        if (! opts.measureOnly.empty())
        {
            measureSelected (*db);
            prog.finishedAt = monotonicSeconds();
            prog.state = cancelFlag ? 5 : 4;
            return;
        }

        std::unordered_set<std::int64_t> notStored;       // files this scan could not write; they keep what they had (SV-ENG-011, 012)
        // ---- metadata pass (SV-R13, SV-R22): names, folders, content types and labels for every
        // file whose classification is older than this build's, without decoding. Interrupted
        // passes resume: each file's stage versions are written with its labels.
        {
            prog.state = 7;
            const double t0 = monotonicSeconds();
            MetadataFilter mf;
            mf.libraryId = onlyLibrary;
            std::vector<FailedMetadata> notUpdated;
            mf.failed = &notUpdated;
            updateMetadata (*db, mf, opts.c4IsMiddleC, &cancelFlag, &prog.metadataDone, &prog.metadataTotal);
            for (const auto& f : notUpdated) notStored.insert (f.sampleId);
            prog.metadataFailed = (std::int64_t) notStored.size();
            for (const auto& f : notUpdated) log::warning ("names not updated for sample " + std::to_string (f.sampleId) + " (" + f.path + "): " + f.reason);
            prog.metadataSeconds = monotonicSeconds() - t0;
            prog.state = 1;
        }
        const Vocabulary vocab = Vocabulary::load (*db);
        const bool withPeaks = peaksDb != nullptr;
        const auto requiredStages = decodeStages (withPeaks);
        // D-11 option b (ScanOptions::suggestionScope): the files this scan analyses because they are new or
        // changed (also revived and retried ones), over all its libraries; the suggestion pass is limited to them.
        std::unordered_set<std::int64_t> newOrChanged;
        // D-46: whether this database records audio-hash successions (the proposal applied, or its migration).
        const bool successions = recordsAudioHashSuccessions (*db);

        for (const auto& lib : listLibraries (*db))
        {
            if (onlyLibrary != 0 && lib.id != onlyLibrary) continue;
            if (! lib.enabled) continue;              // disabled libraries are kept but not scanned (SV-R19)
            if (cancelFlag) break;
            db->prepare ("INSERT INTO scan_jobs (library_id, kind, state, started_at, updated_at, reason) VALUES (?1, ?2, 'running', ?3, ?3, ?4)")
                .bind (1, lib.id).bind (2, opts.full ? "full" : "incremental").bind (3, nowIso()).bind (4, opts.reason).exec();
            jobId = db->lastInsertId();
            if (! lib.online)
            {
                db->prepare ("UPDATE scan_jobs SET state = 'failed', ended_by = 'offline', finished_at = ?2 WHERE id = ?1").bind (1, jobId.load()).bind (2, nowIso()).exec();
                std::lock_guard<std::mutex> l (m);
                error = "library \"" + lib.name + "\" is offline (" + pathToUtf8 (lib.root) + "); its samples keep their data";
                continue;
            }

            // ---- stage 1: discovery ------------------------------------------------------------
            prog.state = 1;
            const double discoveryStart = monotonicSeconds();
            // A file is current when every measurement of the decode pass is at this build's version
            // (SV-R22); one outdated measurement re-runs the pass for that file, since they share
            // one decode. Classification-only changes were handled by the metadata pass above.
            // SV-R25: a file that failed with this build's decoders is not decoded again while it is
            // unchanged (the result would be the same); it is retried when it changes, when the
            // decoders change, on Re-analyse Every File, or on Retry (which re-queues it). Cloud
            // placeholders are re-checked each scan: that reads no audio, and it notices a download.
            struct Known { std::int64_t id, size, mtime; std::string status, errorCode; bool current, failedCurrent; std::string hashMethod; };
            std::unordered_map<std::string, Known> known;
            {
                std::string cur;
                for (const auto& st : requiredStages)
                    cur += std::string (cur.empty() ? "" : " OR ") + "(a.stage = '" + st + "' AND a.version = '" + currentStageVersion (st) + "')";
                auto st = db->prepare ("SELECT s.id, s.rel_path, s.size_bytes, s.mtime_ns, s.status,"
                                       " (SELECT count(*) FROM analysis_stages a WHERE a.sample_id = s.id AND a.state <> 'failed' AND (" + cur + ")),"
                                       " COALESCE(s.error_code, ''),"
                                       " EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = 'decode' AND a.state = 'failed' AND a.version = '"
                                       + std::string (audio::decodeStageVersion) + "'),"
                                       + std::string (successions ? " COALESCE(s.audio_hash_method, '')" : " ''") +
                                       " FROM sample_files s WHERE s.library_id = ?1");
                st.bind (1, lib.id);
                while (st.step()) known[st.text (1)] = { st.int64 (0), st.int64 (2), st.int64 (3), st.text (4), st.text (6),
                                                          st.int64 (5) == (std::int64_t) requiredStages.size(), st.int64 (7) != 0, st.text (8) };
            }
            std::unordered_map<std::string, std::int64_t> folderIds;
            { auto st = db->prepare ("SELECT id, rel_path FROM folders WHERE library_id = ?1"); st.bind (1, lib.id);
              while (st.step()) folderIds[st.text (1)] = st.int64 (0); }

            std::vector<WorkItem> work;
            std::unordered_set<std::int64_t> seen;
            // SV-R26 (round 6): the walk used to hold one write transaction across up to 500 inserts
            // and all the directory reads between them, so an edit in the interface could wait for the
            // drive. Changes are now buffered and written in short transactions that contain no
            // filesystem calls: at most 200 changes, or what accumulated in 50 ms.
            struct NewFile { std::size_t workIndex; std::string rel, folderRel, leaf, ext; std::int64_t size, mtime; };
            std::vector<NewFile> pendingNew;
            std::vector<std::int64_t> pendingRevived;
            double pendingSince = -1;
            auto insFolder = db->prepare ("INSERT INTO folders (library_id, parent_id, name, rel_path, depth) VALUES (?1, ?2, ?3, ?4, ?5)");
            auto insSample = db->prepare ("INSERT INTO sample_files (uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, status, scan_stage, first_seen_at, last_seen_at, id)"
                                          " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, 'discovered', 0, ?9, ?9, ?10)");
            auto ensureFolder = [&] (const std::string& rel) -> std::int64_t
            {
                if (auto it = folderIds.find (rel); it != folderIds.end()) return it->second;
                std::int64_t parent = folderIds[""];
                std::string cur;
                int depth = 0;
                for (auto& part : split (rel, '/'))
                {
                    cur = cur.empty() ? part : cur + "/" + part;
                    ++depth;
                    if (auto it = folderIds.find (cur); it != folderIds.end()) { parent = it->second; continue; }
                    insFolder.bind (1, lib.id).bind (2, parent).bind (3, part).bind (4, cur).bind (5, depth).exec();
                    parent = db->lastInsertId();
                    folderIds[cur] = parent;
                }
                return parent;
            };
            auto flush = [&]
            {
                if (pendingNew.empty() && pendingRevived.empty()) return;
                db::Transaction t (*db);
                for (const auto id : pendingRevived)
                    db->prepare ("UPDATE sample_files SET status = 'discovered' WHERE id = ?1").bind (1, id).exec();
                const auto now = nowIso();
                auto id = db::nextRowId (*db, db::KeptIds::samples);     // SV-ENG-005: never an id a removed file had
                for (const auto& n : pendingNew)
                {
                    const std::int64_t folderId = ensureFolder (n.folderRel);
                    insSample.bind (1, newUuid()).bind (2, lib.id).bind (3, folderId).bind (4, n.rel).bind (5, n.leaf).bind (6, n.ext)
                             .bind (7, n.size).bind (8, n.mtime).bind (9, now).bind (10, id).exec();
                    work[n.workIndex].sampleId = id;
                    seen.insert (id);
                    refreshSearchText (*db, id);   // searchable by name before analysis finishes
                    ++id;
                }
                t.commit();
                pendingNew.clear();
                pendingRevived.clear();
                pendingSince = -1;
            };
            auto maybeFlush = [&]
            {
                if (pendingSince < 0) pendingSince = monotonicSeconds();
                if (pendingNew.size() + pendingRevived.size() >= 200 || monotonicSeconds() - pendingSince >= 0.05) flush();
            };

            // SV-R42: every directory is read on its own; one that cannot be read is recorded with the
            // system's error and the walk continues (the old walk stopped at the first such error and
            // reported the scan as complete). Every file not taken is counted under a reason.
            DiscoveryReport report;
            DiscoveryOptions dopts;
            dopts.cancelled = [this] { return cancelFlag.load(); };
            dopts.directoryErrorForTests = opts.directoryErrorForTests;
            const std::int64_t visitedBefore = prog.directoriesVisited.load();
            discover (lib.root, dopts, [&] (DiscoveredFile&& f)
            {
                prog.directoriesVisited = visitedBefore + report.directoriesVisited;   // live, for "Finding samples: N in M folders"
                const std::string folderRel = f.rel.find ('/') == std::string::npos ? std::string() : f.rel.substr (0, f.rel.rfind ('/'));
                const std::string leaf = f.rel.substr (f.rel.rfind ('/') == std::string::npos ? 0 : f.rel.rfind ('/') + 1);
                if (opts.onFileFoundForTests) opts.onFileFoundForTests();
                ++prog.discovered;
                WorkItem w { 0, f.path, f.rel, f.decodeAs, folderRel.empty() ? std::vector<std::string>() : split (folderRel, '/'), lib.purpose };
                if (auto k = known.find (f.rel); k != known.end())
                {
                    seen.insert (k->second.id);
                    w.sampleId = k->second.id;
                    w.storedHashMethod = k->second.hashMethod;
                    const bool unchanged = k->second.size == f.size && k->second.mtime == f.mtime;
                    const bool current = k->second.status == "analysed" && k->second.current;
                    if (unchanged && current && ! opts.full) { ++prog.skipped; return; }
                    // A file that could not be read from the disk (no permission, too many open files,
                    // an I/O error, the drive going away) says nothing about the file itself: it is
                    // tried again by every scan, like a file not downloaded from the cloud (SV-R42).
                    const bool knownFailure = (k->second.status == "corrupt" || k->second.status == "unsupported")
                                              && k->second.failedCurrent && k->second.errorCode != "cloud_placeholder"
                                              && k->second.errorCode != "read_error";
                    if (unchanged && knownFailure && ! opts.full) { ++prog.skipped; ++prog.failedUnchanged; return; }
                    if (unchanged && k->second.status == "analysed") { ++prog.remeasured; w.remeasure = true; }
                    if (k->second.status == "missing") { pendingRevived.push_back (k->second.id); maybeFlush(); }
                    work.push_back (std::move (w));
                }
                else
                {
                    work.push_back (std::move (w));
                    pendingNew.push_back ({ work.size() - 1, f.rel, folderRel, leaf, f.extension, f.size, f.mtime });
                    maybeFlush();
                }
            }, report);
            flush();
            prog.directoriesVisited = visitedBefore + report.directoriesVisited;
            prog.directoriesUnreadable = prog.directoriesUnreadable.load() + report.directoriesUnreadable;
            prog.filesSeen = prog.filesSeen.load() + report.files;
            prog.recognisedByContent = prog.recognisedByContent.load() + report.recognisedByContent;
            { std::int64_t n = 0; for (auto& [k, v] : report.excluded) n += v; prog.excludedFiles = prog.excludedFiles.load() + n; }
            for (std::size_t i = 0; i < report.accessErrors.size() && i < 20; ++i)
                log::warning ("scan of " + lib.name + ": folder \"" + report.accessErrors[i].rel + "\" could not be read: " + report.accessErrors[i].message);
            if (report.directoriesUnreadable > 0)
            {
                std::lock_guard<std::mutex> l (m);
                warningList.push_back (std::to_string (report.directoriesUnreadable) + (report.directoriesUnreadable == 1 ? " folder" : " folders")
                                    + " in \"" + lib.name + "\" could not be read (" + report.accessErrors.front().message + ")");
            }
            db->prepare ("UPDATE scan_jobs SET discovery_json = ?2 WHERE id = ?1").bind (1, jobId.load()).bind (2, report.toJson()).exec();
            // SV-R44: the Finder aliases and folder links this walk followed are kept with the library,
            // so every later use opens their files by the real path (SamplePaths). The system is asked
            // first; one short transaction writes.
            updateLibraryLinks (*db, lib.id, lib.root, report);
            // Files no longer present keep their rows, labels and collections (§23); only the status
            // changes, and only where the walk read everything: nothing under a folder that could not
            // be read is called missing. No filesystem calls here, in transactions of at most 500 updates.
            if (! cancelFlag && report.rootReadable && ! report.cancelled)
            {
                std::vector<std::int64_t> gone;
                for (auto& [rel, k] : known)
                    if (! seen.count (k.id) && k.status != "missing" && ! report.underUnreadable (rel)) gone.push_back (k.id);
                for (std::size_t from = 0; from < gone.size(); from += 500)
                {
                    db::Transaction t (*db);
                    for (std::size_t i = from; i < std::min (gone.size(), from + 500); ++i)
                    {
                        db->prepare ("UPDATE sample_files SET status = 'missing' WHERE id = ?1").bind (1, gone[i]).exec();
                        ++prog.missing;
                    }
                    t.commit();
                }
            }

            prog.discoverySeconds = prog.discoverySeconds.load() + (monotonicSeconds() - discoveryStart);

            for (const auto& w : work)
                if (! w.remeasure && w.sampleId > 0) newOrChanged.insert (w.sampleId);

            // ---- stages 2–3: decode, hash, peaks, measurements, resolution --------------------
            // Times and counts add up over all libraries (SV-R27: the analysis time used to restart
            // for each library, so throughput was computed over the last library's time only).
            prog.state = pauseFlag ? 3 : 2;
            prog.queued = prog.queued.load() + (std::int64_t) work.size();
            prog.analysingSince = monotonicSeconds();
            std::mutex rm;
            std::condition_variable rcv;
            std::deque<Result> results;
            std::size_t produced = 0, submitted = 0;
            bool feederDone = false;
            {
                ThreadPool pool (opts.threads ? opts.threads : ThreadPool::defaultThreadCount());
                workerMax = (int) pool.size();
                if (workerLimit.load() <= 0 || workerLimit.load() > workerMax) workerLimit = workerMax.load();
                std::atomic<bool> stop { false };             // set when this block is left by an exception (SV-ENG-012)
                auto ended = [&] { return cancelFlag || stop; };
                std::thread feeder ([&]
                {
                    for (auto& w : work)
                    {
                        if (ended()) break;
                        { std::lock_guard<std::mutex> l (rm); ++submitted; }
                        pool.submit ([&, w]
                        {
                            while (pauseFlag && ! ended()) std::this_thread::sleep_for (std::chrono::milliseconds (50));
                            // SV-R26: at most workerLimit files are decoded at once; the app lowers it
                            // for a while when the interface misses frames, and raises it again after.
                            bool entered = false;
                            while (! ended())
                            {
                                int n = activeWorkers.load();
                                if (n < std::max (1, workerLimit.load()) && activeWorkers.compare_exchange_weak (n, n + 1)) { entered = true; break; }
                                std::this_thread::sleep_for (std::chrono::milliseconds (5));
                            }
                            Result r;
                            if (ended()) { r.item = w; r.errorCode = "cancelled"; }
                            else
                            {
                                // Nothing may leave a job of the pool: that would end the whole program.
                                try { r = analyseOne (w, vocab, opts); }
                                catch (const std::exception& e) { r = Result(); r.item = w; r.unexpected = std::string ("while it was analysed: ") + e.what(); }
                            }
                            if (entered) activeWorkers.fetch_sub (1);
                            std::lock_guard<std::mutex> l (rm);
                            results.push_back (std::move (r));
                            ++produced;
                            rcv.notify_one();
                        }, 64);
                    }
                    std::lock_guard<std::mutex> l (rm);
                    feederDone = true;
                    rcv.notify_one();
                });
                const FeederGuard guard (feeder, pool, stop);
                auto insPeaks = peaksDb ? peaksDb->prepare ("INSERT OR REPLACE INTO peaks (audio_hash, version, data) VALUES (?1, ?2, ?3)") : db::Statement();
                std::size_t written = 0;
                for (;;)
                {
                    std::deque<Result> batch;
                    bool finished = false;
                    {
                        std::unique_lock<std::mutex> l (rm);
                        rcv.wait_for (l, std::chrono::milliseconds (200), [&] { return results.size() >= 64 || (feederDone && produced == submitted); });
                        batch.swap (results);
                        finished = feederDone && produced == submitted && written + batch.size() == submitted;
                    }
                    if (! batch.empty())
                    {
                        // Short write transactions (at most 16 files) so interface edits never wait long (SV-R03).
                        for (std::size_t from = 0; from < batch.size(); from += 16)
                        {
                            const std::size_t to = std::min (batch.size(), from + 16);
                            std::vector<FileStat> stats (to - from);
                            for (std::size_t i = from; i < to; ++i)
                                if (batch[i].errorCode != "cancelled" && batch[i].unexpected.empty()) stats[i - from] = statOf (*db, batch[i], opts);
                            db::Transaction t (*db);
                            for (std::size_t i = from; i < to; ++i)
                            {
                                auto& r = batch[i];
                                ++written;
                                if (r.errorCode == "cancelled") continue;
                                // SV-ENG-012: this file whole, or nothing of it. Refused for a reason of its own, it is counted, named
                                // in the log and left as it was, so a later scan takes it up again; the others go on.
                                std::string why = r.unexpected;
                                if (why.empty())
                                {
                                    db::Transaction one (*db);
                                    try { writeResult (*db, r, jobId, opts.c4IsMiddleC, peaksDb != nullptr, successions, stats[i - from]); one.commit(); }
                                    catch (const std::exception& e)
                                    {
                                        if (! db::belongsToOneRow (e) || ! db->inTransaction()) throw;
                                        why = *e.what() != 0 ? e.what() : "unknown error";
                                    }
                                }
                                if (! why.empty())
                                {
                                    r.ok = false;                                 // no waveform overview is kept for it
                                    notStored.insert (r.item.sampleId);
                                    prog.metadataFailed = (std::int64_t) notStored.size();
                                    log::warning ("not stored: sample " + std::to_string (r.item.sampleId) + " (" + r.item.relPath + "): " + why);
                                }
                                if (r.ok) ++prog.analysed; else ++prog.failed;
                                prog.bytes += r.fileBytes;
                            }
                            db->prepare ("UPDATE scan_jobs SET files_discovered = ?2, files_probed = ?3, files_analysed = ?3, files_failed = ?4, updated_at = ?5 WHERE id = ?1")
                                .bind (1, jobId.load()).bind (2, prog.discovered.load()).bind (3, prog.analysed.load()).bind (4, prog.failed.load()).bind (5, nowIso()).exec();
                            t.commit();
                        }
                        if (peaksDb)
                        {
                            db::Transaction pt (*peaksDb);
                            for (auto& r : batch)
                                if (r.ok) insPeaks.bindBlob (1, r.audioHash.bytes.data(), 16).bind (2, audio::OverviewPeaks::version)
                                                  .bindBlob (3, r.peaks.data(), r.peaks.size()).exec();
                            pt.commit();
                        }
                    }
                    if (finished) break;
                }
                feeder.join();
                pool.waitIdle();
            }
            prog.analysisSeconds = prog.analysisSeconds.load() + (monotonicSeconds() - prog.analysingSince.load());
            prog.analysingSince = 0;
            db->prepare ("UPDATE scan_jobs SET state = ?2, ended_by = ?2, finished_at = ?3, files_discovered = ?4, files_analysed = ?5, files_failed = ?6 WHERE id = ?1")
                .bind (1, jobId.load()).bind (2, cancelFlag ? "cancelled" : "completed").bind (3, nowIso())
                .bind (4, prog.discovered.load()).bind (5, prog.analysed.load()).bind (6, prog.failed.load()).exec();
            if (! cancelFlag) db->prepare ("UPDATE libraries SET last_full_scan_at = ?2 WHERE id = ?1").bind (1, lib.id).bind (2, nowIso()).exec();
        }
        // Stream D (D-51): suggestions for the files whose suggestions are missing or outdated, on the same workers
        // (pause, cancel and the worker limit apply), after every library's decode pass (ml_Suggestions.h).
        const bool onlyNewOrChanged = opts.suggestionScope == ScanOptions::SuggestionScope::newOrChanged;
        if (opts.suggestions && ! cancelFlag && ! (onlyNewOrChanged && newOrChanged.empty()))
        {
            prog.state = pauseFlag ? 3 : 2;
            prog.suggesting = true;
            const int poolSize = (int) (opts.threads ? opts.threads : ThreadPool::defaultThreadCount());
            if (workerMax.load() <= 0) workerMax = poolSize;
            if (workerLimit.load() <= 0 || workerLimit.load() > workerMax.load()) workerLimit = workerMax.load();
            const double t0 = monotonicSeconds();
            SuggestionControl c;
            c.libraryId = onlyLibrary;
            c.threads = opts.threads;
            c.cancel = &cancelFlag; c.pause = &pauseFlag;
            c.workerLimit = &workerLimit; c.activeWorkers = &activeWorkers;
            c.total = &prog.suggestionTotal; c.done = &prog.suggestionDone;
            if (onlyNewOrChanged) c.onlySamples = &newOrChanged;   // Stream A hook (D-11 option b)
            runSuggestionPass (*db, c);
            prog.suggestionSeconds = monotonicSeconds() - t0;
            prog.suggesting = false;
        }
        prog.finishedAt = monotonicSeconds();
        prog.state = cancelFlag ? 5 : 4;
    }
    catch (const std::exception& e)
    {
        {
            std::lock_guard<std::mutex> l (m);
            error = e.what();
        }
        log::error (std::string ("scan failed: ") + e.what());
        // The job's outcome is recorded when the database is still usable.
        try
        {
            if (db && jobId.load() > 0)
                db->prepare ("UPDATE scan_jobs SET state = 'failed', ended_by = 'failed', finished_at = ?2 WHERE id = ?1 AND state IN ('running', 'paused')")
                    .bind (1, jobId.load()).bind (2, nowIso()).exec();
        }
        catch (...) {}
        prog.suggesting = false;
        prog.state = 6;
    }
}

int markInterruptedScans (db::Database& db)
{
    db.prepare ("UPDATE scan_jobs SET state = 'failed', ended_by = 'interrupted', finished_at = COALESCE(updated_at, started_at) WHERE state IN ('running', 'paused', 'queued')")
        .exec();
    return db.changes();
}

} // namespace sv::library
