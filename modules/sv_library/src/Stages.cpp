// Per-stage analysis versions and the metadata-only reclassification pass (SV-R22, SV-R13, SV-R16).
#include "sv/library/Stages.h"
#include "sv/library/Library.h"
#include "sv/library/ml_Suggestions.h"
#include "sv/analysis/Features.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/audio_io/Peaks.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <map>

namespace sv::library {

const std::vector<StageInfo>& analysisStages()
{
    static const std::vector<StageInfo> s {
        { "decode", "Decoding", true },
        { "filename", "File-name classification", false },
        { "folder", "Folder classification", false },
        { "content_type", "Content type", false },
        { "pitch", "Pitch", true },
        { "clipping", "Clipping", true },
        { "dc", "DC offset", true },
        { "loudness", "Loudness", true },
        { "peaks", "Waveform", true },
        { "ai", "AI classification (Phase 4)", false },
        // Stream D (D-51): suggestions, made by the scanner's suggestion pass (ml_Suggestions.h); not decode stages,
        // so they never make Phase 1's decode pass run again.
        { "tempo", "Tempo suggestion", true },
        { "key", "Key suggestion", true },
        { "root_note", "Root note suggestion", true },
        { "octave_check", "Octave check", true },
    };
    return s;
}

std::string currentStageVersion (std::string_view stage)
{
    if (stage == "decode") return audio::decodeStageVersion;
    if (stage == "filename") return filenameRulesVersion;
    if (stage == "folder") return folderRulesVersion;
    if (stage == "content_type") return contentTypeVersion;
    if (stage == "pitch") return analysis::pitchVersion;
    if (stage == "clipping") return analysis::clippingVersion;
    if (stage == "dc") return analysis::dcVersion;
    if (stage == "loudness") return analysis::loudnessVersion;
    if (stage == "peaks") return "peaks/" + std::to_string (audio::OverviewPeaks::version);
    return currentSuggestionVersion (stage);   // Stream D (D-51); empty for any other stage
}

std::vector<std::string> decodeStages (bool withPeaks)
{
    std::vector<std::string> v { "decode", "pitch", "clipping", "dc", "loudness" };
    if (withPeaks) v.push_back ("peaks");
    return v;
}

const char* stageStateLabel (StageState s)
{
    switch (s)
    {
        case StageState::notAnalysed: return "not yet analysed";
        case StageState::outdated: return "outdated (older method)";
        case StageState::queued: return "queued";
        case StageState::complete: return "complete";
        case StageState::failed: return "failed";
        case StageState::unavailable: return "measurement unavailable";
        case StageState::notApplicable: return "not in this build";
    }
    return "";
}

void recordStage (db::Database& db, std::int64_t sampleId, std::string_view stage, std::string_view state, std::string_view detail)
{
    auto st = db.prepare ("INSERT INTO analysis_stages (sample_id, stage, version, state, detail, updated_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)"
                          " ON CONFLICT (sample_id, stage) DO UPDATE SET version = excluded.version, state = excluded.state,"
                          " detail = excluded.detail, updated_at = excluded.updated_at");
    st.bind (1, sampleId).bind (2, stage).bind (3, currentStageVersion (stage)).bind (4, state);
    if (detail.empty()) st.bindNull (5); else st.bind (5, detail);
    st.bind (6, nowIso()).exec();
}

std::vector<StageStatus> stageStatuses (db::Database& db, std::int64_t sampleId, std::int64_t scanningLibrary)
{
    struct Row { std::string version, state, detail; };
    std::map<std::string, Row> rows;
    auto st = db.prepare ("SELECT stage, version, state, COALESCE(detail, '') FROM analysis_stages WHERE sample_id = ?1");
    st.bind (1, sampleId);
    while (st.step()) rows[st.text (0)] = { st.text (1), st.text (2), st.text (3) };
    auto lib = db.prepare ("SELECT library_id FROM sample_files WHERE id = ?1");
    lib.bind (1, sampleId);
    const std::int64_t libraryId = lib.step() ? lib.int64 (0) : -2;
    const bool queuedByScan = scanningLibrary == 0 || scanningLibrary == libraryId;
    const auto decodeIt = rows.find ("decode");
    const bool decodeFailed = decodeIt != rows.end() && decodeIt->second.state == "failed";

    std::vector<StageStatus> out;
    for (const auto& info : analysisStages())
    {
        StageStatus s;
        s.stage = info.id;
        s.label = info.label;
        s.current = currentStageVersion (info.id);
        if (s.current.empty()) { s.state = StageState::notApplicable; out.push_back (s); continue; }
        const auto it = rows.find (info.id);
        if (it != rows.end())
        {
            s.version = it->second.version;
            s.detail = it->second.detail;
            if (s.version != s.current) s.state = queuedByScan ? StageState::queued : StageState::outdated;
            else s.state = it->second.state == "failed" ? StageState::failed : it->second.state == "unavailable" ? StageState::unavailable : StageState::complete;
        }
        else if (info.needsDecode && decodeFailed)
        {
            s.state = StageState::failed;
            s.detail = "the file could not be decoded";
        }
        else s.state = queuedByScan ? StageState::queued : StageState::notAnalysed;
        out.push_back (s);
    }
    return out;
}

std::vector<StageCounts> stageCounts (db::Database& db)
{
    std::vector<StageCounts> out;
    const std::int64_t files = db.scalarInt ("SELECT count(*) FROM sample_files");
    const std::int64_t decodeFailed = db.scalarInt ("SELECT count(*) FROM analysis_stages WHERE stage = 'decode' AND state = 'failed'");
    for (const auto& info : analysisStages())
    {
        StageCounts c;
        c.stage = info.id; c.label = info.label; c.current = currentStageVersion (info.id);
        if (c.current.empty()) { c.notAnalysed = files; out.push_back (c); continue; }
        auto st = db.prepare ("SELECT version = ?2, state, count(*) FROM analysis_stages WHERE stage = ?1 GROUP BY 1, 2");
        st.bind (1, info.id).bind (2, c.current);
        std::int64_t withRow = 0, failedRows = 0;
        while (st.step())
        {
            const auto n = st.int64 (2);
            withRow += n;
            if (st.int32 (0) == 0) c.outdated += n;
            else if (st.text (1) == "failed") { c.failed += n; failedRows += n; }
            else if (st.text (1) == "unavailable") c.unavailable += n;
            else c.complete += n;
        }
        std::int64_t missing = files - withRow;
        if (info.needsDecode && std::string (info.id) != "decode")
        {
            // Files that could not be decoded have no measurement rows: count them as failed.
            const std::int64_t failedWithout = db.scalarInt (std::string ("SELECT count(*) FROM analysis_stages d WHERE d.stage = 'decode' AND d.state = 'failed'"
                                                             " AND NOT EXISTS (SELECT 1 FROM analysis_stages x WHERE x.sample_id = d.sample_id AND x.stage = '") + info.id + "')");
            c.failed += failedWithout;
            missing -= failedWithout;
        }
        (void) decodeFailed; (void) failedRows;
        c.notAnalysed = std::max<std::int64_t> (0, missing);
        out.push_back (c);
    }
    return out;
}

namespace {
std::string metadataOutdatedClause()
{
    return " (NOT EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = 'filename' AND a.version = '" + std::string (filenameRulesVersion) + "')"
           " OR NOT EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = 'folder' AND a.version = '" + std::string (folderRulesVersion) + "')"
           " OR NOT EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = 'content_type' AND a.version = '" + std::string (contentTypeVersion) + "'))";
}
} // namespace

std::int64_t outdatedMetadataCount (db::Database& db, std::int64_t libraryId)
{
    auto st = db.prepare ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.enabled = 1 AND (?1 = 0 OR s.library_id = ?1)"
                          " AND s.status NOT IN ('missing', 'trashed') AND" + metadataOutdatedClause());
    st.bind (1, libraryId);
    return st.step() ? st.int64 (0) : 0;
}

