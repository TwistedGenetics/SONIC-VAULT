#include "sv/library/Edits.h"
#include <cmath>
#include <cstdio>
#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include <algorithm>

namespace sv::library {

namespace {
bool isUser (const std::string& s) { return s == "user_confirmed" || s == "user_override"; }

void note (db::Database& db, std::int64_t id, const std::string& subject, std::optional<std::int64_t> taxon, const std::string& value, const char* action)
{
    db.prepare ("INSERT INTO label_feedback (sample_id, subject, taxon_id, new_value, action, created_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)")
        .bind (1, id).bind (2, subject).bindOpt (3, taxon).bind (4, value).bind (5, action).bind (6, nowIso()).exec();
}

/** Re-resolves one file from its stored evidence, without decoding (as a classification change does). */
void reresolve (db::Database& db, std::int64_t id, bool c4)
{
    MetadataFilter f;
    f.sampleId = id;
    f.force = true;
    f.skipDisabled = false;
    updateMetadata (db, f, c4);
}

// One lookup by primary key for each label looked at. (As "taxon_id IN (SELECT id ... )" the list of categories was read
// again at every use.)
const char* categoryKindClause = "EXISTS (SELECT 1 FROM taxonomy kt WHERE kt.id = sample_labels.taxon_id AND kt.kind = 'category')";
} // namespace

bool categoryClearedByUser (db::Database& db, std::int64_t id)
{
    return db.prepare ("SELECT 1 FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'category' AND source IN ('user_confirmed','user_override')")
               .bind (1, id).step();
}

void clearUserCategory (db::Database& db, std::int64_t id)
{
    db::Transaction t (db);
    // Active category labels go (yours and automatic ones); labels you rejected stay rejected.
    db.prepare (std::string ("DELETE FROM sample_labels WHERE sample_id = ?1 AND state = 'active' AND ") + categoryKindClause).bind (1, id).exec();
    db.prepare ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_text, value_state, source, confidence, locked, has_conflict, updated_at)"
                " VALUES (?1, 'category', NULL, NULL, 'not_applicable', 'user_override', 1.0, 0, 0, ?2)"
                " ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_state = 'not_applicable', source = 'user_override', updated_at = excluded.updated_at")
        .bind (1, id).bind (2, nowIso()).exec();
    note (db, id, "label", std::nullopt, "none", "override");
    refreshSearchText (db, id);
    t.commit();
}

/** The first half of a reset to automatic: your category, or your "none", goes. The names are then read again. */
static void dropUserCategory (db::Database& db, std::int64_t id)
{
    {
        db::Transaction t (db);
        db.prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'category'").bind (1, id).exec();
        db.prepare (std::string ("DELETE FROM sample_labels WHERE sample_id = ?1 AND state = 'active' AND (source IN ('user_confirmed','user_override') OR locked = 1) AND ")
                    + categoryKindClause).bind (1, id).exec();
        note (db, id, "label", std::nullopt, "automatic", "unlock");
        t.commit();
    }
}

void resetUserCategory (db::Database& db, std::int64_t id, bool c4)
{
    dropUserCategory (db, id);
    reresolve (db, id, c4);
}

void clearUserAttribute (db::Database& db, std::int64_t id, const std::string& key)
{
    setUserAttribute (db, id, key, std::nullopt, std::nullopt, false);
}

void resetUserAttribute (db::Database& db, std::int64_t id, const std::string& key, bool c4)
{
    {
        db::Transaction t (db);
        db.prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = ?2").bind (1, id).bind (2, key).exec();
        // Your earlier value is also evidence (producer 'user'): retire it, or it would win again.
        db.prepare ("UPDATE assertions SET superseded_at = ?3 WHERE sample_id = ?1 AND subject = ?2 AND producer = 'user' AND superseded_at IS NULL")
            .bind (1, id).bind (2, key).bind (3, nowIso()).exec();
        note (db, id, key, std::nullopt, "automatic", "unlock");
        t.commit();
    }
    reresolve (db, id, c4);
}

const char* rootNoteEvidenceOrder = "CASE source WHEN 'embedded' THEN 3 WHEN 'filename' THEN 2 WHEN 'folder' THEN 2 ELSE 1 END DESC";

