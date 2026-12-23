#include "sv/library/Library.h"
#include "sv/library/Edits.h"
#include "sv/analysis/Features.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/db/Database.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

namespace sv::library {

namespace {
const char* embeddedProducer = "embedded/1.0";
const char* sourcePriority = "CASE source WHEN 'user_override' THEN 9 WHEN 'user_confirmed' THEN 8 WHEN 'embedded' THEN 4 "
                             "WHEN 'filename' THEN 3 WHEN 'dsp' THEN 2 WHEN 'folder' THEN 1 ELSE 0 END";
const char* noteNames[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

bool isUserSource (const std::string& s) { return s == "user_confirmed" || s == "user_override"; }

struct Assert
{
    std::string subject;
    std::optional<std::int64_t> taxon;
    std::optional<double> num;
    std::optional<std::string> text;
    std::string source;
    double confidence;
    std::string producer;
    std::string evidence;
};
} // namespace

void resolveSample (db::Database& db, const ResolveInput& in)
{
    const auto now = nowIso();
    std::vector<Assert> as;
    const auto* p = in.parsed;
    const auto* f = in.features;
    const auto* info = in.info;
    auto ev = [] (const std::string& k, const std::string& v) { json::Value o = json::Value::object(); o.set (k, v); return json::write (o); };

    // SV-R13: a complete track, DJ mix or long recording is named with titles ("Big Bass", "Jungle
    // Fever"), not sound descriptions. Its name gives no category, characteristic, note or one-shot
    // evidence; genres count only from folder names.
    // Round 4 (Q3), round 6: in a reference library everything is treated as music unless its type,
    // yours or automatic, is a sample type; an "unknown" type there is treated as music. Automatic
    // sample types in a reference library come only from strong evidence (sample naming, sampler
    // metadata, a sound shorter than 10 s, acapella or stem naming).
    const bool userSample = ! in.contentType.empty() && ! isMusicContent (in.contentType) && in.contentType != "unknown";
    const bool music = isMusicContent (in.contentType) || (in.referenceLibrary && ! userSample);
    const std::string featuresProducer = in.featuresProducer.empty() ? std::string (analysis::featuresAlgoVersion) : in.featuresProducer;
    // SV-R33: a loop category and a one-shot type cannot both be automatic. When the type (yours, or
    // automatic) is one-shot or multisample, a loop category from the name gives its instrument
    // instead ("beat" on a one-shot is a drum sound); the type is decided from the same evidence.
    const bool oneShotType = in.contentType == "one_shot" || in.contentType == "multisample";
    auto instrumentFor = [&] (const std::string& loopSlug) -> std::optional<std::int64_t>
    {
        static const std::pair<const char*, const char*> map[] = {
            { "loop.drum", "drums" }, { "loop.break", "drums" }, { "loop.top", "drums" }, { "loop.percussion", "drums.percussion" },
            { "loop.bass", "bass" }, { "loop.vocal", "vocals" }, { "loop.melodic", "instrument" } };
        for (auto& [from, to] : map)
            if (loopSlug == from)
            {
                auto st = db.prepare ("SELECT id FROM taxonomy WHERE kind = 'category' AND slug = ?1");
                st.bind (1, std::string (to));
                if (st.step()) return st.int64 (0);
            }
        return std::nullopt;   // full loop, construction kit, the loop node itself: no instrument
    };
    if (p)
    {
        for (auto* list : { &p->categories, &p->genres, &p->characteristics })
            for (auto& h : *list)
            {
                if (music && (list != &p->genres || h.source == "filename")) continue;
                if (oneShotType && list == &p->categories && (h.term.slug == "loop" || startsWith (h.term.slug, "loop.")))
                {
                    if (auto inst = instrumentFor (h.term.slug))
                    {
                        json::Value e = json::Value::object();
                        e.set ("matched", h.matched); e.set ("loop_category_on_one_shot", h.term.slug);
                        as.push_back ({ "label", *inst, std::nullopt, std::nullopt, h.source, h.confidence * 0.9, nameParserVersion, json::write (e) });
                    }
                    continue;
                }
                as.push_back ({ "label", h.term.taxonId, std::nullopt, std::nullopt, h.source, h.confidence, nameParserVersion, ev ("matched", h.matched) });
            }
    }
    if (p && ! music)
    {
        if (p->bpm) as.push_back ({ "bpm", std::nullopt, p->bpm->value, std::nullopt, p->bpm->source, p->bpm->confidence, nameParserVersion, "{}" });
        if (p->oneShot) as.push_back ({ "one_shot", std::nullopt, *p->oneShot ? 1.0 : 0.0, std::nullopt, "filename", p->oneShotConfidence, nameParserVersion, "{}" });
        if (p->variation) as.push_back ({ "variation", std::nullopt, (double) *p->variation, std::nullopt, "filename", 0.6, nameParserVersion, "{}" });
        if (p->note && p->note->mode != NoteHit::Mode::none)
            as.push_back ({ "key", std::nullopt, std::nullopt,
                            std::string (noteNames[p->note->pitchClass]) + (p->note->mode == NoteHit::Mode::minor ? " minor" : " major"),
                            p->note->source, p->note->confidence * 0.9, nameParserVersion, ev ("matched", p->note->matched) });
    }

    // SV-R34: pitch class, octave, absolute root note, key, measured frequency, name evidence and
    // your values are kept apart.
    //  - A note in the name is evidence of a pitch class ("pitch_class"). It establishes an octave
    //    only when the octave is written with it ("F#1"); a separate number ("F# (6)", "F#_1") is a
    //    sample number, never an octave.
    //  - The absolute root note ("root_note") comes from sampler metadata, the measured pitch, an
    //    octave written in the name, or you. With no such evidence it stays unknown: "F#" alone is
    //    shown as F# with the octave not known, never as F#0.
    //  - When the name's pitch class and the measured pitch agree, the root note is the measured
    //    one (the octave comes from the measurement, so its source is "dsp"); when they disagree,
    //    both are kept and the conflict is flagged.
    // SV-R41 (final cycle): an octave is explicit evidence only when sampler metadata in the file
    // gives the root note or the octave is written with the note in the name or folder ("F#1").
    // Explicit evidence is always recorded, whatever the measurement says, and outranks the measured
    // octave; the measurement is recorded beside it, and any disagreement, in pitch class or in
    // octave, is a conflict (flagged, shown with each source's value, and in Review).
    const bool dspOk = ! music && f && f->pitchGate == "ok" && f->detectedMidi;
    bool measuredWithName = false;
    if (info && info->embeddedRootMidi)
    {
        json::Value e = json::Value::object();
        e.set ("octave_from", "sampler metadata in the file");
        as.push_back ({ "root_note", std::nullopt, (double) *info->embeddedRootMidi, std::nullopt, "embedded", 0.9, embeddedProducer, json::write (e) });
    }
    if (p && p->note && ! music)
    {
        const auto& n = *p->note;
        {
            json::Value e = json::Value::object();
            e.set ("matched", n.matched);
            e.set ("octave_written", n.octaveDigit ? json::Value (*n.octaveDigit) : json::Value());
            as.push_back ({ "pitch_class", std::nullopt, (double) n.pitchClass, std::nullopt, n.source, n.confidence, nameParserVersion, json::write (e) });
        }
        if (n.octaveDigit)
        {
            // A written octave is read in your octave convention (C3 or C4 = MIDI 60). Names are
            // written in both conventions, so when the measured pitch matches the other reading
            // exactly (within half a semitone), that reading is the evidence: an explained difference
            // of convention, not a conflict. Otherwise your convention's reading stands, and a
            // measurement elsewhere is a conflict.
            const int mine = std::clamp (midiFromNote (n.pitchClass, *n.octaveDigit, in.c4IsMiddleC), 0, 127);
            const int other = std::clamp (midiFromNote (n.pitchClass, *n.octaveDigit, ! in.c4IsMiddleC), 0, 127);
            const bool otherConvention = dspOk && std::abs (mine - *f->detectedMidi) > 0.5 && std::abs (other - *f->detectedMidi) <= 0.5;
            json::Value e = json::Value::object();
            e.set ("matched", n.matched); e.set ("octave_from", "written in the name");
            e.set ("octave_convention", (in.c4IsMiddleC != otherConvention) ? "C4 = MIDI 60" : "C3 = MIDI 60");
            if (otherConvention) e.set ("convention_note", "the other octave convention, confirmed by the measured pitch");
            as.push_back ({ "root_note", std::nullopt, (double) (otherConvention ? other : mine), std::nullopt, n.source,
                            otherConvention ? 0.9 : n.confidence * 0.75, nameParserVersion, json::write (e) });
        }
        else if (dspOk)
        {
            // No octave in the name: the name's pitch class with the measured octave, when the
            // measurement is within half a semitone of that pitch class.
            const int nearest = nearestWithPitchClass (n.pitchClass, *f->detectedMidi);
            if (std::abs (nearest - *f->detectedMidi) <= 0.5)
            {
                json::Value e = json::Value::object();
                e.set ("pitch_class_from", n.source); e.set ("matched", n.matched); e.set ("octave_from", "measured pitch");
                e.set ("f0_hz", *f->f0Hz); e.set ("detected_midi", *f->detectedMidi);
                as.push_back ({ "root_note", std::nullopt, (double) nearest, std::nullopt, "dsp", 0.95, featuresProducer, json::write (e) });
                measuredWithName = true;   // the same measurement: not recorded twice
            }
        }
    }
    if (dspOk && ! measuredWithName)
    {
        json::Value e = json::Value::object();
        e.set ("f0_hz", *f->f0Hz); e.set ("detected_midi", *f->detectedMidi);
        as.push_back ({ "root_note", std::nullopt, std::round (*f->detectedMidi), std::nullopt, "dsp",
                        0.8 * f->f0Confidence.value_or (0), featuresProducer, json::write (e) });
    }
    if (info && info->embeddedBpm)
        as.push_back ({ "bpm", std::nullopt, *info->embeddedBpm, std::nullopt, "embedded", 0.9, embeddedProducer, "{}" });
    if (info && info->embeddedOneShot)
        as.push_back ({ "one_shot", std::nullopt, *info->embeddedOneShot ? 1.0 : 0.0, std::nullopt, "embedded", 0.9, embeddedProducer, "{}" });

    // 1. supersede this sample's earlier automatic evidence from these producers, whatever their
    //    version (round 4, SV-R13: matching only the current version left every older parser's
    //    evidence live, so outdated labels survived reclassification and rescans), 2. record the
    //    new evidence. User assertions and other producers (future models) are not touched.
    db.prepare (in.metadataOnly
                    ? "UPDATE assertions SET superseded_at = ?2 WHERE sample_id = ?1 AND superseded_at IS NULL"
                      " AND (producer LIKE 'name-parser/%' OR producer LIKE 'features/%')"
                    : "UPDATE assertions SET superseded_at = ?2 WHERE sample_id = ?1 AND superseded_at IS NULL"
                      " AND (producer LIKE 'name-parser/%' OR producer LIKE 'features/%' OR producer LIKE 'embedded/%')")
        .bind (1, in.sampleId).bind (2, now).exec();
    auto ins = db.prepare ("INSERT INTO assertions (sample_id, subject, taxon_id, value_text, value_num, source, confidence, producer, evidence_json, created_at)"
                           " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)");
    for (auto& a : as)
        ins.bind (1, in.sampleId).bind (2, a.subject).bindOpt (3, a.taxon).bindOpt (4, a.text).bindOpt (5, a.num)
           .bind (6, a.source).bind (7, std::clamp (a.confidence, 0.0, 1.0)).bind (8, a.producer).bind (9, a.evidence).bind (10, now).exec();

    // 3. resolved single-valued attributes.
    for (const char* key : { "bpm", "root_note", "pitch_class", "key", "one_shot", "variation" })
    {
        auto ex = db.prepare ("SELECT source, locked FROM sample_attributes WHERE sample_id = ?1 AND attr_key = ?2");
        ex.bind (1, in.sampleId).bind (2, key);
        bool exists = ex.step();
        const bool pitchClassKey = std::string (key) == "pitch_class";
        if (exists && ex.int32 (1) == 1) continue;                                   // I-7
        if (exists && isUserSource (ex.text (0)))
        {
            // SV-ENG-010: the pitch class is derived. Earlier builds took a root note the person had set as evidence for it, source
            // and all, and then never worked it out again. It is theirs only when they set the pitch class itself.
            if (! pitchClassKey) continue;                                            // I-7
            // The library refuses an automatic update of a row with the person's source (trg_attr_protect_user), and rightly: so
            // the mislabelled row goes, as in a Reset, and is made again below. Every condition is in the statement itself.
            ex.reset();
            db.prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'pitch_class' AND locked = 0 AND NOT EXISTS"
                        " (SELECT 1 FROM assertions WHERE sample_id = ?1 AND subject = 'pitch_class' AND producer = 'user' AND superseded_at IS NULL)").bind (1, in.sampleId).exec();
            if (db.changes() == 0) continue;
            exists = false;
        }
        // SV-R34: the pitch class is resolved from every pitch evidence: notes in the name and every
        // absolute root note (sampler metadata, measured pitch), reduced to its pitch class. Never from a root note the person set:
        // their value is shown itself, and what is under it must be right when they take it back.
        const bool rootKey = std::string (key) == "root_note";
        auto c = db.prepare (pitchClassKey
            ? std::string ("SELECT CASE WHEN subject = 'root_note' THEN CAST(round(value_num) AS INTEGER) % 12 ELSE value_num END, value_text, source, confidence"
                           " FROM assertions WHERE sample_id = ?1 AND subject IN ('pitch_class', 'root_note') AND value_num IS NOT NULL"
                           " AND producer <> 'user' AND source NOT IN ('user_confirmed', 'user_override')"
                           " AND superseded_at IS NULL ORDER BY confidence DESC, ") + sourcePriority + " DESC"
            : rootKey
            // SV-R41: explicit octave evidence first (sampler metadata, then an octave written in the
            // name or folder), then the measurement.
            ? std::string ("SELECT value_num, value_text, source, confidence FROM assertions WHERE sample_id = ?1 AND subject = ?2 "
                           "AND superseded_at IS NULL ORDER BY ") + rootNoteEvidenceOrder + ", confidence DESC"
            : std::string ("SELECT value_num, value_text, source, confidence FROM assertions WHERE sample_id = ?1 AND subject = ?2 "
                           "AND superseded_at IS NULL ORDER BY confidence DESC, ") + sourcePriority + " DESC");
        c.bind (1, in.sampleId);
        if (! pitchClassKey) c.bind (2, key);
        if (! c.step())
        {
            if (exists) db.prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = ?2").bind (1, in.sampleId).bind (2, key).exec();
            continue;
        }
        const auto num = c.optReal (0); const auto txt = c.optText (1); const auto src = c.text (2); const double conf = c.real (3);
        bool conflict = false;
        while (c.step())
        {
            if (std::string (key) == "bpm" && num && c.optReal (0)) conflict = conflict || std::abs (*c.optReal (0) - *num) > 1.5;
            if (std::string (key) == "key" && txt && c.optText (1)) conflict = conflict || *c.optText (1) != *txt;
            if (pitchClassKey && num && c.optReal (0)) conflict = conflict || (int) std::lround (*c.optReal (0)) != (int) std::lround (*num);
        }
        // SV-R41: a root note conflicts when any evidence points elsewhere: an explicit value (sampler
        // metadata, a written octave) that differs by any number of semitones, octaves included; a
        // measurement more than half a semitone away; or the name's pitch class.
        if (rootKey && num) conflict = conflict || rootNoteConflicts (db, in.sampleId, (int) std::lround (*num));
        db.prepare ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_text, value_state, source, confidence, locked, has_conflict, updated_at)"
                    " VALUES (?1, ?2, ?3, ?4, 'known', ?5, ?6, 0, ?7, ?8)"
                    " ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_num = excluded.value_num, value_text = excluded.value_text,"
                    " value_state = 'known', source = excluded.source, confidence = excluded.confidence, has_conflict = excluded.has_conflict,"
                    " updated_at = excluded.updated_at")
            .bind (1, in.sampleId).bind (2, key).bindOpt (3, num).bindOpt (4, txt).bind (5, src).bind (6, conf).bind (7, conflict ? 1 : 0).bind (8, now).exec();
    }

    // 4. resolved labels.
    struct Existing { std::string source; bool locked; std::string state; };
    std::map<std::int64_t, Existing> existing;
    { auto st = db.prepare ("SELECT taxon_id, source, locked, state FROM sample_labels WHERE sample_id = ?1");
      st.bind (1, in.sampleId);
      while (st.step()) existing[st.int64 (0)] = { st.text (1), st.int32 (2) == 1, st.text (3) }; }
    struct Cand { double conf; std::string source; };
    std::map<std::int64_t, Cand> cands;
    // SV-R24: "no category, set by you" keeps automatic category labels out (genres and other kinds
    // still resolve); resetting it brings them back.
    const bool categoryCleared = db.prepare ("SELECT 1 FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'category'"
                                             " AND source IN ('user_confirmed','user_override')").bind (1, in.sampleId).step();
    { auto st = db.prepare (std::string ("SELECT a.taxon_id, a.confidence, a.source, t.kind FROM assertions a JOIN taxonomy t ON t.id = a.taxon_id"
                                         " WHERE a.sample_id = ?1 AND a.subject = 'label' AND a.superseded_at IS NULL ORDER BY a.confidence DESC, ")
                            + std::string ("CASE a.") + (sourcePriority + 5) + " DESC");
      st.bind (1, in.sampleId);
      while (st.step())
      {
          if (categoryCleared && st.text (3) == "category") continue;
          if (! cands.count (st.int64 (0))) cands[st.int64 (0)] = { st.real (1), st.text (2) };
      } }
    for (auto& [taxon, e] : existing)
    {
        const bool protectedRow = isUserSource (e.source) || e.locked || e.state == "rejected";
        if (! protectedRow && ! cands.count (taxon))
            db.prepare ("DELETE FROM sample_labels WHERE sample_id = ?1 AND taxon_id = ?2").bind (1, in.sampleId).bind (2, taxon).exec();
    }
    for (auto& [taxon, c] : cands)
    {
        auto it = existing.find (taxon);
        if (it != existing.end() && (isUserSource (it->second.source) || it->second.locked || it->second.state == "rejected")) continue;
        db.prepare ("INSERT INTO sample_labels (sample_id, taxon_id, state, source, confidence, is_primary, locked, updated_at)"
                    " VALUES (?1, ?2, 'active', ?3, ?4, 0, 0, ?5)"
                    " ON CONFLICT (sample_id, taxon_id) DO UPDATE SET state = 'active', source = excluded.source,"
                    " confidence = excluded.confidence, is_primary = 0, updated_at = excluded.updated_at")
            .bind (1, in.sampleId).bind (2, taxon).bind (3, c.source).bind (4, c.conf).bind (5, now).exec();
    }
    const bool userPrimary = db.prepare ("SELECT 1 FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = ?1 AND l.is_primary = 1 "
                                         "AND t.kind = 'category' AND (l.source IN ('user_confirmed','user_override') OR l.locked = 1)")
                                 .bind (1, in.sampleId).step();
    if (! userPrimary && ! categoryCleared)
    {
        auto best = db.prepare ("SELECT l.taxon_id FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = ?1 AND l.state = 'active' "
                                "AND t.kind = 'category' AND l.source NOT IN ('user_confirmed','user_override') AND l.locked = 0 "
                                "ORDER BY l.confidence DESC, length(t.slug) - length(replace(t.slug, '.', '')) DESC LIMIT 1");
        best.bind (1, in.sampleId);
        if (best.step())
            db.prepare ("UPDATE sample_labels SET is_primary = 1 WHERE sample_id = ?1 AND taxon_id = ?2").bind (1, in.sampleId).bind (2, best.int64 (0)).exec();
    }
}

