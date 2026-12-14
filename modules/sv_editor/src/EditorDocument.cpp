#include "sv/editor/EditorDocument.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/editor/Audition.h"
#include "sv/recipe/RecipeIO.h"
#include <exception>
#include <stdexcept>

namespace sv::editor {

Result<SourceInfo> EditorDocument::sourceInfo (db::Database& database, std::int64_t sampleId, std::filesystem::path file)
{
    try
    {
        auto s = database.prepare ("SELECT uuid, filename FROM sample_files WHERE id = ?");
        s.bind (1, sampleId);
        if (! s.step()) return Error { "not_found", "no sample " + std::to_string (sampleId) };
        return SourceInfo { sampleId, std::move (file), s.text (0), s.text (1) };
    }
    catch (const std::exception& e) { return Error { "database_error", e.what() }; }
}

Result<std::shared_ptr<const render::SourcePcm>> EditorDocument::decode (const SourceInfo& info)
{
    auto reader = audio::PcmReader::open (info.file);
    if (! reader) return reader.error();
    auto pcm = render::readAll (**reader);
    if (! pcm) return pcm.error();
    return std::shared_ptr<const render::SourcePcm> (std::make_shared<render::SourcePcm> (*std::move (pcm)));
}

Result<std::unique_ptr<EditorDocument>> EditorDocument::open (db::Database& database, SourceInfo info, std::shared_ptr<const render::SourcePcm> pcm,
                                                              std::optional<std::int64_t> virtualId)
{
    if (! pcm) return Error { "source_unreadable", "the source is not decoded" };
    std::unique_ptr<EditorDocument> doc (new EditorDocument (database, std::move (info)));
    if (! virtualId)
    {
        auto existing = doc->store.virtualSamplesOf (doc->src.sampleId);
        if (! existing) return existing.error();
        if (! existing->empty()) virtualId = existing->front().id;
    }
    recipe::Recipe r;
    if (virtualId)
    {
        auto v = doc->store.virtualSample (*virtualId);
        if (! v) return v.error();
        if (v->sourceSampleId != doc->src.sampleId) return Error { "invalid_argument", "virtual sample " + std::to_string (*virtualId) + " is not made from this sample" };
        auto stored = doc->store.recipe (v->recipeId);
        if (! stored) return stored.error();
        r = *std::move (stored);
        doc->current = *v;
    }
    else
        r = recipe::makeNeutral ({ doc->src.sampleUuid, render::pcmHash (*pcm), pcm->sampleRate, (std::int64_t) pcm->channels.size(), pcm->frames() });
    try
    {
        doc->ctl = std::make_unique<EditorController> (std::move (r), pcm);
    }
    catch (const std::invalid_argument&)
    {
        return Error { "source_changed", "the file " + doc->src.fileName + " is not the audio the virtual sample was made from "
                                         "(rate, channels or length differ); relink or accept the changed source first" };
    }
    if (auto ok = doc->reloadVersions(); ! ok) return ok.error();
    doc->ctl->setOpenedLabel (doc->current ? "Opened version " + std::to_string (doc->saved.empty() ? 1 : doc->saved.front().seq)
                                           : std::string ("New virtual sample"));
    return doc;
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

Result<RecipeVersion> EditorDocument::save (const std::string& note)
{
    const auto& r = ctl->recipe();
    if (! current)
    {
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
    if (variationName.empty()) return Error { "invalid_argument", "a variation needs a name" };
    std::optional<std::int64_t> from;
    if (current) from = current->id;
    auto created = store.create (src.sampleId, variationName, ctl->recipe(), from);
    if (! created) return created.error();
    current = *created;
    if (auto ok = reloadVersions(); ! ok) return ok.error();
    ctl->session().markSaved();
    return *current;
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
                                                       std::int64_t clipId, render::CancelCheck cancelled)
{
    if (! pcm) return Error { "source_unreadable", "the source is not decoded" };
    auto audio = render::renderAudio (*pcm, r, {}, cancelled);
    if (! audio) return audio.error();
    return makeAuditionClip (*audio, deviceRate, clipId);
}

engine::ClipPtr EditorDocument::originalClip (const render::SourcePcm& pcm, double deviceRate, std::int64_t clipId)
{
    render::RenderedAudio a;
    a.sampleRate = pcm.sampleRate;
    for (const auto& c : pcm.channels) a.channels.emplace_back (c.begin(), c.end());
    return makeAuditionClip (a, deviceRate, clipId);
}

} // namespace sv::editor
