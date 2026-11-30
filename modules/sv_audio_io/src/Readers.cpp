#include "sv/audio_io/AudioReader.h"
#include "sv/core/Util.h"
#include <dr_wav.h>
#include <dr_flac.h>
#include <dr_mp3.h>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <fstream>

// stb_vorbis declarations only (implementation compiled in third_party/src/stb_vorbis_impl.c)
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

static_assert (std::endian::native == std::endian::little, "canonical PCM hashing assumes little-endian floats");

namespace sv::audio {

#if defined(__APPLE__)
std::unique_ptr<AudioReader> openAppleFile (const std::filesystem::path& file, std::string* error);   // AppleReader.cpp
#endif

namespace {

std::string ver (int a, int b, int c) { return std::to_string (a) + "." + std::to_string (b) + "." + std::to_string (c); }

class WavReader final : public AudioReader
{
public:
    static std::unique_ptr<AudioReader> open (Bytes bytes, const std::filesystem::path* file, std::string* error)
    {
        std::unique_ptr<WavReader> r (new WavReader());
        r->bytes = std::move (bytes);
        drwav_bool32 ok;
        if (r->bytes) ok = drwav_init_memory_with_metadata (&r->wav, r->bytes->data(), r->bytes->size(), 0, nullptr);
        else
        {
#if defined(_WIN32)
            ok = drwav_init_file_with_metadata_w (&r->wav, file->c_str(), 0, nullptr);
#else
            ok = drwav_init_file_with_metadata (&r->wav, file->c_str(), 0, nullptr);
#endif
        }
        if (! ok) { if (error) *error = "not a readable WAV/AIFF file"; return nullptr; }
        r->opened = true;
        auto& i = r->info_;
        const auto& w = r->wav;
        i.container = w.container == drwav_container_aiff ? "aiff" : w.container == drwav_container_rf64 ? "rf64"
                    : w.container == drwav_container_w64 ? "w64" : "wav";
        i.sampleRate = (int) w.sampleRate;
        i.channels = (int) w.channels;
        i.frames = (std::int64_t) w.totalPCMFrameCount;
        i.bitDepth = (int) w.bitsPerSample;
        i.isFloat = w.translatedFormatTag == DR_WAVE_FORMAT_IEEE_FLOAT;
        switch (w.translatedFormatTag)
        {
            case DR_WAVE_FORMAT_PCM:        i.codec = "pcm_s" + std::to_string (w.bitsPerSample); break;
            case DR_WAVE_FORMAT_IEEE_FLOAT: i.codec = "pcm_f" + std::to_string (w.bitsPerSample); break;
            case DR_WAVE_FORMAT_ALAW:       i.codec = "alaw"; break;
            case DR_WAVE_FORMAT_MULAW:      i.codec = "mulaw"; break;
            case DR_WAVE_FORMAT_ADPCM:      i.codec = "adpcm_ms"; i.bitDepth = 0; break;
            case DR_WAVE_FORMAT_DVI_ADPCM:  i.codec = "adpcm_ima"; i.bitDepth = 0; break;
            default:                        i.codec = "wav_" + std::to_string (w.translatedFormatTag); break;
        }
        i.decoder = "dr_wav/" + ver (DRWAV_VERSION_MAJOR, DRWAV_VERSION_MINOR, DRWAV_VERSION_REVISION);
        std::string loops;
        for (drwav_uint32 m = 0; m < w.metadataCount; ++m)
        {
            const auto& md = w.pMetadata[m];
            if (md.type == drwav_metadata_type_smpl)
            {
                const auto& s = md.data.smpl;
                if (s.midiUnityNote > 0 && s.midiUnityNote <= 127 && ! i.embeddedRootMidi) i.embeddedRootMidi = (int) s.midiUnityNote;
                for (drwav_uint32 l = 0; l < s.sampleLoopCount; ++l)
                    loops += (loops.empty() ? "" : ",") + std::string ("{\"start\":") + std::to_string (s.pLoops[l].firstSampleOffset)
                           + ",\"end\":" + std::to_string (s.pLoops[l].lastSampleOffset) + "}";
            }
            else if (md.type == drwav_metadata_type_inst)
            {
                if (md.data.inst.midiUnityNote >= 0 && ! i.embeddedRootMidi) i.embeddedRootMidi = (int) md.data.inst.midiUnityNote;
            }
            else if (md.type == drwav_metadata_type_acid)
            {
                const auto& a = md.data.acid;
                if ((a.flags & drwav_acid_flag_root_note_set) && a.midiUnityNote <= 127) i.embeddedRootMidi = (int) a.midiUnityNote;
                if (a.tempo > 20.0f && a.tempo < 400.0f) i.embeddedBpm = (double) a.tempo;
                i.embeddedOneShot = (a.flags & drwav_acid_flag_one_shot) != 0;
            }
        }
        if (! loops.empty()) i.embeddedLoopJson = "[" + loops + "]";
        return r;
    }
    ~WavReader() override { if (opened) drwav_uninit (&wav); }
    std::int64_t read (float* out, std::int64_t frames) override
    {
        return (std::int64_t) drwav_read_pcm_frames_f32 (&wav, (drwav_uint64) frames, out);
    }
private:
    drwav wav {};
    bool opened = false;
    Bytes bytes;
};

class FlacReader final : public AudioReader
{
public:
    static std::unique_ptr<AudioReader> open (Bytes bytes, const std::filesystem::path* file, std::string* error)
    {
        std::unique_ptr<FlacReader> r (new FlacReader());
        r->bytes = std::move (bytes);
        if (r->bytes) r->flac = drflac_open_memory (r->bytes->data(), r->bytes->size(), nullptr);
        else
        {
#if defined(_WIN32)
            r->flac = drflac_open_file_w (file->c_str(), nullptr);
#else
            r->flac = drflac_open_file (file->c_str(), nullptr);
#endif
        }
        if (! r->flac) { if (error) *error = "not a readable FLAC file"; return nullptr; }
        auto& i = r->info_;
        i.container = "flac"; i.codec = "flac";
        i.sampleRate = (int) r->flac->sampleRate; i.channels = (int) r->flac->channels;
        i.bitDepth = (int) r->flac->bitsPerSample; i.frames = (std::int64_t) r->flac->totalPCMFrameCount;
        if (i.frames == 0) i.frames = -1;
        i.decoder = "dr_flac/" + ver (DRFLAC_VERSION_MAJOR, DRFLAC_VERSION_MINOR, DRFLAC_VERSION_REVISION);
        return r;
    }
    ~FlacReader() override { if (flac) drflac_close (flac); }
    std::int64_t read (float* out, std::int64_t frames) override
    {
        return (std::int64_t) drflac_read_pcm_frames_f32 (flac, (drflac_uint64) frames, out);
    }
private:
    drflac* flac = nullptr;
    Bytes bytes;
};

class Mp3Reader final : public AudioReader
{
public:
    static std::unique_ptr<AudioReader> open (Bytes bytes, const std::filesystem::path* file, std::string* error)
    {
        std::unique_ptr<Mp3Reader> r (new Mp3Reader());
        r->bytes = std::move (bytes);
        drmp3_bool32 ok;
        if (r->bytes) ok = drmp3_init_memory (&r->mp3, r->bytes->data(), r->bytes->size(), nullptr);
        else
        {
#if defined(_WIN32)
            ok = drmp3_init_file_w (&r->mp3, file->c_str(), nullptr);
#else
            ok = drmp3_init_file (&r->mp3, file->c_str(), nullptr);
#endif
        }
        if (! ok) { if (error) *error = "not a readable MP3 file"; return nullptr; }
        r->opened = true;
        auto& i = r->info_;
        i.container = "mp3"; i.codec = "mp3";
        i.sampleRate = (int) r->mp3.sampleRate; i.channels = (int) r->mp3.channels;
        i.decoder = "dr_mp3/" + ver (DRMP3_VERSION_MAJOR, DRMP3_VERSION_MINOR, DRMP3_VERSION_REVISION);
        return r;
    }
    ~Mp3Reader() override { if (opened) drmp3_uninit (&mp3); }
    std::int64_t read (float* out, std::int64_t frames) override
    {
        return (std::int64_t) drmp3_read_pcm_frames_f32 (&mp3, (drmp3_uint64) frames, out);
    }
private:
    drmp3 mp3 {};
    bool opened = false;
    Bytes bytes;
};

class OggReader final : public AudioReader
{
public:
    static std::unique_ptr<AudioReader> open (Bytes bytes, const std::filesystem::path* file, std::string* error)
    {
        std::unique_ptr<OggReader> r (new OggReader());
        r->bytes = std::move (bytes);
        int err = 0;
        if (r->bytes) r->v = stb_vorbis_open_memory (r->bytes->data(), (int) r->bytes->size(), &err, nullptr);
        else
        {
#if defined(_WIN32)
            FILE* f = _wfopen (file->c_str(), L"rb");
#else
            FILE* f = std::fopen (file->c_str(), "rb");
#endif
            if (f) r->v = stb_vorbis_open_file (f, 1, &err, nullptr);
        }
        if (! r->v) { if (error) *error = "not a readable Ogg Vorbis file"; return nullptr; }
        const stb_vorbis_info vi = stb_vorbis_get_info (r->v);
        auto& i = r->info_;
        i.container = "ogg"; i.codec = "vorbis";
        i.sampleRate = (int) vi.sample_rate; i.channels = vi.channels;
        const unsigned len = stb_vorbis_stream_length_in_samples (r->v);
        i.frames = len > 0 ? (std::int64_t) len : -1;
        i.decoder = "stb_vorbis/1.25";
        return r;
    }
    ~OggReader() override { if (v) stb_vorbis_close (v); }
    std::int64_t read (float* out, std::int64_t frames) override
    {
        std::int64_t total = 0;
        const int ch = info_.channels;
        while (total < frames)
        {
            const int want = (int) std::min<std::int64_t> (frames - total, 1 << 16);
            const int got = stb_vorbis_get_samples_float_interleaved (v, ch, out + total * ch, want * ch);
            if (got <= 0) break;
            total += got;
        }
        return total;
    }
private:
    stb_vorbis* v = nullptr;
    Bytes bytes;
};

using OpenFn = std::unique_ptr<AudioReader> (*) (Bytes, const std::filesystem::path*, std::string*);

OpenFn portableDecoderFor (std::string_view ext)
{
    if (ext == "wav" || ext == "wave" || ext == "aif" || ext == "aiff" || ext == "aifc" || ext == "rf64" || ext == "w64" || ext == "bwf")
        return &WavReader::open;
    if (ext == "flac") return &FlacReader::open;
    if (ext == "mp3")  return &Mp3Reader::open;
    if (ext == "ogg" || ext == "oga") return &OggReader::open;
    return nullptr;
}

[[maybe_unused]] bool isPlatformExtension (std::string_view ext)
{
    return ext == "m4a" || ext == "aac" || ext == "caf" || ext == "mp4" || ext == "alac";
}

} // namespace

bool isSupportedExtension (std::string_view ext)
{
    if (portableDecoderFor (ext)) return true;
#if defined(__APPLE__)
    if (isPlatformExtension (ext)) return true;
#endif
    return false;
}

bool canDecodeFromMemory (std::string_view ext) { return portableDecoderFor (ext) != nullptr; }

std::vector<std::string> supportedExtensions()
{
    std::vector<std::string> v { "wav", "wave", "bwf", "rf64", "w64", "aif", "aiff", "aifc", "flac", "mp3", "ogg", "oga" };
#if defined(__APPLE__)
    for (const char* e : { "m4a", "aac", "caf", "mp4", "alac" }) v.emplace_back (e);
#endif
    return v;
}

std::unique_ptr<AudioReader> openMemory (Bytes bytes, std::string_view ext, std::string* error)
{
    if (auto fn = portableDecoderFor (ext)) return fn (std::move (bytes), nullptr, error);
    if (error) *error = "no in-memory decoder for ." + std::string (ext);
    return nullptr;
}

std::unique_ptr<AudioReader> openFile (const std::filesystem::path& file, std::string* error)
{
    const std::string ext = toLower (pathToUtf8 (file.extension()).substr (file.has_extension() ? 1 : 0));
    if (auto fn = portableDecoderFor (ext)) return fn (nullptr, &file, error);
#if defined(__APPLE__)
    if (isPlatformExtension (ext)) return openAppleFile (file, error);
#endif
    if (error) *error = "unsupported format ." + ext;
    return nullptr;
}

std::optional<Bytes> readFileBytes (const std::filesystem::path& file, std::uint64_t maxBytes, std::string* error)
{
    std::error_code ec;
    const auto size = std::filesystem::file_size (file, ec);
    if (ec) { if (error) *error = "cannot stat: " + ec.message(); return std::nullopt; }
    if (size > maxBytes) { if (error) *error = "file larger than in-memory limit"; return std::nullopt; }
    std::ifstream in (file, std::ios::binary);          // read-only (I-1)
    if (! in) { if (error) *error = "cannot open for reading"; return std::nullopt; }
    auto v = std::make_shared<std::vector<std::uint8_t>> ((std::size_t) size);
    in.read (reinterpret_cast<char*> (v->data()), (std::streamsize) size);
    if ((std::uint64_t) in.gcount() != size) { if (error) *error = "short read"; return std::nullopt; }
    return Bytes (std::move (v));
}

std::optional<Decoded> decodeFile (const std::filesystem::path& file, std::string* error, std::int64_t maxFrames)
{
    auto r = openFile (file, error);
    if (! r) return std::nullopt;
    Decoded d;
    d.info = r->info();
    const int ch = std::max (1, d.info.channels);
    std::vector<float> block ((std::size_t) 4096 * (std::size_t) ch);
    std::int64_t total = 0;
    for (;;)
    {
        const std::int64_t got = r->read (block.data(), 4096);
        if (got <= 0) break;
        d.samples.insert (d.samples.end(), block.begin(), block.begin() + got * ch);
        total += got;
        if (total > maxFrames) { if (error) *error = "file too long to decode for audition"; return std::nullopt; }
    }
    d.info.frames = total;
    return d;
}

} // namespace sv::audio
