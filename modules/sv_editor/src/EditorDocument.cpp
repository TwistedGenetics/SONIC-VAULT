#include "sv/editor/EditorDocument.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/editor/Audition.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/SliceStage.h"
#include "sv/virtual/Organiser.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <stdexcept>

namespace sv::editor {

Result<SourceInfo> EditorDocument::sourceInfo (db::Database& database, std::int64_t sampleId, std::filesystem::path file)
{
    try
    {
        auto s = database.prepare ("SELECT uuid, filename, lower(hex(audio_hash)) FROM sample_files WHERE id = ?");
        s.bind (1, sampleId);
        if (! s.step()) return Error { "not_found", "no sample " + std::to_string (sampleId) };
        SourceInfo info { sampleId, std::move (file), s.text (0), s.text (1), std::nullopt, {}, {} };
        if (! s.isNull (2) && s.text (2).size() == 32) info.knownPcmHash = "xxh3-128:" + s.text (2);   // as the recipe writes the same hash
        // the library's tempo for the beat grid (D-40): the sample's known bpm attribute, with its source
        auto t = database.prepare ("SELECT value_num, source FROM sample_attributes WHERE sample_id = ? AND attr_key = 'bpm' AND value_state = 'known'");
        t.bind (1, sampleId);
        if (t.step() && ! t.isNull (0) && t.real (0) > 0)
        {
            info.bpm = t.real (0);
            info.bpmSource = t.text (1);
        }
        return info;
    }
    catch (const std::exception& e) { return Error { "database_error", e.what() }; }
}

Result<DecodedSource> EditorDocument::decode (const SourceInfo& info)
{
    // D-63 (stream W): size and date before the audio is read: a change on the way then shows as one
    OpenedFile file;
    std::error_code ec;
    file.bytes = std::filesystem::file_size (info.file, ec);
    file.modified = std::filesystem::last_write_time (info.file, ec);
    auto reader = audio::PcmReader::open (info.file);
    if (! reader) return reader.error();
    auto pcm = render::readAll (**reader);
    if (! pcm) return pcm.error();
    auto d = prepare (std::make_shared<render::SourcePcm> (*std::move (pcm)));
    file.pcmHash = d.pcmHash;
    d.file = std::move (file);
    return d;
}

Result<std::string> EditorDocument::audioHash (const SourceInfo& info)
{
    auto reader = audio::PcmReader::open (info.file);
    if (! reader) return reader.error();
    auto pcm = render::readAll (**reader);
    if (! pcm) return pcm.error();
    return render::pcmHash (*pcm);
}

DecodedSource EditorDocument::prepare (std::shared_ptr<const render::SourcePcm> pcm)
{
    DecodedSource d;
    if (! pcm) return d;
    d.pcmHash = render::pcmHash (*pcm);
    // Phase 1's waveform levels (waveform/2), built in one pass with LevelBuilder from the PCM the editor
    // holds (the waveform service would decode the file again); interleaved in short chunks
    const int channels = (int) pcm->channels.size();
    waveform::LevelBuilder builder (channels, pcm->sampleRate);
    constexpr std::int64_t chunk = 4096;
    std::vector<float> frames ((std::size_t) (chunk * std::max (1, channels)));
    for (std::int64_t at = 0; at < pcm->frames(); at += chunk)
    {
        const auto n = std::min (chunk, pcm->frames() - at);
        for (std::int64_t i = 0; i < n; ++i)
            for (int c = 0; c < channels; ++c) frames[(std::size_t) (i * channels + c)] = pcm->channels[(std::size_t) c][(std::size_t) (at + i)];
        builder.add (frames.data(), n);
    }
    d.levels = std::make_shared<const waveform::Levels> (builder.finish());
    d.pcm = std::move (pcm);
    return d;
}

Result<std::unique_ptr<EditorDocument>> EditorDocument::open (db::Database& database, SourceInfo info, DecodedSource decoded,
                                                              std::optional<std::int64_t> virtualId, OpenRule rule, bool schema11)
{
    auto pcm = decoded.pcm;
    if (! pcm) return Error { "source_unreadable", "the source is not decoded" };
    if (decoded.pcmHash.empty()) return Error { "invalid_argument", "the decoded source has no PCM hash (EditorDocument::prepare)" };
    std::unique_ptr<EditorDocument> doc (new EditorDocument (database, std::move (info), schema11));
    doc->waveLevels = decoded.levels;
    doc->openedFile = decoded.file;
    if (! virtualId)
    {
        auto opening = chooseOpening (database, doc->src.sampleId, std::nullopt, rule);
        if (! opening) return opening.error();
        virtualId = opening->virtualId;
    }
    recipe::Recipe r;
    if (virtualId)
    {
        auto v = doc->store.virtualSample (*virtualId);
        if (! v) return v.error();
        if (v->sourceSampleId != doc->src.sampleId) return Error { "invalid_argument", "virtual sample " + std::to_string (*virtualId) + " is not made from this sample" };
        auto stored = doc->store.recipe (v->recipeId);
        if (! stored)        // Review 11: it fails closed, and the person is told what is still there
            return Error { stored.error().code, "This edit cannot be opened: " + stored.error().message + ". It is not changed. The original, " + doc->src.fileName + ", can be played and opened as before." };
        r = *std::move (stored);
        doc->current = *v;
    }
    else
        r = recipe::makeNeutral ({ doc->src.sampleUuid, decoded.pcmHash, pcm->sampleRate, (std::int64_t) pcm->channels.size(), pcm->frames() });
    if (const auto& known = virtualId ? r.source.audioHash : doc->src.knownPcmHash; ! known.empty())
        doc->checked = known == decoded.pcmHash ? SourceCheck::same : SourceCheck::differs;
    try
    {
        doc->ctl = std::make_unique<EditorController> (std::move (r), pcm, render::RenderOptions {}, decoded.pcmHash);
    }
    catch (const std::invalid_argument&)
    {
        return Error { "source_changed", "the file " + doc->src.fileName + " is not the audio the virtual sample was made from "
                                         "(rate, channels or length differ); relink or accept the changed source first" };
    }
    if (auto ok = doc->reloadVersions(); ! ok) return ok.error();
    if (doc->checked != SourceCheck::same) doc->ctl->setSourceNote (doc->checked == SourceCheck::notKnown ? "read-only" : "changed since it was measured");      // same: the controller's own words, "verified at opening"
    doc->ctl->setSourceTempo (doc->src.bpm);   // the beat grid's tempo when the recipe sets none
    doc->ctl->setOpenedLabel (doc->current ? "Opened version " + std::to_string (doc->saved.empty() ? 1 : doc->saved.front().seq)
                                           : std::string ("New virtual sample"));
    return doc;
}

Result<Opening> chooseOpening (db::Database& database, std::int64_t sourceSampleId, std::optional<std::int64_t> virtualId, OpenRule rule)
{
    auto of = RecipeStore (database).virtualSamplesOf (sourceSampleId);
    if (! of) return of.error();
    Opening o { virtualId, *std::move (of) };
    if (! o.virtualId && rule == OpenRule::newestVariation && ! o.variations.empty()) o.virtualId = o.variations.front().id;
    return o;
}

Result<void> EditorDocument::reloadVersions()
{
    saved.clear();
    if (! current) return {};
    auto v = store.versions (current->id);
    if (! v) return v.error();
    saved = *std::move (v);
    auto rec = store.virtualSample (current->id);
    if (! rec) return rec.error();
    current = *rec;
    return {};
}

void EditorDocument::readAgain()
{
    if (! current) return;
    auto rec = store.virtualSample (current->id);
    auto v = store.versions (current->id);
    if (! rec || ! v || rec->uuid != current->uuid) return;
    current = *std::move (rec);
    saved = *std::move (v);
}

std::string EditorDocument::name() const
{
    if (current) return current->name;
    return pathToUtf8 (utf8ToPath (src.fileName).stem());
}

std::string EditorDocument::titleDetail() const
{
    if (! current) return "(new virtual sample, not saved)";
    return "(virtual sample, version " + std::to_string (saved.empty() ? 1 : saved.front().seq) + ")";
}

// SV-ENG-005: an editor can stay open while its sample's library is removed; what it makes must never belong to another file.
Result<void> EditorDocument::sourceStillThere()
{
    try
    {
        auto st = database.prepare ("SELECT 1 FROM sample_files WHERE id = ?1 AND uuid = ?2");
        st.bind (1, src.sampleId).bind (2, src.sampleUuid);
        if (st.step()) return {};
    }
    catch (const std::exception& e) { return Error { "database", e.what() }; }
    return Error { "not_found", "\u201c" + src.fileName + "\u201d is no longer in the library, so an edit of it cannot be saved. Nothing was saved." };
}

Result<RecipeVersion> EditorDocument::save (const std::string& note)
{
    const auto& r = ctl->recipe();
    if (! current)
    {
        if (auto there = sourceStillThere(); ! there) return there.error();
        auto created = store.create (src.sampleId, name(), r, std::nullopt, note);
        if (! created) return created.error();
        current = *created;
    }
    else
    {
        auto v = store.save (current->id, r, note);
        if (! v) return v.error();
    }
    if (auto ok = reloadVersions(); ! ok) return ok.error();
    ctl->session().markSaved();
    return saved.front();
}

Result<VirtualSampleRecord> EditorDocument::saveAsVariation (const std::string& variationName)
{
    std::optional<std::int64_t> from;
    if (current) from = current->id;
    return saveNew (variationName, from);
}

Result<VirtualSampleRecord> EditorDocument::saveAs (const std::string& newName) { return saveNew (newName, std::nullopt); }

Result<VirtualSampleRecord> EditorDocument::saveNew (const std::string& newName, std::optional<std::int64_t> from)
{
    if (newName.empty()) return Error { "invalid_argument", "a virtual sample needs a name" };
    if (auto there = sourceStillThere(); ! there) return there.error();
    auto created = store.create (src.sampleId, newName, ctl->recipe(), from);
    if (! created) return created.error();
    current = *created;
    if (auto ok = reloadVersions(); ! ok) return ok.error();
    ctl->session().markSaved();
    return *current;
}

std::string EditorDocument::labelFor (const WithSlices& with) const
{
    return with.versions.empty() ? "Edit slice markers of \u201c" + name() + "\u201d" : virt::sliceVersionsLabel (database, current ? current->id : 0, with.versions);
}

// Nothing of this document changes before the outermost transaction is committed: a refusal, also one at the very end, leaves the edit as unsaved as it was.
Result<void> EditorDocument::save (virt::Organiser& organiser, const virt::WriteGuard& guard, virt::SliceRecipeStore& slices, const WithSlices& with)
{
    if (guard) if (auto why = guard()) return Error { virt::errc::notAllowed, *why };
    const auto& r = ctl->recipe();
    std::optional<VirtualSampleRecord> made;
    try
    {
        const auto done = organiser.batch (labelFor (with), [&]() -> Result<void>
        {
            if (! current)
            {
                if (auto there = sourceStillThere(); ! there) return there;
                auto created = store.create (src.sampleId, name(), r);
                if (! created) return created.error();
                made = *created;
            }
            else if (modified())
                if (auto v = store.save (current->id, r); ! v) return v.error();
            const auto id = made ? made->id : current->id;
            if (! with.versions.empty())
                if (auto ok = virt::saveSliceVersions (organiser, guard, slices, id, with.versions, with.note); ! ok) return ok;
            if (with.markers) return virt::saveSliceMarkers (organiser, guard, id, *with.markers);
            return {};
        });
        if (! done) return done;
    }
    catch (const std::exception& e) { return Error { "database_error", e.what() }; }
    if (made) current = made;
    ctl->session().markSaved();
    return reloadVersions();
}

Result<VirtualSampleRecord> EditorDocument::saveNewWithMarkers (virt::Organiser& organiser, const virt::WriteGuard& guard, const std::string& newName, bool variation,
                                                                const std::vector<virt::SliceMarker>& markers)
{
    if (guard) if (auto why = guard()) return Error { virt::errc::notAllowed, *why };
    if (newName.empty()) return Error { "invalid_argument", "a virtual sample needs a name" };
    std::optional<std::int64_t> from;
    if (variation && current) from = current->id;
    std::optional<VirtualSampleRecord> made;
    try
    {
        const auto done = organiser.batch ("Edit slice markers of \u201c" + newName + "\u201d", [&]() -> Result<void>
        {
            if (auto there = sourceStillThere(); ! there) return there;
            auto created = store.create (src.sampleId, newName, ctl->recipe(), from);
            if (! created) return created.error();
            made = *created;
            return virt::saveSliceMarkers (organiser, guard, made->id, markers);
        });
        if (! done) return done.error();
    }
    catch (const std::exception& e) { return Error { "database_error", e.what() }; }
    current = made;
    ctl->session().markSaved();
    if (auto ok = reloadVersions(); ! ok) return ok.error();
    return *current;
}

std::optional<std::string> EditorDocument::onlyAsNewSample() const
{
    if (! current || ! recipe::usesSchema11 (ctl->recipe())) return std::nullopt;
    try
    {
        auto st = database.prepare ("SELECT 1 FROM virtual_slices WHERE slice_virtual_id = ?1");
        st.bind (1, current->id);
        if (! st.step()) return std::nullopt;
    }
    catch (const std::exception&) {}         // not known: as if one did. A new sample is always right
    return std::string (db::sliceLinkRefused);
}

Result<void> EditorDocument::openVersion (std::size_t index)
{
    if (index >= saved.size()) return Error { "invalid_argument", "no such version" };
    auto r = store.recipe (saved[index].recipeId);
    if (! r) return r.error();
    const auto a = ctl->openRecipe (*std::move (r), "Open version " + std::to_string (saved[index].seq));
    if (a.kind == Applied::Kind::refused) return Error { "refused", a.errors.empty() ? std::string ("refused") : a.errors[0] };
    return {};
}

Result<engine::ClipPtr> EditorDocument::processedClip (std::shared_ptr<const render::SourcePcm> pcm, recipe::Recipe r, double deviceRate,
                                                       std::int64_t clipId, render::CancelCheck cancelled, render::PeakReport* peak)
{
    if (! pcm) return Error { "source_unreadable", "the source is not decoded" };
    auto audio = render::renderAudio (*pcm, r, {}, cancelled);
    if (! audio) return audio.error();
    if (peak != nullptr) *peak = render::peakReport (*audio);
    return makeAuditionClip (*audio, deviceRate, clipId, timelineOf (r, pcm.get(), audio->frames()), soundName (r));
}

static recipe::Recipe partOf (const recipe::Recipe& r)
{
    auto plain = recipe::makeNeutral ({ r.source.sampleUuid, r.source.audioHash, r.source.sampleRate, r.source.channels, r.source.frames });
    plain.region.startFrame = r.region.startFrame;
    plain.region.endFrame = r.region.endFrame;
    return plain;
}

std::string EditorDocument::originalPartName (const recipe::Recipe& r) { return "original part, " + soundName (partOf (r)); }

Result<engine::ClipPtr> EditorDocument::originalPartClip (std::shared_ptr<const render::SourcePcm> pcm, const recipe::Recipe& r, double deviceRate, std::int64_t clipId, render::CancelCheck cancelled)
{
    if (! pcm) return Error { "source_unreadable", "the source is not decoded" };
    const auto plain = partOf (r);
    auto audio = render::renderAudio (*pcm, plain, {}, cancelled);
    if (! audio) return audio.error();
    return makeAuditionClip (*audio, deviceRate, clipId, timelineOf (plain, pcm.get(), audio->frames()), originalPartName (r), true);
}

engine::Timeline timelineOf (const recipe::Recipe& r, const void* source, std::int64_t renderedFrames)
{
    if (r.time.mode != recipe::TimeMode::none && r.time.algorithm == recipe::TimeAlgorithm::slices)
    {   // slice by slice (Review 12): one speed for the whole sound would be wrong by up to a slot
        std::vector<engine::Timeline::Piece> pieces;
        for (const auto& p : render::slicePlaces (r)) pieces.push_back ({ (double) p.output, (double) p.slot, (double) p.source, (double) p.material });
        if (pieces.empty()) return {};                    // refused: no place is known, and none is claimed
        return { source, (double) r.region.startFrame, 1, std::make_shared<const std::vector<engine::Timeline::Piece>> (std::move (pieces)) };
    }
    const double n = (double) (r.region.endFrame - r.region.startFrame);
    // the exact ratio where the render's length is only that, rounded; with a time stage its own length says how far each frame goes
    const double step = r.time.mode == recipe::TimeMode::none || renderedFrames < 1 ? render::pitchRatio (r) : n / (double) renderedFrames;
    return r.region.reverse ? engine::Timeline { source, (double) r.region.endFrame - 1, -step } : engine::Timeline { source, (double) r.region.startFrame, step };
}

bool sameSoundSamePlace (const recipe::Recipe& a, recipe::Recipe b)
{
    const auto movesNothing = [] (const recipe::Recipe& r)
    {
        return std::all_of (r.effects.begin(), r.effects.end(), [] (const recipe::Effect& e)
        {
            return std::holds_alternative<recipe::StereoWidthParams> (e.params) || std::holds_alternative<recipe::EqParams> (e.params)
                || std::holds_alternative<recipe::VintageSamplerParams> (e.params);
        });
    };
    if (! movesNothing (a) || ! movesNothing (b)) return false;
    b.effects = a.effects;
    b.envelope = a.envelope;
    b.level = a.level;
    return a == b;
}

bool sameSoundOtherCrop (const recipe::Recipe& a, recipe::Recipe b)
{
    b.region.startFrame = a.region.startFrame;
    b.region.endFrame = a.region.endFrame;
    if (a.time.slicePoints && b.time.slicePoints) b.time.slicePoints = a.time.slicePoints;     // a crop leaves out slices; those that stay sound the same
    return sameSoundSamePlace (a, std::move (b));
}

engine::ClipPtr EditorDocument::originalClip (const render::SourcePcm& pcm, double deviceRate, std::int64_t clipId)
{
    render::RenderedAudio a;
    a.sampleRate = pcm.sampleRate;
    for (const auto& c : pcm.channels) a.channels.emplace_back (c.begin(), c.end());
    return makeAuditionClip (a, deviceRate, clipId, { &pcm, 0, 1 }, originalSoundName, true);
}

} // namespace sv::editor