std::int64_t outdatedMeasurementCount (db::Database& db, bool withPeaks, std::int64_t libraryId)
{
    std::string current;
    const auto stages = decodeStages (withPeaks);
    for (const auto& s : stages) current += std::string (current.empty() ? "" : " OR ") + "(stage = '" + s + "' AND version = '" + currentStageVersion (s) + "')";
    auto st = db.prepare ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.enabled = 1 AND (?1 = 0 OR s.library_id = ?1)"
                          " AND s.status NOT IN ('missing', 'trashed', 'offline')"
                          " AND (SELECT count(*) FROM analysis_stages a WHERE a.sample_id = s.id AND a.state <> 'failed' AND (" + current + ")) < ?2"
                          " AND NOT EXISTS (SELECT 1 FROM analysis_stages a WHERE a.sample_id = s.id AND a.stage = 'decode' AND a.state = 'failed' AND a.version = '"
                          + std::string (audio::decodeStageVersion) + "')");
    st.bind (1, libraryId).bind (2, (std::int64_t) stages.size());
    return st.step() ? st.int64 (0) : 0;
}

std::int64_t updateMetadata (db::Database& db, const MetadataFilter& filter, bool c4IsMiddleC,
                             const std::atomic<bool>* cancel, std::atomic<std::int64_t>* done, std::atomic<std::int64_t>* total)
{
    std::vector<std::int64_t> ids;
    {
        const bool given = ! filter.sampleIds.empty();
        std::string sql = std::string ("SELECT s.id FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE (?1 = 0 OR s.library_id = ?1) AND ")
                          + (given ? "s.id = ?2" : "(?2 = 0 OR s.id = ?2)") + " AND s.status NOT IN ('trashed')";
        if (filter.skipDisabled) sql += " AND l.enabled = 1";
        if (! filter.force) sql += " AND" + metadataOutdatedClause();
        auto st = db.prepare (sql + " ORDER BY s.id");
        if (given)
            for (const auto id : filter.sampleIds)
            {
                st.reset();
                st.bind (1, filter.libraryId).bind (2, id);
                if (st.step()) ids.push_back (id);
            }
        else
        {
            st.bind (1, filter.libraryId).bind (2, filter.sampleId);
            while (st.step()) ids.push_back (st.int64 (0));
        }
    }
    if (total) *total = (std::int64_t) ids.size();
    if (done) *done = 0;
    if (ids.empty()) return 0;
    const auto vocab = Vocabulary::load (db);
    auto row = db.prepare ("SELECT s.filename, s.rel_path, s.duration_ms, l.purpose,"
                           " (s.embedded_root_midi IS NOT NULL OR s.embedded_bpm IS NOT NULL OR s.embedded_loop IS NOT NULL),"
                           " COALESCE(s.content_type_user, ''), f.pitch_gate, f.detected_midi, f.f0_hz, f.f0_confidence, f.algo_version, s.status"
                           " FROM sample_files s JOIN libraries l ON l.id = s.library_id LEFT JOIN sample_features f ON f.sample_id = s.id WHERE s.id = ?1");
    auto up = db.prepare ("UPDATE sample_files SET content_type = ?2, content_type_confidence = ?3, content_type_reason = ?4 WHERE id = ?1");
    std::int64_t updated = 0;
    auto updateOne = [&] (std::int64_t id)
    {
        row.reset();
        row.bind (1, id);
        if (! row.step()) return;
        const std::string filename = row.text (0), rel = row.text (1);
        const auto dot = filename.rfind ('.');
        const std::string stem = dot == std::string::npos ? filename : filename.substr (0, dot);
        const std::string folderRel = rel.find ('/') == std::string::npos ? std::string() : rel.substr (0, rel.rfind ('/'));
        const auto folders = folderRel.empty() ? std::vector<std::string>() : split (folderRel, '/');
        const auto parsed = parseName (vocab, stem, folders);
        const std::string purpose = row.text (3);
        const auto ct = classifyContent ({ stem, &folders, row.isNull (2) ? -1.0 : (double) row.int64 (2), purpose, &parsed, row.int32 (4) != 0 });
        up.bind (1, id).bind (2, ct.type).bind (3, ct.confidence).bind (4, ct.reason).exec();
        const std::string user = row.text (5);

        analysis::Features features;
        const bool haveFeatures = ! row.isNull (10) && row.text (11) == "analysed";
        if (haveFeatures)
        {
            features.pitchGate = row.isNull (6) ? std::string() : row.text (6);
            if (! row.isNull (7)) features.detectedMidi = row.real (7);
            if (! row.isNull (8)) features.f0Hz = row.real (8);
            if (! row.isNull (9)) features.f0Confidence = row.real (9);
        }
        ResolveInput in { id, &parsed, nullptr, haveFeatures ? &features : nullptr, c4IsMiddleC, user.empty() ? ct.type : user };
        in.referenceLibrary = purpose == "reference";
        in.metadataOnly = true;
        in.featuresProducer = haveFeatures ? row.text (10) : std::string();
        resolveSample (db, in);
        refreshSearchText (db, id);
        recordStage (db, id, "filename", "complete");
        recordStage (db, id, "folder", "complete");
        recordStage (db, id, "content_type", ct.type == "unknown" ? "unavailable" : "complete", ct.reason);
        ++updated;
    };
    for (std::size_t from = 0; from < ids.size(); from += 16)
    {
        if (cancel && cancel->load()) break;
        db::Transaction t (db);
        for (std::size_t i = from; i < std::min (ids.size(), from + 16); ++i)
        {
            if (! filter.failed) { updateOne (ids[i]); continue; }
            std::string why;
            {
                db::Transaction one (db);                       // a savepoint: this file whole, or nothing of it
                try { updateOne (ids[i]); row.reset(); one.commit(); }
                catch (const std::exception& e)
                {
                    row.reset();
                    if (! db::belongsToOneRow (e) || ! db.inTransaction()) throw;
                    why = *e.what() != 0 ? e.what() : "unknown error";
                }
            }
            if (why.empty()) continue;
            auto path = db.prepare ("SELECT rel_path FROM sample_files WHERE id = ?1");
            path.bind (1, ids[i]);
            filter.failed->push_back ({ ids[i], path.step() ? path.text (0) : std::string(), why });
        }
        // Found while measuring SV-BETA-009: this statement, left open over the commit, kept the connection on its old
        // snapshot. When anything else had written in between (a rating set while names are updated), SQLite then refuses
        // the next BEGIN IMMEDIATE at once, whatever the busy timeout, and the whole update failed.
        row.reset();
        t.commit();
        if (done) *done = (std::int64_t) std::min (ids.size(), from + 16);
    }
    return updated;
}

} // namespace sv::library
