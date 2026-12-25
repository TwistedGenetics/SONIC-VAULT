#include "EditorAudioExport.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Util.h"
#include "sv/export/ExportFs.h"
#include "sv/export/Exporter.h"
#include "sv/export/NameRules.h"
#include "sv/export/Planner.h"
#include "sv/export/Rendering.h"
#include "sv/render/Renderer.h"
#include <juce_core/juce_core.h>

namespace sv::gui {

namespace fs = std::filesystem;

namespace {

// the strictest of the file systems a user may export to, so that a name works wherever the file goes next
exp::NameRules rules()
{
    auto r = exp::NameRules::forFs (exp::TargetFs::exfat);
    r.windowsReservedNames = true;
    r.stripTrailingDotsAndSpaces = true;
    return r;
}

Result<void> copyBytes (exp::ExportFs& efs, const fs::path& from, const fs::path& to)
{
    auto in = efs.openRead (from);
    if (! in) return in.error();
    auto out = efs.createFile (to);
    if (! out) return out.error();
    std::vector<char> buffer (1u << 18);
    for (;;)
    {
        auto n = (*in)->read (buffer.data(), buffer.size());
        if (! n) return n.error();
        if (*n == 0) break;
        if (auto w = (*out)->write (buffer.data(), *n); ! w) return w.error();
    }
    if (auto s = (*out)->sync(); ! s) return s.error();
    return (*out)->close();
}

Result<bool> sameBytes (exp::ExportFs& efs, const fs::path& a, const fs::path& b)
{
    auto x = efs.openRead (a), y = efs.openRead (b);
    if (! x) return x.error();
    if (! y) return y.error();
    auto fill = [] (exp::InputFile& f, std::vector<char>& buffer) -> Result<std::size_t>
    {
        std::size_t have = 0;
        while (have < buffer.size())
        {
            auto n = f.read (buffer.data() + have, buffer.size() - have);
            if (! n) return n.error();
            if (*n == 0) break;
            have += *n;
        }
        return have;
    };
    std::vector<char> p (1u << 18), q (1u << 18);
    for (;;)
    {
        auto n = fill (**x, p), m = fill (**y, q);
        if (! n) return n.error();
        if (! m) return m.error();
        if (*n != *m || ! std::equal (p.begin(), p.begin() + (std::ptrdiff_t) *n, q.begin())) return false;
        if (*n == 0) return true;
    }
}

} // namespace

std::string editorAudioFileName (const std::string& name)
{
    const auto r = rules();
    return exp::fitComponent (exp::sanitiseComponent (name, r).text, "", ".wav", r);
}

std::string freeEditorAudioName (const fs::path& folder, const std::string& name)
{
    std::error_code ec;
    if (! fs::exists (fs::symlink_status (folder / utf8ToPath (editorAudioFileName (name)), ec))) return name;
    for (int i = 2;; ++i)
    {
        const auto n = name + " " + std::to_string (i);
        if (! fs::exists (fs::symlink_status (folder / utf8ToPath (editorAudioFileName (n)), ec))) return n;
    }
}

Result<EditorAudioFile> writeEditorAudio (const EditorAudioRequest& rq, const fs::path& scratch, const std::atomic<bool>* cancelled)
{
    if (! rq.pcm) return Error { "source_unreadable", "the source is not decoded" };
    if (const auto why = render::checkRenderable (rq.recipe); ! why.empty()) return Error { why[0].code, render::inPlainWords (why[0], rq.recipe) };   // named, never left out
    auto efs = exp::makeRealExportFs();
    std::error_code ec;

    // ---- where it goes: links resolved, never inside a library
    auto folder = efs->resolve (rq.folder);
    if (! folder || ! efs->isDirectory (*folder)) return Error { "destination_missing", "the folder does not exist: " + pathToUtf8 (rq.folder) };
    auto guard = exp::NameRules::forFs (exp::TargetFs::apfs);
    guard.caseInsensitive = true;
    for (const auto& lib : rq.libraryRoots)
    {
        const auto root = efs->resolve (lib);
        if (exp::pathWithin (*folder, root ? *root : lib, guard))
            return Error { "destination_inside_library", "the folder is inside the library " + pathToUtf8 (lib) + ". Sonic Vault never writes into a library; choose another folder." };
    }
    const auto fileName = utf8ToPath (editorAudioFileName (rq.name));
    const auto target = *folder / fileName;
    const auto there = fs::symlink_status (target, ec);
    const bool exists = fs::exists (there);
    if (exists)
    {
        if (! rq.replace) return Error { "exists", pathToUtf8 (fileName) + " is there already" };
        if (fs::is_symlink (there) || ! fs::is_regular_file (there)) return Error { "not_replaceable", pathToUtf8 (fileName) + " is a link or not a plain file; choose another name" };
        std::error_code e2;
        const bool isSource = ! rq.sourceFile.empty() && fs::equivalent (target, rq.sourceFile, e2);
        if (isSource || fs::hard_link_count (target, e2) > 1)
            return Error { "not_replaceable", isSource ? "that is the original sample, which is never replaced" : pathToUtf8 (fileName) + " is another name of a file elsewhere; choose another name" };
    }

    // ---- the render, in a scratch folder of this job's own
    exp::PlannedItem item;
    item.method = exp::PlannedItem::Method::render;
    item.info.ref.kind = exp::ItemRef::Kind::virtualSample;
    item.info.sampleRate = rq.pcm->sampleRate;
    item.info.channels = (int) rq.pcm->channels.size();
    exp::AudioTarget audio;
    audio.mode = exp::AudioTarget::Mode::convert;
    audio.bitDepth = rq.format.bitDepth;
    audio.floatOutput = rq.format.isFloat;
    const auto format = exp::outputFormatFor (item, audio);
    const auto job = scratch / utf8ToPath (juce::Uuid().toDashedString().toStdString());
    fs::create_directories (job, ec);
    if (ec) return Error { "io_error", "no scratch folder for the render: " + ec.message() };
    struct Cleaner { fs::path dir; ~Cleaner() { std::error_code e; fs::remove_all (dir, e); } } cleaner { job };
    const render::MemoryPcmSource source (*rq.pcm);
    auto settings = exp::renderSettingsFor (format);
    settings.sampleRate = 0;   // as rendered
    settings.channels = 0;
    settings.sourceRoot = rq.sourceRoot;
    render::FileRenderer renderer (rq.libraryRoots);
    contracts::CancelToken token;
    auto made = renderer.render (source, rq.recipe, settings, job, token);
    if (! made) return made.error();
    if (made->metadataNotWritten) return Error { "verify_failed", "the render does not carry the loop points or root note its recipe asks for" };   // SV-ENG-001
    if (cancelled && cancelled->load()) return Error { "cancelled", "cancelled" };

    // ---- beside the target under a temporary name, flushed and read back; then its name, without replacing
    const auto id = juce::Uuid().toString().substring (0, 12).toStdString();
    const auto part = *folder / utf8ToPath (".sonic-vault-" + id + ".part"), aside = *folder / utf8ToPath (".sonic-vault-" + id + ".old");
    struct PartGuard { exp::ExportFs& f; fs::path p; ~PartGuard() { if (f.exists (p)) (void) f.removeFile (p); } } partGuard { *efs, part };
    if (auto c = copyBytes (*efs, made->file, part); ! c) return c.error();
    auto same = sameBytes (*efs, made->file, part);
    if (! same) return same.error();
    if (! *same) return Error { "verify_failed", "the file read back is not the one written; nothing was exported" };

    if (exists)
        if (auto moved = efs->renameNoReplace (target, aside); ! moved) return moved.error();
    if (auto placed = efs->renameNoReplace (part, target); ! placed)
    {
        if (exists) (void) efs->renameNoReplace (aside, target);   // the old file back as it was
        return placed.error();
    }
    EditorAudioFile out { target, made->frames, 0, 0, made->clippedSamples, format.dither };
    auto undo = [&]
    {
        (void) efs->removeFile (target);
        if (exists) (void) efs->renameNoReplace (aside, target);
    };
    auto reader = audio::PcmReader::open (target);
    if (! reader) { undo(); return Error { "verify_failed", "the exported file does not open: " + reader.error().message }; }
    const auto& info = (*reader)->info();
    out.sampleRate = info.sampleRate;
    out.channels = info.channels;
    if (info.frames != made->frames || info.channels <= 0) { undo(); return Error { "verify_failed", "the exported file has another length than the render" }; }
    std::string unreadable;
    const auto stated = audio::openFile (target, &unreadable);   // the format asked for, as the file itself states it
    if (! stated || stated->info().bitDepth != rq.format.bitDepth || stated->info().isFloat != rq.format.isFloat)
    {
        undo();
        return Error { "verify_failed", "the exported file is not in the format asked for" };
    }
    if (exists) (void) efs->removeFile (aside);
    (void) efs->syncDirectory (*folder);
    return out;
}

} // namespace sv::gui
