#include "sv/export/DatabaseCatalogue.h"

#include "sv/contracts/PcmAccess.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"

#include <cmath>

namespace sv::exp {

namespace {

std::string lowerAscii (std::string s)
{
    for (auto& ch : s) if (ch >= 'A' && ch <= 'Z') ch = (char) (ch - 'A' + 'a');
    return s;
}

} // namespace

DatabaseCatalogue::DatabaseCatalogue (db::Database& database) : db_ (database) { refreshLibraries(); }

void DatabaseCatalogue::refreshLibraries()
{
    roots_.clear();
    for (const auto& l : library::listLibraries (db_)) roots_[l.id] = l.root;
}

Result<ItemInfo> DatabaseCatalogue::describe (const ItemRef& ref) const
{
    try
    {
        if (ref.kind == ItemRef::Kind::sample) return original (ref.id, ref);
        if (const auto u = unsaved_.find (ref.id); u != unsaved_.end())
        {
            if (! u->second.recipe) return fail (errc::recipeUnavailable, "\"" + u->second.name + "\" has no recipe");
            auto info = edited (ref, u->second.sampleId, u->second.name, recipe::recipeHash (*u->second.recipe), u->second.recipe.get());
            if (info) info->unsavedOf = u->second.sampleId;
            return info;
        }
        auto st = db_.prepare ("SELECT v.source_sample_id, v.name, lower(hex(r.hash)), r.json FROM virtual_samples v"
                               " JOIN recipes r ON r.id = v.recipe_id WHERE v.id = ?1");
        st.bind (1, ref.id);
        if (! st.step()) return fail (errc::notFound, "no virtual sample " + std::to_string (ref.id));
        const auto sourceId = st.int64 (0);
        const auto name = st.text (1);
        const auto recipeHash = st.text (2);
        const auto recipe = recipe::parse (st.text (3));
        return edited (ref, sourceId, name, recipeHash, recipe.ok() ? &*recipe.recipe : nullptr);
    }
    catch (const db::Error& e) { return fail (errc::ioError, std::string ("library database: ") + e.what()); }
}

Result<ItemInfo> DatabaseCatalogue::edited (const ItemRef& ref, std::int64_t sourceId, const std::string& name, const std::string& recipeHash, const recipe::Recipe* r) const
{
    auto info = original (sourceId, ref);
    if (! info) return info.error();
    info->name = name;
    info->recipeHash = recipeHash;
    // The source's tempo, key, type and Phase 1 measurements describe the source's audio, not the render's (a
    // recipe can repitch, trim or reverse it): a virtual sample carries none of them. Its root note is the one its
    // file states, from the function that writes it there, so that file, program and name agree (D-59, ADR-0037).
    info->rootMidi.reset();
    if (const auto root = library::establishedRootNote (db_, sourceId)) info->sourceRoot = root->midi;
    if (r != nullptr)
        if (const auto stated = render::recipeMetadata (*r, info->sourceRoot).rootMidi)
        {
            info->rootMidi = (int) *stated;
            info->rootBeforeRepitch = (int) *stated - (int) r->pitch.transposeSemitones;
        }
    info->tempo.reset();
    info->key.reset();
    info->type.reset();
    info->measured.reset();
    return info;
}

Result<ItemInfo> DatabaseCatalogue::original (std::int64_t sampleId, const ItemRef& as) const
{
    auto st = db_.prepare ("SELECT library_id, rel_path, filename, extension, size_bytes, lower(hex(content_hash)), lower(hex(audio_hash)),"
                           " sample_rate, bit_depth, is_float, channels, frames, status FROM sample_files WHERE id = ?1");
    st.bind (1, sampleId);
    if (! st.step()) return fail (errc::notFound, "no sample " + std::to_string (sampleId));
    const auto root = roots_.find (st.int64 (0));
    if (root == roots_.end()) return fail (errc::notFound, "no library for sample " + std::to_string (sampleId));
    ItemInfo i;
    i.ref = as;
    i.sourcePath = root->second / utf8ToPath (st.text (1));
    i.originalFileName = st.text (2);
    i.name = pathToUtf8 (utf8ToPath (i.originalFileName).stem());
    i.container = lowerAscii (st.text (3));
    i.bytes = (std::uint64_t) st.int64 (4);
    i.sourceContentHash = st.isNull (5) ? std::string() : contracts::hashText (st.text (5));
    i.sourcePcmHash = st.isNull (6) ? std::string() : contracts::hashText (st.text (6));
    i.sampleRate = st.isNull (7) ? 0.0 : (double) st.int64 (7);
    i.bitDepth = st.isNull (8) ? 0 : st.int32 (8);
    i.isFloat = ! st.isNull (9) && st.int64 (9) != 0;
    i.channels = st.isNull (10) ? 0 : st.int32 (10);
    i.frames = st.isNull (11) ? 0 : st.int64 (11);
    const auto status = st.text (12);
    i.online = status != "offline" && status != "missing";

    // Attributes as the library holds them (one row per key: the user's value when set, rule 4), only
    // values in the 'known' state.
    auto at = db_.prepare ("SELECT attr_key, value_text, value_num FROM sample_attributes WHERE sample_id = ?1 AND value_state = 'known'"
                           " AND attr_key IN ('root_note', 'bpm', 'key', 'one_shot')");
    at.bind (1, sampleId);
    while (at.step())
    {
        const auto key = at.text (0);
        if (key == "root_note" && ! at.isNull (2)) { const auto v = at.real (2); if (v >= 0 && v <= 127) i.rootMidi = (int) std::lround (v); }
        else if (key == "bpm" && ! at.isNull (2) && at.real (2) > 0) i.tempo = at.real (2);
        else if (key == "key" && ! at.isNull (1)) i.key = at.text (1);
        else if (key == "one_shot" && ! at.isNull (2)) i.type = at.real (2) != 0 ? std::string ("one-shot") : std::string ("loop");
    }
    auto cat = db_.prepare ("SELECT t.name FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id"
                            " WHERE l.sample_id = ?1 AND l.state = 'active' AND l.is_primary = 1 AND t.kind = 'category' LIMIT 1");
    cat.bind (1, sampleId);
    if (cat.step() && ! cat.isNull (0)) i.category = cat.text (0);

    // Phase 1 measurements for pack QA (F-21): absent values stay absent (missing data is never a pass).
    auto ft = db_.prepare ("SELECT true_peak_dbtp, loudness_max_momentary, dc_offset, clipped_samples, lead_silence_ms"
                           " FROM sample_features WHERE sample_id = ?1");
    ft.bind (1, sampleId);
    if (ft.step())
    {
        SourceMeasurements m;
        if (! ft.isNull (0)) m.truePeakDbtp = ft.real (0);
        if (! ft.isNull (1)) m.loudnessMaxMomentary = ft.real (1);
        if (! ft.isNull (2)) m.dcOffset = ft.real (2);
        if (! ft.isNull (3)) m.clippedSamples = ft.int64 (3);
        if (! ft.isNull (4)) m.leadSilenceMs = ft.real (4);
        i.measured = m;
    }
    return i;
}

} // namespace sv::exp
