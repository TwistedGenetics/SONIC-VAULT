// Contract render/1.0: the file-writing renderer and PCM sources. The only file-system code in
// sv_render; the core (Render.cpp, Encode.cpp) has none.
#include "sv/render/Renderer.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
#include <fstream>

namespace sv::render {

namespace fs = std::filesystem;

MemoryPcmSource::MemoryPcmSource (SourcePcm pcm, std::optional<fs::path> file) : pcm_ (std::move (pcm)), file_ (std::move (file))
{
    info_.channels = (int) pcm_.channels.size();
    info_.sampleRate = pcm_.sampleRate;
    info_.frames = pcm_.frames();
    info_.audioHash = pcmAudioHash (pcm_);
}

Result<std::int64_t> MemoryPcmSource::read (std::int64_t start, std::int64_t count, float* const* channels) const
{
    if (start < 0 || count < 0 || start > info_.frames) return Error { "read_range", "frames out of range" };
    const std::int64_t n = std::min (count, info_.frames - start);
    for (int c = 0; c < info_.channels; ++c)
        std::copy_n (pcm_.channels[(std::size_t) c].data() + start, n, channels[c]);
    return n;
}

Result<std::unique_ptr<MemoryPcmSource>> openPcmFile (const fs::path& file, std::int64_t maxFrames)
{
    std::string ext = toLower (pathToUtf8 (file.extension()));
    if (! ext.empty() && ext[0] == '.') ext.erase (0, 1);
    audio::OpenFailure failure;
    auto reader = audio::openRobust (file, nullptr, ext, &failure);
    if (! reader) return Error { "source_unreadable", failure.code + ": " + failure.detail };
    const auto& info = reader->info();
    if (info.channels <= 0 || info.sampleRate <= 0) return Error { "source_unreadable", "implausible format" };
    SourcePcm pcm;
    pcm.sampleRate = info.sampleRate;
    pcm.channels.assign ((std::size_t) info.channels, {});
    std::vector<float> block ((std::size_t) 8192 * (std::size_t) info.channels);
    std::int64_t total = 0;
    for (;;)
    {
        const auto got = reader->read (block.data(), 8192);
        if (got <= 0) break;
        total += got;
        if (total > maxFrames) return Error { "source_too_long", "longer than " + std::to_string (maxFrames) + " frames" };
        for (int c = 0; c < info.channels; ++c)
        {
            auto& dst = pcm.channels[(std::size_t) c];
            for (std::int64_t i = 0; i < got; ++i) dst.push_back (block[(std::size_t) (i * info.channels + c)]);
        }
    }
    if (total == 0) return Error { "source_unreadable", "no audio frames" };
    return std::make_unique<MemoryPcmSource> (std::move (pcm), file);
}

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

} // namespace

FileRenderer::FileRenderer (std::vector<fs::path> roots, RenderOptions o) : protectedRoots (std::move (roots)), options (o) {}

Result<RenderResult> FileRenderer::render (const PcmSource& source, const recipe::Recipe& r, const RenderSettings& settings,
                                           const fs::path& outputDirectory, const CancelToken& cancel)
{
    std::error_code ec;
    if (! fs::is_directory (outputDirectory, ec))
        return Error { "output_directory_missing", "the render folder " + pathToUtf8 (outputDirectory) + " does not exist" };
    for (const auto& root : protectedRoots)
        if (within (outputDirectory, root))
            return Error { "output_in_library", "refusing to write inside a library folder: " + pathToUtf8 (outputDirectory) };
    if (const auto f = source.file(); f && within (outputDirectory, f->parent_path()))
        return Error { "output_next_to_source", "refusing to write next to the source: " + pathToUtf8 (outputDirectory) };

    if (auto errors = checkRenderable (r, options); ! errors.empty()) return errors.front();

    // read the whole source (C1 shape: exact frames)
    const PcmInfo& info = source.info();
    SourcePcm pcm;
    pcm.sampleRate = (int) info.sampleRate;
    pcm.channels.assign ((std::size_t) std::max (info.channels, 0), std::vector<float> ((std::size_t) std::max<std::int64_t> (info.frames, 0)));
    std::vector<float*> ptrs;
    for (auto& c : pcm.channels) ptrs.push_back (c.data());
    const auto got = source.read (0, info.frames, ptrs.data());
    if (! got) return got.error();
    if (got.value() != info.frames) return Error { "source_unreadable", "the source returned fewer frames than it declares" };

    auto rendered = renderAudio (pcm, r, options, &cancel);
    if (! rendered) return rendered.error();
    const auto& audio = rendered.value();
    auto resolved = resolveSettings (settings, audio.sampleRate, (int) audio.channels.size());
    if (! resolved) return resolved.error();
    const std::uint64_t dataBytes = (std::uint64_t) audio.frames() * audio.channels.size() * (std::uint64_t) (resolved.value().bitDepth / 8);
    if (dataBytes > 0xFFFFFF00ull) return Error { "too_large_for_wav", "the render is larger than a WAV file can hold (RF64 is not in this renderer)" };

    RenderResult result;
    result.key = { r.source.audioHash, recipe::recipeHash (r), settingsHash (resolved.value()), std::string (rendererVersion) };
    result.frames = audio.frames();
    result.loop = audio.loop;
    result.truePeak = audio.truePeak;
    const auto bytes = encodeWav (audio, resolved.value(), &result.stats, ditherSeed (result.key));
    result.outputSha256 = sha256Hex (std::string_view ((const char*) bytes.data(), bytes.size()));
    if (cancel.cancelled()) return Error { "cancelled", "the render was cancelled" };

    const std::string stem = result.key.digest();
    result.file = outputDirectory / (stem + ".wav");
    const fs::path temp = outputDirectory / ("." + stem + ".partial-" + newUuid());
    {
        std::ofstream out (temp, std::ios::binary | std::ios::trunc);
        out.write ((const char*) bytes.data(), (std::streamsize) bytes.size());
        out.close();
        if (! out)
        {
            fs::remove (temp, ec);
            return Error { "write_failed", "could not write " + pathToUtf8 (temp) };
        }
    }
    fs::rename (temp, result.file, ec);
    if (ec)
    {
        fs::remove (temp, ec);
        return Error { "write_failed", "could not move the render into place: " + pathToUtf8 (result.file) };
    }
    return result;
}

} // namespace sv::render