static void writeSearchText (db::Database& db, std::int64_t sampleId);

void refreshSearchText (db::Database& db, std::int64_t sampleId)
{
    // In a batch once for each sample, after everything else: it is made from what the changes left (db::Batch, SV-R26).
    if (db.deferInBatch (sampleId, [] (db::Database& d, const std::vector<std::int64_t>& ids) { for (const auto id : ids) writeSearchText (d, id); })) return;
    writeSearchText (db, sampleId);
}

static void writeSearchText (db::Database& db, std::int64_t sampleId)
{
    auto st = db.prepare ("SELECT s.filename, fo.rel_path, COALESCE(u.notes, ''), COALESCE(p.name, ''),"
                          " (SELECT group_concat(t.name, ' ') FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = s.id AND l.state = 'active'),"
                          " (SELECT group_concat(g.name, ' ') FROM sample_tags x JOIN tags g ON g.id = x.tag_id WHERE x.sample_id = s.id)"
                          " FROM sample_files s JOIN folders fo ON fo.id = s.folder_id LEFT JOIN sample_user u ON u.sample_id = s.id"
                          " LEFT JOIN packs p ON p.id = s.pack_id WHERE s.id = ?1");
    st.bind (1, sampleId);
    if (! st.step()) return;
    std::string stem = st.text (0);
    if (auto dot = stem.rfind ('.'); dot != std::string::npos) stem = stem.substr (0, dot);
    std::string name = stem;
    for (auto& t : tokenize (stem)) name += " " + t.lower;
    std::string folders = st.text (1);
    for (auto& t : tokenize (st.text (1))) folders += " " + t.lower;
    db.prepare ("DELETE FROM sample_fts WHERE rowid = ?1").bind (1, sampleId).exec();
    db.prepare ("INSERT INTO sample_fts (rowid, name, folders, pack, labels, tags, notes) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)")
        .bind (1, sampleId).bind (2, name).bind (3, folders).bind (4, st.text (3)).bind (5, st.text (4)).bind (6, st.text (5)).bind (7, st.text (2)).exec();
}

