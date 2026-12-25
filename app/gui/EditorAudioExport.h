#pragma once
// SV-BETA-012 and 016 (D-57, D-58): the sample editor's current edits as a new audio file, saved or not. One path for
// Export Audio and for dragging the processed sample out:
//   - rendered by sv_render's FileRenderer (the renderer and the WAV writer pack export uses), in the word length and
//     with the dither sv_export's policy gives a virtual sample (outputFormatFor);
//   - written beside its destination under a temporary name through sv_export's ExportFs, flushed, read back
//     (byte for byte against the render, then opened by the app's own reader), and only then given its name by a
//     rename that never replaces;
//   - never into a registered library, never onto a link, never onto the source file under any name of it.
// Worker threads only: it renders and touches the disk.
#include "sv/core/Result.h"
#include "sv/recipe/Recipe.h"
#include "sv/render/Render.h"
#include <atomic>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::gui {

struct EditorAudioFormat
{
    int bitDepth = 24;
    bool isFloat = false;
    std::string text() const { return isFloat ? "32-bit float WAV" : std::to_string (bitDepth) + "-bit WAV"; }
};

struct EditorAudioRequest
{
    std::shared_ptr<const render::SourcePcm> pcm;
    recipe::Recipe recipe;
    std::string name;                                  // without extension; cleaned by the export name rules
    std::filesystem::path folder;                      // an existing folder
    EditorAudioFormat format;
    std::vector<std::filesystem::path> libraryRoots;   // refused as destinations (rule 1)
    std::filesystem::path sourceFile;                  // never a target
    bool replace = false;                              // the user confirmed replacing the file of that name
    /** The source's established root note (library::establishedRootNote), for a recipe that holds none (D-59, ADR-0037). */
    std::optional<int> sourceRoot {};
};

struct EditorAudioFile
{
    std::filesystem::path file;
    std::int64_t frames = 0;
    int sampleRate = 0, channels = 0;
    std::int64_t clippedSamples = 0;
    std::string dither;                                // what was applied: "tpdf" or "none"
};

/** The file name `name` becomes ("<cleaned>.wav"). */
std::string editorAudioFileName (const std::string& name);
/** A name not taken in `folder`: name, "name 2", "name 3", ... (without extension). */
std::string freeEditorAudioName (const std::filesystem::path& folder, const std::string& name);
/** Errors: the renderer's (a refused stage is named), destination_missing, destination_inside_library, exists (a file of
    that name is there and `replace` is false), not_replaceable (the source, a link, or not a plain file), verify_failed,
    and the file system's. On an error nothing is left at the destination. */
Result<EditorAudioFile> writeEditorAudio (const EditorAudioRequest&, const std::filesystem::path& scratch, const std::atomic<bool>* cancelled = nullptr);

} // namespace sv::gui
