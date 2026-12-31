#pragma once
// One sample open in the editor inside the app (E-6, D-36 to D-42; doc 10 §2 "Save", "Reopen in
// editor"): the original it is made from, its virtual sample in the library database (or none yet),
// the editing controller, the saved versions, and audition clips for the audio engine. No GUI code;
// the app's window (app/gui/EditorHost) shows it through EditorBinding.
//
// Threads: decode() reads and decodes the whole source and runs on a worker, which also makes what
// would otherwise cost a pass over the whole source on the message thread: its PCM hash (the recipe's
// source identity) and its waveform levels (waveform/2, SV-R32, for drawing long sources). Everything
// else runs on the message thread, on the interface's database connection. Audition clips are made on a worker
// from copies (processedClip() takes the recipe by value; the PCM is immutable and shared), then handed
// to the real-time engine, which only reads them (rule 3).
//
// The source file is only read (rule 1): through C1 (sv::audio::PcmReader), never written.
#include "sv/editor/EditorController.h"
#include "sv/editor/Opening.h"
#include "sv/editor/RecipeStore.h"
#include "sv/engine/Audition.h"
#include "sv/recipe/Recipe.h"
#include "sv/render/PeakReport.h"
#include "sv/virtual/Slices.h"
#include "sv/waveform/Levels.h"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::editor {

/** D-63 (stream W): the file as it was read to open it: its audio's hash, its size and its date. */
struct OpenedFile
{
    std::string pcmHash;
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type modified {};
};

/** A source as the decode worker leaves it: the PCM, its PCM hash (render::pcmHash) and its waveform
    levels, each made once, off the message thread. */
struct DecodedSource
{
    std::shared_ptr<const render::SourcePcm> pcm;
    std::string pcmHash;
    std::shared_ptr<const waveform::Levels> levels;
    OpenedFile file;                     // D-63 (stream W); decode() only
};

/** The original a document is made from, read from the database (message thread). */
struct SourceInfo
{
    std::int64_t sampleId = 0;
    std::filesystem::path file;          // the path to open it by (the app's SV-R44 resolution)
    std::string sampleUuid, fileName;    // sample_files.uuid, filename
    std::optional<double> bpm;           // the library's tempo (sample_attributes 'bpm', known), for the beat grid
    std::string bpmSource;               // its source: filename, dsp, user_confirmed, ...
    std::string knownPcmHash;            // the hash of its audio when the library measured it (sample_files.audio_hash), or empty
};

class EditorDocument
{
public:
    /** The original's uuid and file name from the database; `file` is where to read it. */
    static Result<SourceInfo> sourceInfo (db::Database&, std::int64_t sampleId, std::filesystem::path file);
    /** Decodes the whole source through C1 and prepares it (worker thread). Errors: the reader's
        (missing, unreadable, unsupported) and source_too_long. */
    static Result<DecodedSource> decode (const SourceInfo&);
    /** D-63 (stream W): the source read again, only to compare it: the hash of its audio (worker thread). */
    static Result<std::string> audioHash (const SourceInfo&);
    /** The PCM hash and the waveform levels of a decoded source: two passes over it (worker thread). */
    static DecodedSource prepare (std::shared_ptr<const render::SourcePcm>);

    /** Opens a virtual sample of the source: `virtualId`, else what `rule` says (Opening.h): as today the newest one made from it,
        else a new one (a neutral recipe, saved at the first Save). Message thread: no pass over the audio here (the hash
        is the decoded source's). */
    static Result<std::unique_ptr<EditorDocument>> open (db::Database&, SourceInfo, DecodedSource,
                                                         std::optional<std::int64_t> virtualId = std::nullopt, OpenRule rule = openRuleInForce,
                                                         bool schema11 = recipe::writeSchema11);     // schema11: as RecipeStore's; the app never passes it

    EditorController& controller() { return *ctl; }
    const SourceInfo& source() const { return src; }
    /** The audio read when this was opened against what is known of it: what the edit was made from, else what the library measured.
        notKnown: there is nothing to compare with (a file not measured yet, a new edit). */
    enum class SourceCheck { same, differs, notKnown };
    SourceCheck sourceCheck() const { return checked; }
    const OpenedFile& opened() const { return openedFile; }      // D-63 (stream W)
    /** The virtual sample, once saved. */
    const std::optional<VirtualSampleRecord>& virtualSample() const { return current; }
    /** Its saved versions, newest first (empty before the first Save). */
    const std::vector<RecipeVersion>& versions() const { return saved; }
    /** The name shown: the virtual sample's, else the source file's name without its extension. */
    std::string name() const;
    /** "(virtual sample, version 3)", or "(new virtual sample, not saved)". */
    std::string titleDetail() const;
    /** The name and the versions as the library has them now; as they were when it cannot be read or the sample is gone. The edit stays. */
    void readAgain();
    /** True when the recipe differs from the last saved (or opened) one. */
    bool modified() const { return ctl->session().isModified(); }