std::optional<AutomaticValue> automaticAttribute (db::Database& db, std::int64_t id, const std::string& key)
{
    // The same order as resolution (SV-R41: for the root note, explicit octave evidence first).
    auto st = db.prepare (std::string ("SELECT value_num, value_text, source FROM assertions WHERE sample_id = ?1 AND subject = ?2 AND superseded_at IS NULL"
                          " AND producer <> 'user' AND source NOT IN ('user_confirmed','user_override') ORDER BY ")
                          + (key == "root_note" ? std::string (rootNoteEvidenceOrder) + ", " : std::string()) + "confidence DESC LIMIT 1");
    st.bind (1, id).bind (2, key);
    if (! st.step()) return std::nullopt;
    AutomaticValue v;
    v.number = st.optReal (0); v.text = st.optText (1); v.source = st.text (2);
    if (! v.number && ! v.text) return std::nullopt;
    return v;
}

std::vector<RootEvidence> rootNoteEvidence (db::Database& db, std::int64_t id)
{
    std::vector<RootEvidence> out;
    auto st = db.prepare (std::string ("SELECT source, value_num, json_extract(evidence_json, '$.detected_midi'), json_extract(evidence_json, '$.f0_hz'),"
                                       " COALESCE(json_extract(evidence_json, '$.octave_from'), '') FROM assertions"
                                       " WHERE sample_id = ?1 AND subject = 'root_note' AND superseded_at IS NULL AND value_num IS NOT NULL"
                                       " AND producer <> 'user' AND source NOT IN ('user_confirmed','user_override') ORDER BY ")
                          + rootNoteEvidenceOrder + ", confidence DESC");
    st.bind (1, id);
    while (st.step())
    {
        RootEvidence e;
        e.source = st.text (0);
        e.midi = (int) std::lround (st.real (1));
        e.explicitOctave = e.source == "embedded" || ((e.source == "filename" || e.source == "folder") && st.text (4) == "written in the name");
        e.detectedMidi = st.optReal (2);
        e.hz = st.optReal (3);
        out.push_back (e);
    }
    return out;
}

bool rootNoteConflicts (db::Database& db, std::int64_t id, int chosen)
{
    for (const auto& e : rootNoteEvidence (db, id))
    {
        if (e.source == "dsp") { if (std::abs (e.detectedMidi.value_or ((double) e.midi) - chosen) > 0.5) return true; }
        else if (e.midi != chosen) return true;
    }
    return db.prepare ("SELECT 1 FROM assertions WHERE sample_id = ?1 AND subject = 'pitch_class' AND superseded_at IS NULL"
                       " AND CAST(round(value_num) AS INTEGER) <> ?2")
               .bind (1, id).bind (2, (std::int64_t) ((chosen % 12 + 12) % 12)).step();
}

bool isEstablishedRootSource (std::string_view s) { return s == "user_override" || s == "user_confirmed" || s == "embedded" || s == "filename"; }

std::optional<EstablishedRoot> establishedRootNote (db::Database& db, std::int64_t id)
{
    auto a = db.prepare ("SELECT value_num, source FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'root_note' AND value_state = 'known'");
    a.bind (1, id);
    if (! a.step() || a.isNull (0) || ! isEstablishedRootSource (a.text (1))) return std::nullopt;
    const int midi = (int) std::lround (a.real (0));
    if (midi < 0 || midi > 127) return std::nullopt;
    return EstablishedRoot { midi, a.text (1) };
}

