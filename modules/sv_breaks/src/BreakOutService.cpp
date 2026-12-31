#include "sv/breaks/BreakOutService.h"
#include "sv/db/Database.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/virtual/Slices.h"
#include <algorithm>

namespace sv::breaks {

std::string breakSliceName (const std::string& breakName, std::int64_t index)
{
    static const auto rules = [] { auto r = exp::settingsForProfile ("generic-folder", {}); return r ? r->rules : exp::ExportSettings {}.rules; }();
    const auto whole = virt::defaultSliceName (breakName, index);
    const std::string wav = ".wav";
    if (exp::componentFits (whole + wav, rules)) return whole;
    const auto cut = exp::fitComponent (breakName, virt::defaultSliceName ("", index), wav, rules);
    return cut.substr (0, cut.size() - wav.size());
}

bool isPlainCut (const recipe::Recipe& r)
{
    auto plain = recipe::makeNeutral ({ r.source.sampleUuid, r.source.audioHash, r.source.sampleRate, r.source.channels, r.source.frames }, r.engine.renderVersion);
    plain.region.startFrame = r.region.startFrame;
    plain.region.endFrame = r.region.endFrame;
    return recipe::canonicalJson (plain) == recipe::canonicalJson (r);
}

Result<BreakOutSound> breakOutSound (db::Database& db, std::int64_t sampleId, const std::vector<recipe::Recipe>& slices)
{
    auto settings = exp::settingsForProfile ("generic-folder", {});
    if (! settings) return settings.error();
    const exp::DatabaseCatalogue catalogue (db);
    auto original = catalogue.describe ({ contracts::ItemRef::Kind::sample, sampleId });
    if (! original) return original.error();
    // The policy for an original that only gets a new header: whole samples of up to 24 bits stay what they are, so there is nothing to dither.
    exp::PlannedItem item;
    item.method = exp::PlannedItem::Method::render;
    item.info = *original;
    const auto f = exp::outputFormatFor (item, settings->audio);
    BreakOutSound out { (int) f.sampleRate, f.bitDepth, f.channels, f.isFloat, std::all_of (slices.begin(), slices.end(), isPlainCut), false };
    out.exact = out.plain && ! exp::reducesWordLength (item, f);
    return out;
}

Result<PreparedBreakOut> prepareBreakOut (const exp::ExportService& service, const BreakOutRequest& q)
{
    if (q.slices.empty()) return Error { errc::badBreakOut, "The break has no slices." };
    const auto& first = q.slices.front();
    BreakOutSpec spec;
    spec.name = q.folderName;
    spec.baseNote = q.baseNote;
    spec.tempo = q.tempo;
    spec.region = { first.region.startFrame, q.slices.back().region.endFrame, first.source.frames, (int) first.source.sampleRate };
    if (auto ok = checkRegion (spec.region); ! ok) return ok.error();
    // Normalising is for a whole sound: slice by slice every quiet hit would become as loud as the loudest
    if (std::any_of (q.slices.begin(), q.slices.end(), [] (const auto& r) { return r.level.normalise.mode != recipe::NormaliseMode::none; }))
        return Error { errc::sliceNotAsSource, "The break is normalised. Each slice would be made as loud as the others. Switch Normalise off first." };
    if (q.tempo.origin == TempoOrigin::source)
    {
        const auto own = tempoFromBars (spec.region, q.tempo.bars);
        if (! own) return own.error();
        if (! (own->bpm == q.tempo.bpm)) return Error { errc::badTempo, "The selected part has changed since its tempo was worked out." };
    }
    auto settings = exp::settingsForProfile ("generic-folder", {});
    if (! settings) return settings.error();
    if (const auto name = exp::checkPackName (q.folderName, settings->rules, exp::TargetKind::folder); ! name.ok()) return Error { exp::errc::invalidArgument, name.problem };

    std::map<std::int64_t, exp::UnsavedItem> items;
    for (std::size_t i = 0; i < q.slices.size(); ++i)
    {
        const contracts::ItemRef ref { contracts::ItemRef::Kind::virtualSample, -1 - (std::int64_t) i };
        items[ref.id] = { q.sampleId, breakSliceName (q.breakName, (std::int64_t) i), std::make_shared<const recipe::Recipe> (q.slices[i]) };
        spec.slices.push_back ({ ref, SourceFrame { q.slices[i].region.startFrame } });
    }
    PreparedBreakOut out;
    try
    {
        auto db = db::Database::open (service.config().database, db::Database::Mode::readOnly);
        exp::DatabaseCatalogue catalogue (*db);
        catalogue.setUnsaved (items);
        const auto sound = breakOutSound (*db, q.sampleId, q.slices);
        if (! sound) return sound.error();
        out.exact = sound->exact;
        if (out.exact) settings->audio.ditherMode = "none";
        spec.settings = *settings;
        auto plan = planBreakOut (spec, catalogue, [&] (const exp::ItemInfo& i) -> const recipe::Recipe*
        {
            const auto it = items.find (i.ref.id);
            return it == items.end() ? nullptr : it->second.recipe.get();
        });
        if (! plan) return plan.error();
        out.plan = std::move (*plan);
    }
    catch (const std::exception& e) { return Error { exp::errc::ioError, std::string ("library database: ") + e.what() }; }

    exp::ExportScope scope;
    scope.kind = exp::ExportScope::Kind::kit;
    scope.kit = out.plan.kit;
    scope.unsaved = std::move (items);
    scope.neverReplace = true;
    exp::ExtraFile midi;
    midi.relativePath = out.plan.midiPath;
    midi.content = out.plan.midi;
    midi.kind = midiFileKind;
    midi.zones = out.plan.notes.size();
    midi.notes = out.plan.mapping;
    scope.alongside.push_back (std::move (midi));
    exp::ExportOptions options;
    options.settings = out.plan.kitPlan.plan.settings;
    options.packName = q.folderName;
    options.destination = q.destination;
    auto prepared = service.prepare (scope, options);
    if (! prepared) return prepared.error();
    // The service plans again from the library: it must have come to the same files.
    bool same = prepared->kit && prepared->kit->uses == out.plan.kitPlan.uses && prepared->plan.items.size() == out.plan.kitPlan.plan.items.size();
    for (std::size_t i = 0; same && i < prepared->plan.items.size(); ++i)
        same = prepared->plan.items[i].relativePath == out.plan.kitPlan.plan.items[i].relativePath;
    if (! same) return Error { exp::errc::invalidPlan, "The library changed while Break Out was planned. Try again." };
    out.prepared = std::move (*prepared);
    return out;
}

Result<exp::ExportOutcome> runBreakOut (exp::ExportService& service, const PreparedBreakOut& p, const contracts::CancelToken& cancel, exp::ExportProgress& progress)
{
    return service.run (p.prepared, cancel, progress);
}

} // namespace sv::breaks
