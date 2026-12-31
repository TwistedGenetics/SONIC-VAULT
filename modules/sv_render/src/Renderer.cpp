// Contract render/1.2: the file-output adapter and the in-memory C1 source. The only file-system code
// in sv_render; the core (Render.cpp, Encode.cpp) has none.
#include "sv/render/Renderer.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <limits>
#include <thread>

namespace sv::render {

namespace fs = std::filesystem;

MemoryPcmSource::MemoryPcmSource (SourcePcm pcm, std::string sourceFileUtf8) : pcm_ (std::move (pcm)), file_ (std::move (sourceFileUtf8))
{
    info_.channels = (int) pcm_.channels.size();
    info_.sampleRate = pcm_.sampleRate;
    info_.frames = pcm_.frames();
    info_.pcmHash = pcmHash (pcm_);
}

Result<std::int64_t> MemoryPcmSource::read (std::int64_t start, std::int64_t count, float* const* channels) const
{
    if (start < 0 || count < 0 || start > info_.frames) return Error { contracts::pcmErrorReadRange, "frames out of range" };
    const std::int64_t n = std::min (count, info_.frames - start);
    for (int c = 0; c < info_.channels; ++c)
        std::copy_n (pcm_.channels[(std::size_t) c].data() + start, n, channels[c]);
    return n;
}

namespace {
// Word length, dither and format (the part of the settings both render() and convert() resolve alike).
Result<ResolvedSettings> resolveWordAndFormat (const RenderSettings& s, ResolvedSettings r)
{
    auto refuse = [] (std::string m) { return Error { "unsupported_settings", std::move (m) }; };
    r.floatOutput = s.floatOutput;
    r.bitDepth = s.bitDepth;
    if (s.floatOutput ? s.bitDepth != 32 : (s.bitDepth != 16 && s.bitDepth != 24 && s.bitDepth != 32))
        return refuse ("bit depth " + std::to_string (s.bitDepth) + (s.floatOutput ? " float" : " integer") + " is not supported (16, 24, 32 integer; 32 float)");
    if (s.ditherMode != "none" && s.ditherMode != "tpdf")
        return refuse ("dither \"" + s.ditherMode + "\" is not in renderer " + std::string (rendererVersion) + " (\"none\" or \"tpdf\")");
    if (s.ditherMode == "tpdf" && s.floatOutput)
        return refuse ("dither applies to integer output only");
    r.ditherMode = s.ditherMode;
    r.format = toLower (s.format);
    if (r.format != "wav")
        return refuse ("format \"" + s.format + "\" is not in renderer " + std::string (rendererVersion) + " (only wav)");
    return r;
}
} // namespace

Result<ResolvedSettings> resolveSettings (const RenderSettings& s, int renderedRate, int renderedChannels)
{
    ResolvedSettings r;
    auto refuse = [] (std::string m) { return Error { "unsupported_settings", std::move (m) }; };
    if (s.sampleRate == 0) r.sampleRate = renderedRate;
    else if (s.sampleRate != (double) renderedRate)
        return refuse ("sample-rate conversion to " + std::to_string (s.sampleRate) + " Hz is not in renderer " + std::string (rendererVersion)
                       + " (the render is " + std::to_string (renderedRate) + " Hz)");
    else r.sampleRate = renderedRate;
    if (s.channels == 0 || s.channels == renderedChannels) r.channels = renderedChannels;
    else return refuse ("channel conversion to " + std::to_string (s.channels) + " channels is not in renderer " + std::string (rendererVersion));
    return resolveWordAndFormat (s, r);
}

Result<ResolvedSettings> resolveConversionSettings (const RenderSettings& s, int sourceRate, int sourceChannels, const RenderOptions& options)
{
    const double rate = s.sampleRate == 0 ? (double) sourceRate : s.sampleRate;
    const int channels = s.channels == 0 ? sourceChannels : s.channels;
    if (auto ok = checkConversion (sourceRate, sourceChannels, rate, channels, options); ! ok) return ok.error();
    ResolvedSettings r;
    r.sampleRate = (int) rate;
    r.channels = channels;
    r.metadata = s.metadata;   // loop in the source's frames: convert() maps it
    return resolveWordAndFormat (s, r);
}

std::uint64_t ditherSeed (const RenderKey& k) { return ditherSeedOf (k.sourcePcmHash, k.recipeHash, k.settingsHash); }

namespace {

// True when `inner` is `outer` or lies below it (both made absolute and normalised first).
bool within (const fs::path& inner, const fs::path& outer)
{
    std::error_code e1, e2;
    const fs::path a = fs::weakly_canonical (inner, e1), b = fs::weakly_canonical (outer, e2);
    if (e1 || e2) return true;   // cannot tell: treat as protected
    auto ai = a.begin();
    for (auto bi = b.begin(); bi != b.end(); ++bi, ++ai)
    {
        if (bi->empty()) continue;   // trailing separator
        if (ai == a.end() || *ai != *bi) return false;
    }
    return true;
}

// True when `file` is a regular file holding exactly `size` bytes whose SHA-256 is `sha256`. A file that
// cannot be read (missing, open elsewhere without sharing) is not taken as holding them.
bool holdsSameBytes (const fs::path& file, std::uint64_t size, const std::string& sha256)
{
    std::error_code ec;
    if (! fs::is_regular_file (file, ec) || ec) return false;
    if (fs::file_size (file, ec) != size || ec) return false;
    std::ifstream in (file, std::ios::binary);
    if (! in) return false;
    const std::string data ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    return data.size() == size && sha256Hex (data) == sha256;
}

// Removes a temporary file, retrying briefly: on Windows a file just closed can still be open in another
// process for a moment (a virus scanner, the search indexer), and removing it then fails.
void removeTemporary (const fs::path& temp)
{
    std::error_code ec;
    for (int attempt = 0; attempt < 5; ++attempt)
    {
        if (fs::remove (temp, ec) || ! fs::exists (temp, ec)) return;
        std::this_thread::sleep_for (std::chrono::milliseconds (10 << attempt));
    }
}

} // namespace

FileRenderer::FileRenderer (std::vector<fs::path> roots, RenderOptions o) : protectedRoots (std::move (roots)), options (o) {}

Result<void> FileRenderer::checkOutput (const PcmSource& source, const fs::path& outputDirectory) const
{
    std::error_code ec;
    if (! fs::is_directory (outputDirectory, ec))
        return Error { "output_directory_missing", "the render folder " + pathToUtf8 (outputDirectory) + " does not exist" };
    for (const auto& root : protectedRoots)
        if (within (outputDirectory, root))
            return Error { "output_in_library", "refusing to write inside a library folder: " + pathToUtf8 (outputDirectory) };
    if (const auto f = source.sourceFileUtf8(); ! f.empty() && within (outputDirectory, utf8ToPath (f).parent_path()))
        return Error { "output_next_to_source", "refusing to write next to the source: " + pathToUtf8 (outputDirectory) };
    return {};
}

Result<RenderResult> FileRenderer::encodeAndWrite (const RenderedAudio& audio, const ResolvedSettings& settings, RenderKey key,
                                                   const fs::path& outputDirectory, const CancelToken& cancel) const
{
    // The dither never depends on the metadata (SV-ENG-001): its seed is taken over the settings without it, so the
    // audio of a file with a smpl chunk is sample for sample that of the file without.
    ResolvedSettings plain = settings;
    plain.metadata = {};
    const auto seed = ditherSeedOf (key.sourcePcmHash, key.recipeHash, settingsHash (plain));
    const std::uint64_t dataBytes = (std::uint64_t) audio.frames() * audio.channels.size() * (std::uint64_t) (settings.bitDepth / 8);
    if (dataBytes > 0xFFFFFF00ull) return Error { "too_large_for_wav", "the render is larger than a WAV file can hold (RF64 is not in this renderer)" };
    RenderResult result;
    result.key = std::move (key);
    result.frames = audio.frames();
    result.loop = audio.loop;
    EncodeStats stats;
    const auto bytes = encodeWav (audio, settings, &stats, seed);
    result.clippedSamples = stats.clippedSamples;
    result.overSamples = stats.overSamples;
    result.outputSha256 = sha256Hex (std::string_view ((const char*) bytes.data(), bytes.size()));
    if (cancel.cancelled()) return Error { "cancelled", "the render was cancelled" };

    std::error_code ec;
    const std::string stem = contracts::renderKeyDigest (result.key);
    result.file = outputDirectory / (stem + "." + settings.format);
    // Same key, same bytes (the determinism guarantee): a file already in place under this key that holds
    // exactly these bytes is this render, so it is kept and nothing is written.
    if (holdsSameBytes (result.file, bytes.size(), result.outputSha256)) return result;
    const fs::path temp = outputDirectory / ("." + stem + ".partial-" + newUuid());
    {
        std::ofstream out (temp, std::ios::binary | std::ios::trunc);
        out.write ((const char*) bytes.data(), (std::streamsize) bytes.size());
        out.close();
        if (! out)
        {
            removeTemporary (temp);
            return Error { "write_failed", "could not write " + pathToUtf8 (temp) };
        }
    }
    // Renders of the same key may run at the same time (two workers, or the C6 store and a preview). POSIX
    // rename replaces atomically; Windows (MoveFileExW with MOVEFILE_REPLACE_EXISTING) refuses to replace a
    // destination another thread or process has open or is replacing at that moment. When the rename fails
    // and the same bytes are in place meanwhile, that file is this render; otherwise retry briefly, then
    // fail. Either way the temporary file goes (CI run 49190494666, Windows).
    for (int attempt = 0;; ++attempt)
    {
        fs::rename (temp, result.file, ec);
        if (! ec) return result;
        if (holdsSameBytes (result.file, bytes.size(), result.outputSha256))
        {
            removeTemporary (temp);
            return result;
        }
        if (attempt == 4 || cancel.cancelled()) break;
        std::this_thread::sleep_for (std::chrono::milliseconds (10 << attempt));
    }
    const std::string why = ec.message();
    removeTemporary (temp);
    if (cancel.cancelled()) return Error { "cancelled", "the render was cancelled" };
    return Error { "write_failed", "could not move the render into place: " + pathToUtf8 (result.file) + " (" + why + ")" };
}

namespace {
CancelCheck checkOf (const CancelToken& token)
{
    return { &token, [] (const void* t) { return static_cast<const CancelToken*> (t)->cancelled(); } };
}
} // namespace

Result<RenderKey> FileRenderer::keyFor (const PcmInfo& info, const recipe::Recipe& r, const RenderSettings& settings) const
{
    if (auto ok = checkSource (info, r, options); ! ok) return ok.error();
    auto resolved = resolveSettings (settings, r.source.sampleRate, (int) channelsOut (r));
    if (! resolved) return resolved.error();
    if (settings.writeRecipeMetadata) resolved->metadata = recipeMetadata (r, settings.sourceRoot);
    return RenderKey { info.pcmHash, recipe::recipeHash (r), settingsHash (*resolved), std::string (keyVersion (r)) };
}

Result<RenderKey> FileRenderer::conversionKeyFor (const PcmInfo& info, const RenderSettings& settings) const
{
    if (info.channels <= 0 || info.sampleRate <= 0 || info.sampleRate != (double) (int) info.sampleRate)
        return Error { "source_unreadable", "implausible format: " + std::to_string (info.channels) + " channels at " + std::to_string (info.sampleRate) + " Hz" };
    auto resolved = resolveConversionSettings (settings, (int) info.sampleRate, info.channels, options);   // §9
    if (! resolved) return resolved.error();
    return RenderKey { info.pcmHash, contracts::conversionOnlyRecipeHash, settingsHash (*resolved),
                       std::string (conversionKeyVersion ((int) info.sampleRate, resolved->sampleRate)) };
}

Result<RenderReport> FileRenderer::renderWithReport (const PcmSource& source, const recipe::Recipe& r, const RenderSettings& settings,
                                                     const fs::path& outputDirectory, const CancelToken& cancel)
{
    if (auto ok = checkOutput (source, outputDirectory); ! ok) return ok.error();
    auto key = keyFor (source.info(), r, settings);   // recipe, source and settings errors, before any frame is read
    if (! key) return key.error();
    auto rendered = renderSource (source, r, options, checkOf (cancel));   // reads only the region
    if (! rendered) return rendered.error();
    const auto& audio = *rendered;
    auto resolved = resolveSettings (settings, audio.sampleRate, (int) audio.channels.size());
    if (! resolved) return resolved.error();
    if (settings.writeRecipeMetadata) resolved->metadata = recipeMetadata (r, settings.sourceRoot);
    if (settingsHash (*resolved) != key->settingsHash)   // the rendered format must be the one keyFor() assumed
        return Error { "internal_error", "the render's format (" + std::to_string (audio.sampleRate) + " Hz, " + std::to_string (audio.channels.size())
                                         + " channels) is not the one its key was computed for" };
    auto written = encodeAndWrite (audio, *resolved, *std::move (key), outputDirectory, cancel);
    if (! written) return written.error();
    written->metadataNotWritten = ! settings.writeRecipeMetadata && ! recipeMetadata (r, settings.sourceRoot).empty();
    return RenderReport { *std::move (written), audio.truePeak, audio.methods };
}

Result<RenderResult> FileRenderer::render (const PcmSource& source, const recipe::Recipe& r, const RenderSettings& settings,
                                           const fs::path& outputDirectory, const CancelToken& cancel)
{
    auto report = renderWithReport (source, r, settings, outputDirectory, cancel);
    if (! report) return report.error();
    return std::move (*report).result;
}

Result<RenderResult> FileRenderer::convert (const PcmSource& source, const RenderSettings& settings, const fs::path& outputDirectory,
                                            const CancelToken& cancel)
{
    if (auto ok = checkOutput (source, outputDirectory); ! ok) return ok.error();
    const auto& info = source.info();
    auto key = conversionKeyFor (info, settings);   // source format and settings errors, before any frame is read
    if (! key) return key.error();
    auto resolved = resolveConversionSettings (settings, (int) info.sampleRate, info.channels, options);   // as conversionKeyFor (succeeded there)
    if (! resolved) return resolved.error();
    auto pcm = readAll (source, std::numeric_limits<std::int64_t>::max());
    if (! pcm) return pcm.error();
    if (cancel.cancelled()) return Error { "cancelled", "the render was cancelled" };
    RenderedAudio audio;
    audio.sampleRate = pcm->sampleRate;
    audio.channels.reserve (pcm->channels.size());
    for (const auto& c : pcm->channels) audio.channels.emplace_back (c.begin(), c.end());
    if (resolved->sampleRate != audio.sampleRate || resolved->channels != (int) audio.channels.size())   // §9: channels, then rate
    {
        auto converted = convertAudio (std::move (audio), resolved->sampleRate, resolved->channels, checkOf (cancel));
        if (! converted) return converted.error();
        audio = *std::move (converted);
    }
    if (auto& loop = resolved->metadata.loop)
    {
        if (loop->first < 0 || loop->first >= loop->second || loop->second > info.frames)
            return Error { "unsupported_settings", "the loop to write is not inside the source" };
        // Boundaries are rounded as the length is, so a loop to the end stays a loop to the end.
        loop = std::make_pair (convertedFrames (loop->first, (int) info.sampleRate, resolved->sampleRate),
                               convertedFrames (loop->second, (int) info.sampleRate, resolved->sampleRate));
        audio.loop = loop;
    }
    return encodeAndWrite (audio, *resolved, *std::move (key), outputDirectory, cancel);
}

} // namespace sv::render