// ---- user edits --------------------------------------------------------------------------------
static void feedback (db::Database& db, std::int64_t id, const std::string& subject, std::optional<std::int64_t> taxon,
                      const std::string& newValue, const char* action)
{
    db.prepare ("INSERT INTO label_feedback (sample_id, subject, taxon_id, new_value, action, created_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6)")
        .bind (1, id).bind (2, subject).bindOpt (3, taxon).bind (4, newValue).bind (5, action).bind (6, nowIso()).exec();
}

static void upsertUser (db::Database& db, std::int64_t id, const char* column, const std::string& valueSql, const std::function<void (db::Statement&)>& bindValue)
{
    auto st = db.prepare (std::string ("INSERT INTO sample_user (sample_id, ") + column + ", updated_at) VALUES (?1, " + valueSql + ", ?3) "
                          "ON CONFLICT (sample_id) DO UPDATE SET " + column + " = excluded." + column + ", updated_at = excluded.updated_at");
    st.bind (1, id).bind (3, nowIso());
    bindValue (st);
    st.exec();
}

void setRating (db::Database& db, std::int64_t id, int stars)
{
    db::Transaction t (db);
    upsertUser (db, id, "rating", "?2", [&] (db::Statement& s) { s.bind (2, std::clamp (stars, 0, 5)); });
    t.commit();
}

