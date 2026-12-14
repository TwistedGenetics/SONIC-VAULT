#pragma once
// One sample open in the editor inside the app (E-6, D-36 to D-42; doc 10 §2 "Save", "Reopen in
// editor"): the original it is made from, its virtual sample in the library database (or none yet),
// the editing controller, the saved versions, and audition clips for the audio engine. No GUI code;
// the app's window (app/gui/EditorHost) shows it through EditorBinding.
//
// Threads: decode() reads and decodes the whole source and runs on a worker; everything else runs on
// the message thread, on the interface's database connection. Audition clips are made on a worker
// from copies (processedClip() takes the recipe by value; the PCM is immutable and shared), then handed
// to the real-time engine, which only reads them (rule 3).
//
// The source file is only read (rule 1): through C1 (sv::audio::PcmReader), never written.
#include "sv/editor/EditorController.h"
#include "sv/editor/RecipeStore.h"
#include "sv/engine/Audition.h"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::editor {

/** The original a document is made from, read from the database (message thread). */
struct SourceInfo
{
    std::int64_t sampleId = 0;
    std::filesystem::path file;          // the path to open it by (the app's SV-R44 resolution)
    std::string sampleUuid, fileName;    // sample_files.uuid, filename
};

class EditorDocument
{
public:
    /** The original's uuid and file name from the database; `file` is where to read it. */
    static Result<SourceInfo> sourceInfo (db::Database&, std::int64_t sampleId, std::filesystem::path file);
    /** Decodes the whole source through C1 (worker thread). Errors: the reader's (missing, unreadable,
        unsupported) and source_too_long. */
    static Result<std::shared_ptr<const render::SourcePcm>> decode (const SourceInfo&);

    /** Opens a virtual sample of the source: `virtualId`, else the newest one made from it, else a new one
        (a neutral recipe, saved at the first Save). Message thread. */
    static Result<std::unique_ptr<EditorDocument>> open (db::Database&, SourceInfo, std::shared_ptr<const render::SourcePcm>,
                                                         std::optional<std::int64_t> virtualId = std::nullopt);

    EditorController& controller() { return *ctl; }
    const SourceInfo& source() const { return src; }
    /** The virtual sample, once saved. */
    const std::optional<VirtualSampleRecord>& virtualSample() const { return current; }
    /** Its saved versions, newest first (empty before the first Save). */
    const std::vector<RecipeVersion>& versions() const { return saved; }
    /** The name shown: the virtual sample's, else the source file's name without its extension. */
    std::string name() const;
    /** "(virtual sample, version 3)", or "(new virtual sample, not saved)". */
    std::string titleDetail() const;
    /** True when the recipe differs from the last saved (or opened) one. */
    bool modified() const { return ctl->session().isModified(); }

    /** Saves the current recipe: a new virtual sample the first time, else a new version. */
    Result<RecipeVersion> save (const std::string& note = {});
    /** "Save as new variation": a new virtual sample with the current recipe, made from this one
        (variation_of_id), which becomes the document's virtual sample. */
    Result<VirtualSampleRecord> saveAsVariation (const std::string& name);
    /** Opens saved version `index` (into versions()) in the session as one undo step. */
    Result<void> openVersion (std::size_t index);

    /** The processed sample as an audition clip at deviceRate: renders `recipe` (a copy of the current
        one) on the calling thread, a worker. clipId identifies the clip in the engine. */
    static Result<engine::ClipPtr> processedClip (std::shared_ptr<const render::SourcePcm> pcm, recipe::Recipe recipe,
                                                  double deviceRate, std::int64_t clipId, render::CancelCheck cancelled = {});
    /** The original as decoded (B · Original), as an audition clip at deviceRate (worker thread). */
    static engine::ClipPtr originalClip (const render::SourcePcm& pcm, double deviceRate, std::int64_t clipId);
    std::shared_ptr<const render::SourcePcm> pcm() const { return ctl->pcm(); }

private:
    EditorDocument (db::Database& d, SourceInfo s) : store (d), src (std::move (s)) {}
    Result<void> reloadVersions();
    RecipeStore store;   // on the interface's database connection
    SourceInfo src;
    std::unique_ptr<EditorController> ctl;
    std::optional<VirtualSampleRecord> current;
    std::vector<RecipeVersion> saved;
};

} // namespace sv::editor
