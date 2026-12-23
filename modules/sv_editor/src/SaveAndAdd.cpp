#include "sv/editor/SaveAndAdd.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include <cmath>
#include <cstdio>
#include <exception>
#include <map>
#include <set>

namespace sv::editor {

using virt::NodeKind;
using virt::fail;
namespace errc = virt::errc;

namespace {

std::string quoted (std::string_view s) { return "\u201c" + std::string (s) + "\u201d"; }

std::string fixed (double v, int digits)
{
    char b[64];
    std::snprintf (b, sizeof b, "%.*f", digits, v);
    return b;
}
std::string withSign (double v, int digits) { return (v < 0 ? "\u2212" : "+") + fixed (std::abs (v), digits); }

struct SourceRow { std::string uuid; std::string filename; };

std::optional<SourceRow> sourceRow (db::Database& db, std::int64_t sampleId)
{
    auto s = db.prepare ("SELECT uuid, filename FROM sample_files WHERE id = ?1");
    s.bind (1, sampleId);
    if (! s.step()) return std::nullopt;
    return SourceRow { s.text (0), s.text (1) };
}

/** The recipe renders the original as it is: a neutral recipe but for the engine it names. */
bool changesNothing (const recipe::Recipe& r)
{
    auto neutral = recipe::makeNeutral ({ r.source.sampleUuid, r.source.audioHash, r.source.sampleRate, r.source.channels, r.source.frames });
    neutral.engine = r.engine;
    neutral.schemaVersion = r.schemaVersion;
    return neutral == r;
}

/** The names shown in a folder, as compared: ASCII case and surrounding spaces ignored (as the Organiser compares siblings). */
std::set<std::string> namesIn (db::Database& db, virt::NodeId node)
{
    auto s = db.prepare ("SELECT COALESCE(i.display_name, v.name, f.filename), i.display_name IS NULL AND v.id IS NULL FROM collection_items i"
                         " LEFT JOIN virtual_samples v ON v.id = i.virtual_id LEFT JOIN sample_files f ON f.id = i.sample_id"
                         " WHERE i.node_id = ?1 AND v.trashed_at IS NULL");
    s.bind (1, node.value);
    std::set<std::string> out;
    while (s.step())
    {
        const auto name = s.text (0);
        out.insert (toLower (trim (s.int64 (1) != 0 ? pathToUtf8 (utf8ToPath (name).stem()) : name)));
    }
    return out;
}

std::string kindText (NodeKind k)
{
    switch (k)
    {
        case NodeKind::group: return "a divider";
        case NodeKind::smartFolder: return "a smart folder";
        case NodeKind::folder: return "a folder";
        case NodeKind::collection: return "a collection";
        case NodeKind::songProject: return "a song project";
        case NodeKind::packProject: return "a pack project";
    }
    return "this";
}

/** The checks both functions make. `target`: the existing folder, or nothing when one is to be made. */
struct Checked { SaveAndAddPlan plan; std::optional<virt::NodeId> target; std::string name, folderName; };

Result<Checked> check (virt::Organiser& org, const SaveAndAddRequest& rq)
{
    auto& db = org.database();
    Checked c;
    if (const auto errors = recipe::validate (rq.recipe); ! errors.empty())
        return Error { "invalid_recipe", (errors[0].path.empty() ? "" : errors[0].path + ": ") + errors[0].message };
    if (const auto why = render::checkRenderable (rq.recipe); ! why.empty())
    {
        std::string text = "This edit cannot be rendered, so it is not saved into a folder: ";
        for (std::size_t i = 0; i < why.size(); ++i) text += (i ? "; " : "") + why[i].message;
        return Error { why[0].code, text };
    }
    const auto source = sourceRow (db, rq.sourceSampleId);
    if (! source || source->uuid != rq.recipe.source.sampleUuid)
        return fail (errc::notFound, "The sample this edit was made from is no longer in the library. Nothing was saved.");

    // ---- where it goes
    const auto& d = rq.destination;
    if (d.node.has_value() == d.create.has_value()) return fail (errc::invalidArgument, "Choose one folder, or name one new folder.");
    if (d.node)
    {
        auto n = org.node (*d.node);
        if (! n) return n.error();
        if (! virt::holdsItems (n->kind))
            return fail (errc::notAllowed, quoted (n->name) + " is " + kindText (n->kind)
                                           + (n->kind == NodeKind::smartFolder ? ": it fills itself from its rules. Choose a folder, a collection or a project."
                                                                               : ": it holds folders, not samples. Choose or make a folder inside it."));
        auto label = org.label (*d.node);
        if (! label) return label.error();
        const auto path = label->pathText();
        c.plan.destinationText = path.empty() ? label->display() : path + " \u203a " + label->display();
        c.target = *d.node;
    }
    else
    {
        if (d.create->divider) return fail (errc::notAllowed, "A divider holds folders, not samples. Make a folder for the sample.");
        c.folderName = trim (d.create->name);
        if (auto ok = org.checkName (c.folderName); ! ok) return ok.error();
        std::string parentText;
        std::optional<NodeKind> parentKind;
        if (d.create->parent)
        {
            auto p = org.node (*d.create->parent);
            if (! p) return p.error();
            parentKind = p->kind;
            auto depth = org.depth (*d.create->parent);
            if (! depth) return depth.error();
            if (*depth + 1 > virt::maxDepth) return fail (errc::depthLimit, "Folders can be nested up to " + std::to_string (virt::maxDepth) + " levels deep.");
            auto label = org.label (*d.create->parent);
            if (! label) return label.error();
            const auto path = label->pathText();
            parentText = (path.empty() ? label->display() : path + " \u203a " + label->display()) + " \u203a ";
        }
        if (! virt::childAllowed (parentKind, NodeKind::folder))
            return fail (errc::notAllowed, "A folder cannot go inside " + (parentKind ? kindText (*parentKind) : std::string ("this")) + ".");
        c.plan.destinationText = parentText + c.folderName;
        auto beside = org.children (d.create->parent);
        if (! beside) return beside.error();
        for (const auto id : *beside)
            if (auto n = org.node (id); n && n->kind == NodeKind::folder && toLower (trim (n->name)) == toLower (c.folderName)) { c.plan.sameNamedFolder = id; break; }
    }

    // ---- what is added, under which name
    if (changesNothing (rq.recipe))
    {
        c.plan.addsOriginal = true;
        c.plan.name = pathToUtf8 (utf8ToPath (source->filename).stem());
        if (c.target)
        {
            auto there = db.prepare ("SELECT 1 FROM collection_items WHERE node_id = ?1 AND sample_id = ?2");
            there.bind (1, c.target->value).bind (2, rq.sourceSampleId);
            c.plan.alreadyThere = there.step();
        }
        return c;
    }
    c.name = trim (rq.name);
    if (auto ok = org.checkName (c.name); ! ok) return ok.error();
    c.plan.name = c.name;
    if (c.target)
    {
        const auto taken = namesIn (db, *c.target);
        for (int i = 2; taken.count (toLower (c.plan.name)) != 0; ++i)
        {
            c.plan.name = c.name + " " + std::to_string (i);
            c.plan.numberAdded = true;
        }
        if (auto ok = org.checkName (c.plan.name); ! ok) return ok.error();
    }
    return c;
}

} // namespace

Result<SaveAndAddPlan> planSaveAndAdd (virt::Organiser& organiser, const SaveAndAddRequest& request)
{
    try
    {
        auto c = check (organiser, request);
        if (! c) return c.error();
        return c->plan;
    }
    catch (const std::exception& e) { return fail (errc::database, e.what()); }
}

Result<SavedAndAdded> saveAndAdd (virt::Organiser& organiser, const virt::WriteGuard& guard, const SaveAndAddRequest& request)
{
    if (guard) if (auto why = guard()) return fail (errc::notAllowed, *why);
    auto& db = organiser.database();
    SavedAndAdded out;
    try
    {
        auto c = check (organiser, request);
        if (! c) return c.error();
        if (c->plan.numberAdded)
            return fail (nameTaken, quoted (c->name) + " is in " + quoted (c->plan.destinationText) + " already. " + quoted (c->plan.name) + " is free.");
        if (c->plan.alreadyThere) { out.node = *c->target; return out; }   // nothing to add: no empty undo step

        const auto done = organiser.batch ("Save & Add " + quoted (c->plan.name) + " to " + quoted (c->plan.destinationText), [&]() -> Result<void>
        {
            if (c->target) out.node = *c->target;
            else
            {
                virt::NewNode n;
                n.kind = NodeKind::folder;
                n.name = c->folderName;
                n.parent = request.destination.create->parent;
                auto made = organiser.create (n);
                if (! made) return made.error();
                out.node = *made;
                out.createdFolder = true;
            }
            virt::ItemRef ref { virt::ItemRef::Kind::sample, request.sourceSampleId };
            if (! c->plan.addsOriginal)
            {
                const auto saved = organiser.record ({}, [&] (virt::ChangeRecorder& rec) -> Result<void>
                {
                    auto v = RecipeStore (db).create (request.sourceSampleId, c->plan.name, request.recipe);
                    if (! v) return v.error();
                    // The step must return it to Recently deleted, not delete it: it is made as one that is there, and what the
                    // step records is that it is taken out. All of it is this one transaction.
                    db.prepare ("UPDATE virtual_samples SET trashed_at = ?2 WHERE id = ?1").bind (1, v->id).bind (2, v->createdAt).exec();
                    rec.touch ("virtual_samples", v->id);
                    db.prepare ("UPDATE virtual_samples SET trashed_at = NULL WHERE id = ?1").bind (1, v->id).exec();
                    out.variation = *v;
                    return {};
                });
                if (! saved) return saved;
                ref = { virt::ItemRef::Kind::virtualSample, out.variation->id };
            }
            auto added = organiser.addItems (out.node, { ref });
            if (! added) return added.error();
            if (added->added.size() != 1) return fail (errc::database, "The reference was not added; nothing was saved.");
            out.itemId = added->added.front();
            return {};
        });
        if (! done) return done.error();
        return out;
    }
    catch (const std::exception& e) { return fail (errc::database, e.what()); }
}

// ---------------------------------------------------------------------------------------------------------------- rows
std::string recipeSummary (const recipe::Recipe& r)
{
    std::vector<std::string> parts;
    const double rate = r.source.sampleRate > 0 ? (double) r.source.sampleRate : 1.0;
    if (r.region.startFrame != 0 || r.region.endFrame != r.source.frames)
        parts.push_back ("cropped to " + fixed ((double) (r.region.endFrame - r.region.startFrame) / rate, 2) + " s of the source");
    if (r.region.dcRemove.value_or (false)) parts.push_back ("DC removed");
    if (r.channels.mode != recipe::ChannelMode::preserve) parts.push_back ("channels: " + std::string (recipe::toString (r.channels.mode)));
    if (r.channels.invertPolarity) for (const bool b : *r.channels.invertPolarity) if (b) { parts.push_back ("polarity inverted"); break; }
    if (r.region.reverse) parts.push_back ("reversed");
    if (r.pitch.transposeSemitones != 0 || r.pitch.fineCents != 0)
    {
        std::string p = r.pitch.mode == recipe::PitchMode::repitch ? "repitched" : "pitch shifted";
        if (r.pitch.transposeSemitones != 0) p += " " + withSign ((double) r.pitch.transposeSemitones, 0) + " st";
        if (r.pitch.fineCents != 0) p += " " + withSign (r.pitch.fineCents, 0) + " ct";
        parts.push_back (p);
    }
    if (r.time.mode != recipe::TimeMode::none) parts.push_back ("time stretched");
    for (const auto& e : r.effects)
    {
        std::string name = e.label && ! e.label->empty() ? *e.label : std::string (e.type());
        for (auto& ch : name) if (ch == '_') ch = ' ';
        if (const auto* w = std::get_if<recipe::StereoWidthParams> (&e.params)) name = "stereo width " + fixed (w->width * 100, 0) + " %";
        parts.push_back (name + (e.bypass ? " (off)" : ""));
    }
    if (r.loop.enabled) parts.push_back ("loop");
    if (r.envelope.fadeIn.frames > 0) parts.push_back ("fade in");
    if (r.envelope.fadeOut.frames > 0) parts.push_back ("fade out");
    if (r.envelope.amp.hasValue()) parts.push_back ("envelope");
    if (r.level.gainDb != 0) parts.push_back ("gain " + withSign (r.level.gainDb, 1) + " dB");
    if (r.level.normalise.mode != recipe::NormaliseMode::none) parts.push_back ("normalised");
    if (parts.empty()) return "No changes";
    std::string text;
    for (const auto& p : parts) text += (text.empty() ? "" : ", ") + p;
    if (text[0] >= 'a' && text[0] <= 'z') text[0] = (char) (text[0] - 'a' + 'A');
    return text;
}

Result<std::vector<FolderRow>> folderRows (db::Database& db, virt::NodeId node)
{
    try
    {
        {
            auto n = db.prepare ("SELECT 1 FROM collection_nodes WHERE id = ?1");
            n.bind (1, node.value);
            if (! n.step()) return fail (errc::notFound, "No folder with id " + std::to_string (node.value) + ".");
        }
        auto s = db.prepare (
            "SELECT i.id, i.display_name, v.id, v.name, v.recipe_id, v.out_duration_ms, v.out_root_midi, v.out_bpm, r.json,"     // 0-8
            " f.id, f.filename, f.status, f.duration_ms, l.state, b.value_num, n.value_num,"                                     // 9-15
            " CASE WHEN v.id IS NULL THEN 1 ELSE (SELECT count(*) FROM collection_items x WHERE x.virtual_id = v.id) END"        // 16
            " FROM collection_items i"
            " LEFT JOIN virtual_samples v ON v.id = i.virtual_id"
            " LEFT JOIN recipes r ON r.id = v.recipe_id"
            " JOIN sample_files f ON f.id = COALESCE(v.source_sample_id, i.sample_id)"
            " JOIN libraries l ON l.id = f.library_id"
            " LEFT JOIN sample_attributes b ON b.sample_id = f.id AND b.attr_key = 'bpm' AND b.value_state = 'known'"
            " LEFT JOIN sample_attributes n ON n.sample_id = f.id AND n.attr_key = 'root_note' AND n.value_state = 'known'"
            " WHERE i.node_id = ?1 AND v.trashed_at IS NULL ORDER BY i.sort_key, i.id");
        s.bind (1, node.value);

        struct Known { std::string text, problem; double speed = 1; bool carriesTempo = false; std::int64_t transpose = 0; bool readable = false; };
        std::map<std::int64_t, Known> recipes;   // each recipe is read once, however many rows use it
        std::vector<FolderRow> rows;
        while (s.step())
        {
            FolderRow row;
            row.itemId = s.int64 (0);
            row.edited = ! s.isNull (2);
            row.sourceSampleId = s.int64 (9);
            row.sourceName = s.text (10);
            row.ref = row.edited ? virt::ItemRef { virt::ItemRef::Kind::virtualSample, s.int64 (2) } : virt::ItemRef { virt::ItemRef::Kind::sample, row.sourceSampleId };
            row.name = ! s.isNull (1) ? s.text (1) : row.edited ? s.text (3) : pathToUtf8 (utf8ToPath (row.sourceName).stem());
            const auto status = s.text (11);
            row.availability = status == "missing" ? FolderRow::Availability::missing
                             : status == "offline" || s.text (13) == "offline" ? FolderRow::Availability::offline
                                                                                : FolderRow::Availability::available;
            const auto sourceBpm = s.isNull (14) || ! (s.real (14) > 0) ? std::optional<double>() : std::optional<double> (s.real (14));
            const auto sourceRoot = s.isNull (15) ? std::optional<int>() : std::optional<int> ((int) std::lround (s.real (15)));
            const int length = row.edited ? 5 : 12;
            if (! s.isNull (length)) row.seconds = (double) s.int64 (length) / 1000.0;
            row.places = s.int32 (16);
            if (! row.edited)
            {
                row.bpm = sourceBpm;
                row.rootMidi = sourceRoot;
                rows.push_back (std::move (row));
                continue;
            }
            auto [it, isNew] = recipes.try_emplace (s.int64 (4));
            if (isNew)
            {
                auto parsed = recipe::parse (s.text (8));
                if (! parsed.ok()) it->second.problem = "The stored recipe cannot be read.";
                else
                {
                    const auto& r = *parsed.recipe;
                    it->second.readable = true;
                    it->second.text = recipeSummary (r);
                    for (const auto& e : render::checkRenderable (r)) it->second.problem += (it->second.problem.empty() ? "" : "; ") + e.message;
                    it->second.carriesTempo = r.time.mode == recipe::TimeMode::none && r.pitch.mode == recipe::PitchMode::repitch;
                    it->second.speed = render::pitchRatio (r);
                    it->second.transpose = r.pitch.transposeSemitones;
                }
            }
            const auto& known = it->second;
            row.recipeText = known.text;
            row.problem = known.problem;
            if (! s.isNull (7)) { row.bpm = s.real (7); row.bpmDerived = true; }                       // the recipe names a tempo
            else if (sourceBpm && known.carriesTempo) { row.bpm = *sourceBpm * known.speed; row.bpmDerived = known.speed != 1.0; }
            if (! s.isNull (6)) { row.rootMidi = s.int32 (6); row.rootDerived = true; }                // the recipe names a root
            else if (sourceRoot && known.readable) { row.rootMidi = *sourceRoot + (int) known.transpose; row.rootDerived = known.transpose != 0; }
            if (row.rootMidi && (*row.rootMidi < 0 || *row.rootMidi > 127)) { row.rootMidi.reset(); row.rootDerived = false; }
            rows.push_back (std::move (row));
        }
        return rows;
    }
    catch (const std::exception& e) { return fail (errc::database, e.what()); }
}

} // namespace sv::editor