void setFavourite (db::Database& db, std::int64_t id, bool fav)
{
    db::Transaction t (db);
    upsertUser (db, id, "favourite", "?2", [&] (db::Statement& s) { s.bind (2, fav ? 1 : 0); });
    t.commit();
}

void setNotes (db::Database& db, std::int64_t id, const std::string& notes)
{
    db::Transaction t (db);
    upsertUser (db, id, "notes", "?2", [&] (db::Statement& s) { s.bind (2, notes); });
    refreshSearchText (db, id);
    t.commit();
}

void setUserAttribute (db::Database& db, std::int64_t id, const std::string& key, std::optional<double> num, std::optional<std::string> text, bool lock)
{
    db::Transaction t (db);
    const bool known = num || text;
    db.prepare ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_text, value_state, source, confidence, locked, has_conflict, updated_at)"
                " VALUES (?1, ?2, ?3, ?4, ?5, 'user_override', 1.0, ?6, 0, ?7)"
                " ON CONFLICT (sample_id, attr_key) DO UPDATE SET value_num = excluded.value_num, value_text = excluded.value_text,"
                " value_state = excluded.value_state, source = 'user_override', confidence = 1.0, locked = excluded.locked,"
                " has_conflict = 0, updated_at = excluded.updated_at")
        .bind (1, id).bind (2, key).bindOpt (3, num).bindOpt (4, text).bind (5, known ? "known" : "not_applicable")
        .bind (6, lock ? 1 : 0).bind (7, nowIso()).exec();
    db.prepare ("INSERT INTO assertions (sample_id, subject, value_text, value_num, source, confidence, producer, created_at)"
                " VALUES (?1, ?2, ?3, ?4, 'user_override', 1.0, 'user', ?5)")
        .bind (1, id).bind (2, key).bindOpt (3, text).bindOpt (4, num).bind (5, nowIso()).exec();
    feedback (db, id, key, std::nullopt, text ? *text : num ? std::to_string (*num) : "n/a", "override");
    t.commit();
}