std::optional<std::string> rootNoteConflictText (db::Database& db, std::int64_t id, bool c4)
{
    auto a = db.prepare ("SELECT value_num, source, has_conflict FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'root_note' AND value_state = 'known'");
    a.bind (1, id);
    if (! a.step() || a.isNull (0) || a.int32 (2) == 0) return std::nullopt;
    const std::string chosenSource = a.text (1);
    if (chosenSource == "user_override" || chosenSource == "user_confirmed") return std::nullopt;   // you decided
    const int chosen = (int) std::lround (a.real (0));
    const auto naming = c4 ? NoteNaming::c4IsMiddleC : NoteNaming::c3IsMiddleC;
    const auto ev = rootNoteEvidence (db, id);
    auto describe = [&] (const RootEvidence& e)
    {
        char hz[32] = "";
        if (e.hz) std::snprintf (hz, sizeof hz, " (%.1f Hz)", *e.hz);
        const std::string note = midiNoteName (e.midi, naming);
        if (e.source == "embedded") return "the file's sampler data says " + note;
        if (e.source == "dsp") return "the measured pitch is " + midiNoteName ((int) std::lround (e.detectedMidi.value_or (e.midi)), naming) + hz;
        return std::string (e.source == "folder" ? "the folder name says " : "the name says ") + note + (e.explicitOctave ? " (octave written)" : "");
    };
    std::vector<std::string> parts;
    int octavesApart = 0;
    for (const auto& e : ev)
    {
        const double v = e.source == "dsp" ? e.detectedMidi.value_or (e.midi) : (double) e.midi;
        parts.push_back (describe (e));
        const int diff = (int) std::lround (v) - chosen;
        if (diff != 0 && diff % 12 == 0) octavesApart = std::max (octavesApart, std::abs (diff) / 12);
    }
    {
        auto pc = db.prepare ("SELECT CAST(round(value_num) AS INTEGER), source FROM assertions WHERE sample_id = ?1 AND subject = 'pitch_class'"
                              " AND superseded_at IS NULL AND CAST(round(value_num) AS INTEGER) <> ?2 LIMIT 1");
        pc.bind (1, id).bind (2, (std::int64_t) ((chosen % 12 + 12) % 12));
        if (pc.step())
        {
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            parts.push_back (std::string (pc.text (1) == "folder" ? "the folder name says " : "the name says ") + names[((pc.int32 (0) % 12) + 12) % 12] + " (no octave)");
        }
    }
    if (parts.size() < 2) return std::nullopt;
    std::string s = "Root note evidence disagrees: ";
    for (std::size_t i = 0; i < parts.size(); ++i) s += (i == 0 ? "" : i + 1 == parts.size() ? " and " : ", ") + parts[i];
    s += ". Shown: " + midiNoteName (chosen, naming) + (chosenSource == "embedded" ? ", from the file" : chosenSource == "dsp" ? ", measured" : ", from the name") + ".";
    if (octavesApart > 0)
        s += std::string (octavesApart == 1 ? " One octave apart" : " Octaves apart") + ", which neither octave convention (C3 or C4 = MIDI 60) explains;"
             " a measured octave can be wrong on sounds with strong harmonics.";
    s += " Set the root note to decide.";
    return s;
}

void answerSuggestion (db::Database& db, std::int64_t id, const std::string& field, const std::string& method, const std::string& value, bool accepted)
{
    db.prepare ("INSERT INTO label_feedback (sample_id, subject, old_value, new_value, action, created_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)")
        .bind (1, id).bind (2, field + "_suggestion").bind (3, method).bind (4, value).bind (5, accepted ? "confirm" : "reject").bind (6, nowIso()).exec();
}

bool suggestionRejected (db::Database& db, std::int64_t id, const std::string& field, const std::string& method, const std::string& value)
{
    auto st = db.prepare ("SELECT action FROM label_feedback WHERE sample_id = ?1 AND subject = ?2 AND old_value = ?3 AND new_value = ?4 ORDER BY id DESC LIMIT 1");
    st.bind (1, id).bind (2, field + "_suggestion").bind (3, method).bind (4, value);
    return st.step() && st.text (0) == "reject";
}

std::optional<int> nameNoteWithoutOctave (db::Database& db, std::int64_t id, const std::string& source)
{
    auto st = db.prepare ("SELECT CAST(round(value_num) AS INTEGER) FROM assertions WHERE sample_id = ?1 AND subject = 'pitch_class' AND source = ?2"
                          " AND superseded_at IS NULL AND json_extract(evidence_json, '$.octave_written') IS NULL ORDER BY confidence DESC LIMIT 1");
    st.bind (1, id).bind (2, source);
    if (! st.step()) return std::nullopt;
    return ((st.int32 (0) % 12) + 12) % 12;
}

