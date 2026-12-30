#include "sv/editor/RecipeStore.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/SliceStage.h"
#include <cmath>
#include <exception>

namespace sv::editor {

namespace {

Error dbError (const std::exception& e) { return Error { "database_error", e.what() }; }

std::optional<std::int64_t> outRoot (const recipe::Recipe& r)
{
    if (r.pitch.targetNote.hasValue()) return *r.pitch.targetNote.value;
    if (r.pitch.rootNote.hasValue()) return r.pitch.rootNote.value->midi + r.pitch.transposeSemitones;
    return std::nullopt;
}

std::optional<double> outBpm (const recipe::Recipe& r)
{
    if (r.time.mode == recipe::TimeMode::bpmSync && r.time.targetBpm) return *r.time.targetBpm;
    return std::nullopt;
}

std::int64_t outDurationMs (const recipe::Recipe& r)
{
    if (r.source.sampleRate <= 0) return 0;
    const auto frames = recipe::usesSchema11 (r) ? render::sliceStageFrames (r).value_or (0) : render::outputFrames (r);
    return (std::int64_t) std::llround ((double) frames * 1000.0 / (double) r.source.sampleRate);
}

VirtualSampleRecord readVirtual (db::Statement& s)
{
    VirtualSampleRecord v;
    v.id = s.int64 (0);
    v.uuid = s.text (1);
    v.sourceSampleId = s.int64 (2);
    v.recipeId = s.int64 (3);
    v.name = s.text (4);
    v.variationOf = s.optInt (5);
    v.createdAt = s.text (6);
    v.updatedAt = s.text (7);
    return v;
}

/** Whether a slice marker points to it (ADR-0041). Asked inside the write transaction. */
bool linkedSlice (db::Database& db, std::int64_t virtualId)
{
    if (db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'virtual_slices'") == 0) return false;
    auto s = db.prepare ("SELECT 1 FROM virtual_slices WHERE slice_virtual_id = ?");
    s.bind (1, virtualId);
    return s.step();
}

constexpr const char* virtualColumns = "id, uuid, source_sample_id, recipe_id, name, variation_of_id, created_at, updated_at";

} // namespace

Result<std::int64_t> RecipeStore::put (const recipe::Recipe& r)
{
    if (const auto errors = recipe::validate (r); ! errors.empty())
        return Error { "invalid_recipe", (errors[0].path.empty() ? "" : errors[0].path + ": ") + errors[0].message };
    if (recipe::usesSchema11 (r) && ! schema11)
        return Error { "recipe_version_off", "Break to tempo by slices is not switched on in this version, so the edit is not saved" };
    try
    {
        const auto hash = recipe::recipeHashBytes (r);
        const auto json = recipe::canonicalJson (r);
        auto find = db.prepare ("SELECT id, schema_version, json FROM recipes WHERE hash = ?");
        find.bindBlob (1, hash.data(), hash.size());
        if (find.step())
        {
            // The row with this hash holds this text, or it is damaged. A damaged one is never used for a new edit (Review 10)
            if (find.text (1) != r.schemaVersion || find.text (2) != json)
                return Error { "recipe_damaged", "The library holds a damaged copy of this edit (recipe " + std::to_string (find.int64 (0)) + "). Nothing was saved. A backup of the library has the undamaged one" };
            return find.int64 (0);
        }
        auto ins = db.prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?, ?, ?, ?, ?)");
        ins.bindBlob (1, hash.data(), hash.size()).bind (2, r.schemaVersion).bind (3, r.engine.renderVersion)
           .bind (4, json).bind (5, nowIso());
        ins.exec();
        return db.lastInsertId();
    }
    catch (const std::exception& e) { return dbError (e); }
}

Result<recipe::Recipe> RecipeStore::recipe (std::int64_t recipeId)
{
    try
    {
        auto s = db.prepare ("SELECT json FROM recipes WHERE id = ?");
        s.bind (1, recipeId);
        if (! s.step()) return Error { "not_found", "no recipe " + std::to_string (recipeId) };
        auto parsed = recipe::parse (s.text (0));
        if (! parsed.ok())
            return Error { "invalid_recipe", "stored recipe " + std::to_string (recipeId) + ": "
                                             + (parsed.errors.empty() ? std::string ("unreadable") : parsed.errors[0].message) };
        return *std::move (parsed.recipe);
    }
    catch (const std::exception& e) { return dbError (e); }
}

Result<VirtualSampleRecord> RecipeStore::create (std::int64_t sourceSampleId, const std::string& name, const recipe::Recipe& r,
                                                 std::optional<std::int64_t> variationOf, const std::string& note)
{
    try
    {
        db::Transaction tx (db);
        auto recipeId = put (r);
        if (! recipeId) return recipeId.error();
        const std::string now = nowIso(), uuid = newUuid();
        auto ins = db.prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, variation_of_id, out_duration_ms, "
                               "out_root_midi, out_bpm, out_channels, created_at, updated_at, id) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
        const std::int64_t id = db::nextRowId (db, db::KeptIds::virtualSamples);     // SV-ENG-005: never one a deleted virtual sample had
        ins.bind (1, uuid).bind (2, sourceSampleId).bind (3, *recipeId).bind (4, name).bindOpt (5, variationOf)
           .bind (6, outDurationMs (r)).bindOpt (7, outRoot (r)).bindOpt (8, outBpm (r)).bind (9, render::channelsOut (r))
           .bind (10, now).bind (11, now).bind (12, id);
        ins.exec();
        auto hist = db.prepare ("INSERT INTO virtual_recipe_history (virtual_id, seq, recipe_id, saved_at, note) VALUES (?, 1, ?, ?, ?)");
        hist.bind (1, id).bind (2, *recipeId).bind (3, now);
        if (note.empty()) hist.bindNull (4); else hist.bind (4, note);
        hist.exec();
        tx.commit();
        return VirtualSampleRecord { id, uuid, sourceSampleId, *recipeId, name, variationOf, now, now };
    }
    catch (const std::exception& e) { return dbError (e); }
}

Result<RecipeVersion> RecipeStore::save (std::int64_t virtualId, const recipe::Recipe& r, const std::string& note)
{
    try
    {
        db::Transaction tx (db);
        auto current = virtualSample (virtualId);
        if (! current) return current.error();
        if (linkedSlice (db, virtualId))
        {
            if (r.schemaVersion != recipe::currentSchemaVersion) return Error { "slice_recipe_version", db::sliceLinkRefused };
            // what is there now is of a later app, or damaged: it is not saved over
            const auto now = recipe (current->recipeId);
            if (! now || now->schemaVersion != recipe::currentSchemaVersion)
                return Error { "slice_unreadable", "The edit that this slice has in the library cannot be used by this version, so it is left as it is. Save as a new sample instead" };
        }
        auto recipeId = put (r);
        if (! recipeId) return recipeId.error();
        auto last = db.prepare ("SELECT seq, recipe_id, saved_at, coalesce(note, '') FROM virtual_recipe_history WHERE virtual_id = ? ORDER BY seq DESC LIMIT 1");
        last.bind (1, virtualId);
        RecipeVersion prev;
        if (last.step()) prev = { last.int64 (0), last.int64 (1), last.text (2), last.text (3) };
        const auto hash = recipe::recipeHash (r);
        prev.recipeHash = hash;
        if (current->recipeId == *recipeId && prev.recipeId == *recipeId) return prev;   // nothing changed
        const std::string now = nowIso();
        auto up = db.prepare ("UPDATE virtual_samples SET recipe_id = ?, out_duration_ms = ?, out_root_midi = ?, out_bpm = ?, out_channels = ?, "
                              "updated_at = ? WHERE id = ?");
        up.bind (1, *recipeId).bind (2, outDurationMs (r)).bindOpt (3, outRoot (r)).bindOpt (4, outBpm (r)).bind (5, render::channelsOut (r))
          .bind (6, now).bind (7, virtualId);
        up.exec();
        RecipeVersion v { prev.seq + 1, *recipeId, now, note, hash };
        auto hist = db.prepare ("INSERT INTO virtual_recipe_history (virtual_id, seq, recipe_id, saved_at, note) VALUES (?, ?, ?, ?, ?)");
        hist.bind (1, virtualId).bind (2, v.seq).bind (3, *recipeId).bind (4, now);
        if (note.empty()) hist.bindNull (5); else hist.bind (5, note);
        hist.exec();
        tx.commit();
        return v;
    }
    catch (const std::exception& e) { return dbError (e); }
}

Result<VirtualSampleRecord> RecipeStore::virtualSample (std::int64_t virtualId)
{
    try
    {
        auto s = db.prepare (std::string ("SELECT ") + virtualColumns + " FROM virtual_samples WHERE id = ?");
        s.bind (1, virtualId);
        if (! s.step()) return Error { "not_found", "no virtual sample " + std::to_string (virtualId) };
        return readVirtual (s);
    }
    catch (const std::exception& e) { return dbError (e); }
}

Result<std::vector<RecipeVersion>> RecipeStore::versions (std::int64_t virtualId)
{
    try
    {
        auto s = db.prepare ("SELECT h.seq, h.recipe_id, h.saved_at, coalesce(h.note, ''), r.hash FROM virtual_recipe_history h "
                             "JOIN recipes r ON r.id = h.recipe_id WHERE h.virtual_id = ? ORDER BY h.seq DESC");
        s.bind (1, virtualId);
        std::vector<RecipeVersion> out;
        while (s.step())
        {
            const auto h = s.blob (4);
            out.push_back ({ s.int64 (0), s.int64 (1), s.text (2), s.text (3), toHex (h.data(), h.size()) });
        }
        return out;
    }
    catch (const std::exception& e) { return dbError (e); }
}

Result<std::vector<VirtualSampleRecord>> RecipeStore::virtualSamplesOf (std::int64_t sourceSampleId)
{
    try
    {
        auto s = db.prepare (std::string ("SELECT ") + virtualColumns
                             + " FROM virtual_samples WHERE source_sample_id = ? AND trashed_at IS NULL ORDER BY updated_at DESC, id DESC");
        s.bind (1, sourceSampleId);
        std::vector<VirtualSampleRecord> out;
        while (s.step()) out.push_back (readVirtual (s));
        return out;
    }
    catch (const std::exception& e) { return dbError (e); }
}

} // namespace sv::editor