    /** Saves the current recipe: a new virtual sample the first time, else a new version. */
    Result<RecipeVersion> save (const std::string& note = {});
    /** "Save as new variation": a new virtual sample with the current recipe, made from this one
        (variation_of_id), which becomes the document's virtual sample. */
    Result<VirtualSampleRecord> saveAsVariation (const std::string& name);
    /** "Save As" (SV-BETA-012): a new virtual sample of the same source with the current recipe, standing on its own
        (no variation_of_id), which becomes the document's. The one it was opened from keeps its last saved state. */
    Result<VirtualSampleRecord> saveAs (const std::string& name);
    /** What Save stores beside the recipe: new versions of slices whose markers moved, and the whole marker set. */
    struct WithSlices
    {
        std::vector<virt::SliceVersion> versions;
        std::string note;                                             // of those versions
        std::optional<std::vector<virt::SliceMarker>> markers;        // nothing: the markers are not saved
    };
    /** Save: the recipe when it changed, the slices' versions and the markers in ONE transaction and as one organisation step (ADR-0041,
        Review 10). A refusal of any part, or of the commit, changes no row, and this document stays as unsaved as it was.
        Undo takes the slices' part back, as before; the recipe's version stays in the versions list. */
    Result<void> save (virt::Organiser& organiser, const virt::WriteGuard& guard, virt::SliceRecipeStore& slices, const WithSlices& with);
    /** "Save As" or "Save as new variation" with its markers, in the same way: a sample without its markers is never left behind. */
    Result<VirtualSampleRecord> saveNewWithMarkers (virt::Organiser& organiser, const virt::WriteGuard& guard, const std::string& name, bool variation,
                                                    const std::vector<virt::SliceMarker>& markers);
    /** Why this edit cannot be saved over the sample it was opened from, only as a new sample (ADR-0041): it uses recipe 1.1 and a slice
        marker points to that sample. Nothing when it can. */
    std::optional<std::string> onlyAsNewSample() const;
    /** Opens saved version `index` (into versions()) in the session as one undo step. */
    Result<void> openVersion (std::size_t index);

    /** The processed sample as an audition clip at deviceRate: renders `recipe` (a copy of the current
        one) on the calling thread, a worker. clipId identifies the clip in the engine. */
    static Result<engine::ClipPtr> processedClip (std::shared_ptr<const render::SourcePcm> pcm, recipe::Recipe recipe,
                                                  double deviceRate, std::int64_t clipId, render::CancelCheck cancelled = {},
                                                  render::PeakReport* peak = nullptr);   // peak: how loud this render is
    /** The original as decoded (B · Original), as an audition clip at deviceRate (worker thread). */
    static engine::ClipPtr originalClip (const render::SourcePcm& pcm, double deviceRate, std::int64_t clipId);
    /** A part of the source with nothing applied (D-74, the Break view's Play original): only `r`'s region is used. Its level is that part's, and says "original". */
    static Result<engine::ClipPtr> originalPartClip (std::shared_ptr<const render::SourcePcm> pcm, const recipe::Recipe& r, double deviceRate, std::int64_t clipId,
                                                     render::CancelCheck cancelled = {});
    /** Its name as a sound (LoudGuard). */
    static std::string originalPartName (const recipe::Recipe& r);
    std::shared_ptr<const render::SourcePcm> pcm() const { return ctl->pcm(); }
    /** The source's waveform levels (made by prepare()); null when the document was opened without. */
    std::shared_ptr<const waveform::Levels> levels() const { return waveLevels; }

private:
    EditorDocument (db::Database& d, SourceInfo s, bool schema11) : database (d), store (d, schema11), src (std::move (s)) {}
    Result<void> reloadVersions();
    Result<void> sourceStillThere();     // the source's id still belongs to its uuid (SV-ENG-005)
    std::string labelFor (const WithSlices&) const;
    Result<VirtualSampleRecord> saveNew (const std::string& name, std::optional<std::int64_t> variationOf);
    db::Database& database;
    RecipeStore store;   // on the interface's database connection
    SourceInfo src;
    std::unique_ptr<EditorController> ctl;
    SourceCheck checked = SourceCheck::notKnown;
    OpenedFile openedFile;
    std::optional<VirtualSampleRecord> current;
    std::vector<RecipeVersion> saved;
    std::shared_ptr<const waveform::Levels> waveLevels;
};

/** ADR-0038: the two recipes give the same sound at the same place, so one may replace the other while it plays with an
    equal-gain cross-fade (AuditionEngine::exchange). Only what changes a sound where it stands may differ: gain, fades, and
    the width, equaliser and vintage stages. Another source, crop, pitch, time, direction or loop, or any other kind of stage, is
    another signal. */
bool sameSoundSamePlace (const recipe::Recipe& a, recipe::Recipe b);
/** ADR-0042: as sameSoundSamePlace, but the crop may differ: where both have it, the sound is the same signal, at another frame of the clip. */
bool sameSoundOtherCrop (const recipe::Recipe& a, recipe::Recipe b);
/** ADR-0042: which frame of the source each frame of a render of `recipe` is. `source` names the decoded source (EditorDocument::pcm()). */
engine::Timeline timelineOf (const recipe::Recipe& recipe, const void* source, std::int64_t renderedFrames);

} // namespace sv::editor