std::optional<AutomaticValue> automaticCategory (db::Database& db, std::int64_t id)
{
    auto st = db.prepare ("SELECT a.taxon_id, a.source FROM assertions a JOIN taxonomy t ON t.id = a.taxon_id"
                          " WHERE a.sample_id = ?1 AND a.subject = 'label' AND a.superseded_at IS NULL AND t.kind = 'category'"
                          " AND NOT EXISTS (SELECT 1 FROM sample_labels r WHERE r.sample_id = a.sample_id AND r.taxon_id = a.taxon_id AND r.state = 'rejected')"
                          " ORDER BY a.confidence DESC, length(t.slug) - length(replace(t.slug, '.', '')) DESC LIMIT 1");
    st.bind (1, id);
    if (! st.step()) return std::nullopt;
    AutomaticValue v;
    v.taxon = st.int64 (0); v.source = st.text (1);
    return v;
}

UserFieldState captureUserField (db::Database& db, std::int64_t id, const std::string& field)
{
    UserFieldState s;
    s.field = field;
    using M = UserFieldState::Mode;
    if (field == "category")
    {
        auto st = db.prepare (std::string ("SELECT taxon_id, locked FROM sample_labels WHERE sample_id = ?1 AND is_primary = 1 AND state = 'active'"
                                           " AND (source IN ('user_confirmed','user_override') OR locked = 1) AND ") + categoryKindClause);
        st.bind (1, id);
        if (st.step()) { s.mode = M::manual; s.taxon = st.int64 (0); s.locked = st.int32 (1) == 1; }
        else if (categoryClearedByUser (db, id)) s.mode = M::cleared;
        return s;
    }
    if (field == "content_type")
    {
        auto st = db.prepare ("SELECT content_type_user FROM sample_files WHERE id = ?1");
        st.bind (1, id);
        if (st.step() && ! st.isNull (0)) { s.mode = M::manual; s.text = st.text (0); }
        return s;
    }
    if (field == "rating" || field == "favourite" || field == "notes")
    {
        auto st = db.prepare ("SELECT rating, favourite, notes FROM sample_user WHERE sample_id = ?1");
        st.bind (1, id);
        if (! st.step()) return s;
        if (field == "rating" && ! st.isNull (0) && st.int32 (0) > 0) { s.mode = M::manual; s.number = st.int32 (0); }
        if (field == "favourite" && ! st.isNull (1) && st.int32 (1) != 0) { s.mode = M::manual; s.number = 1; }
        if (field == "notes" && ! st.isNull (2) && ! st.text (2).empty()) { s.mode = M::manual; s.text = st.text (2); }
        return s;
    }
    if (field == "tags")
    {
        auto st = db.prepare ("SELECT g.name FROM sample_tags x JOIN tags g ON g.id = x.tag_id WHERE x.sample_id = ?1 ORDER BY g.name");
        st.bind (1, id);
        while (st.step()) s.tags.push_back (st.text (0));
        if (! s.tags.empty()) s.mode = M::manual;
        return s;
    }
    // An attribute.
    auto st = db.prepare ("SELECT value_num, value_text, value_state, source, locked FROM sample_attributes WHERE sample_id = ?1 AND attr_key = ?2");
    st.bind (1, id).bind (2, field);
    if (st.step() && (isUser (st.text (3)) || st.int32 (4) == 1))
    {
        s.locked = st.int32 (4) == 1;
        if (st.text (2) == "known") { s.mode = M::manual; s.number = st.optReal (0); s.text = st.optText (1); }
        else s.mode = M::cleared;
    }
    return s;
}

void restoreUserField (db::Database& db, std::int64_t id, const UserFieldState& s, bool c4)
{
    using M = UserFieldState::Mode;
    const auto& f = s.field;
    if (f == "category")
    {
        if (s.mode == M::manual && s.taxon) setUserPrimaryCategory (db, id, *s.taxon);
        else if (s.mode == M::cleared) clearUserCategory (db, id);
        else resetUserCategory (db, id, c4);
        return;
    }
    if (f == "content_type") { setUserContentType (db, id, s.mode == M::manual ? s.text : std::nullopt, c4); return; }
    if (f == "rating") { setRating (db, id, s.number ? (int) *s.number : 0); return; }
    if (f == "favourite") { setFavourite (db, id, s.number.has_value() && *s.number != 0); return; }
    if (f == "notes") { setNotes (db, id, s.text.value_or ("")); return; }
    if (f == "tags")
    {
        const auto now = captureUserField (db, id, "tags").tags;
        for (const auto& t : now) if (std::find (s.tags.begin(), s.tags.end(), t) == s.tags.end()) removeTag (db, id, t);
        for (const auto& t : s.tags) if (std::find (now.begin(), now.end(), t) == now.end()) addTag (db, id, t);
        return;
    }
    if (s.mode == M::manual) setUserAttribute (db, id, f, s.number, s.text, s.locked);
    else if (s.mode == M::cleared) clearUserAttribute (db, id, f);
    else resetUserAttribute (db, id, f, c4);
}