void setUserPrimaryCategory (db::Database& db, std::int64_t id, std::int64_t taxon)
{
    db::Transaction t (db);
    db.prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'category'").bind (1, id).exec();   // SV-R24: not "none" any more
    db.prepare ("UPDATE sample_labels SET is_primary = 0, updated_at = ?2 WHERE sample_id = ?1 AND is_primary = 1 "
                "AND EXISTS (SELECT 1 FROM taxonomy kt WHERE kt.id = sample_labels.taxon_id AND kt.kind = 'category')").bind (1, id).bind (2, nowIso()).exec();
    db.prepare ("INSERT INTO sample_labels (sample_id, taxon_id, state, source, confidence, is_primary, locked, updated_at)"
                " VALUES (?1, ?2, 'active', 'user_override', 1.0, 1, 0, ?3)"
                " ON CONFLICT (sample_id, taxon_id) DO UPDATE SET state = 'active', source = 'user_override', confidence = 1.0,"
                " is_primary = 1, updated_at = excluded.updated_at")
        .bind (1, id).bind (2, taxon).bind (3, nowIso()).exec();
    feedback (db, id, "label", taxon, "primary", "override");
    refreshSearchText (db, id);
    t.commit();
}

void rejectLabel (db::Database& db, std::int64_t id, std::int64_t taxon)
{
    db::Transaction t (db);
    db.prepare ("INSERT INTO sample_labels (sample_id, taxon_id, state, source, confidence, is_primary, locked, updated_at)"
                " VALUES (?1, ?2, 'rejected', 'user_override', 1.0, 0, 0, ?3)"
                " ON CONFLICT (sample_id, taxon_id) DO UPDATE SET state = 'rejected', source = 'user_override', is_primary = 0,"
                " updated_at = excluded.updated_at")
        .bind (1, id).bind (2, taxon).bind (3, nowIso()).exec();
    feedback (db, id, "label", taxon, "rejected", "reject");
    refreshSearchText (db, id);
    t.commit();
}

void addTag (db::Database& db, std::int64_t id, const std::string& tag)
{
    const std::string name = trim (tag);
    if (name.empty()) return;
    db::Transaction t (db);
    db.prepare ("INSERT OR IGNORE INTO tags (name) VALUES (?1)").bind (1, name).exec();
    db.prepare ("INSERT OR IGNORE INTO sample_tags (sample_id, tag_id, source) SELECT ?1, id, 'user' FROM tags WHERE name = ?2")
        .bind (1, id).bind (2, name).exec();
    refreshSearchText (db, id);
    t.commit();
}

void removeTag (db::Database& db, std::int64_t id, const std::string& tag)
{
    db::Transaction t (db);
    db.prepare ("DELETE FROM sample_tags WHERE sample_id = ?1 AND tag_id = (SELECT id FROM tags WHERE name = ?2)").bind (1, id).bind (2, tag).exec();
    refreshSearchText (db, id);
    t.commit();
}

} // namespace sv::library