void restoreUserFields (db::Database& db, const std::vector<std::pair<std::int64_t, const UserFieldState*>>& states, bool c4)
{
    // Back to automatic means reading each file's names and evidence again; for many files that is one pass over them (one
    // load of the vocabulary), not one pass each. Nothing in that pass looks at another file, so the result is the same.
    MetadataFilter again;
    again.force = true;
    again.skipDisabled = false;
    for (const auto& [id, s] : states)
        if (s->field == "category" && s->mode == UserFieldState::Mode::automatic) { dropUserCategory (db, id); again.sampleIds.push_back (id); }
        else restoreUserField (db, id, *s, c4);
    if (! again.sampleIds.empty()) updateMetadata (db, again, c4);
}

// ---- SV-R29 and D-27 -------------------------------------------------------------------------------
void acknowledgeWarning (db::Database& db, std::int64_t id, const std::string& warning, const std::string& verdict, const std::string& measuredWith)
{
    db::Transaction t (db);   // a savepoint inside a caller's batch
    const auto now = nowIso();
    db.prepare ("UPDATE warning_acknowledgements SET ended_at = ?3, end_reason = 'replaced' WHERE sample_id = ?1 AND warning = ?2 AND ended_at IS NULL")
        .bind (1, id).bind (2, warning).bind (3, now).exec();
    // The finding and fingerprint use the same expressions as the warning_acknowledgement_state view.
    db.prepare ("INSERT INTO warning_acknowledgements (sample_id, warning, verdict, measured_with, finding, source_fingerprint, acknowledged_at)"
                " SELECT s.id, ?2, ?3, ?4,"
                " CASE WHEN ?2 IN ('clipping', 'float_over') THEN COALESCE(f.clip_status, 'not_measured') ELSE 'present' END,"
                " COALESCE(hex(s.content_hash), 'size:' || s.size_bytes || ';mtime:' || s.mtime_ns), ?5"
                " FROM sample_files s LEFT JOIN sample_features f ON f.sample_id = s.id WHERE s.id = ?1")
        .bind (1, id).bind (2, warning).bind (3, verdict).bind (4, measuredWith).bind (5, now).exec();
    t.commit();
}

void removeAcknowledgement (db::Database& db, std::int64_t id, const std::string& warning)
{
    db.prepare ("UPDATE warning_acknowledgements SET ended_at = ?3, end_reason = 'withdrawn' WHERE sample_id = ?1 AND warning = ?2 AND ended_at IS NULL")
        .bind (1, id).bind (2, warning).bind (3, nowIso()).exec();
}

std::optional<Acknowledgement> acknowledgement (db::Database& db, std::int64_t id, const std::string& warning)
{
    auto st = db.prepare ("SELECT verdict, measured_with, finding, acknowledged_at, COALESCE(review_reason, '') FROM warning_acknowledgement_state WHERE sample_id = ?1 AND warning = ?2");
    st.bind (1, id).bind (2, warning);
    if (! st.step()) return std::nullopt;
    return Acknowledgement { st.text (0), st.text (1), st.text (2), st.text (3), st.text (4) };
}

std::vector<AcknowledgementRecord> acknowledgementHistory (db::Database& db, std::int64_t id)
{
    std::vector<AcknowledgementRecord> out;
    auto st = db.prepare ("SELECT warning, verdict, measured_with, finding, acknowledged_at, COALESCE(ended_at, ''), COALESCE(end_reason, '')"
                          " FROM warning_acknowledgements WHERE sample_id = ?1 ORDER BY id");
    st.bind (1, id);
    while (st.step()) out.push_back ({ st.text (0), st.text (1), st.text (2), st.text (3), st.text (4), st.text (5), st.text (6) });
    return out;
}

} // namespace sv::library
