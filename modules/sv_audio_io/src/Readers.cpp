#include "sv/audio_io/AudioReader.h"
#if defined(__APPLE__)
  #include <sys/stat.h>
#endif
#include <cmath>
#include <cerrno>
#include <cstring>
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

// ---- MPEG audio length bound (SV-R18) --------------------------------------------------------------
namespace {
struct MpegFrame { int version = 0, layer = 0, bitrateKbps = 0, sampleRate = 0, samples = 0, bytes = 0, channels = 0; };

bool parseMpegHeader (const std::uint8_t* h, MpegFrame& f)
{
    if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return false;
    const int v = (h[1] >> 3) & 3, l = (h[1] >> 1) & 3, bi = (h[2] >> 4) & 15, si = (h[2] >> 2) & 3, pad = (h[2] >> 1) & 1;
    if (v == 1 || l == 0 || bi == 0 || bi == 15 || si == 3) return false;
    static const int rates[3][3] = { { 11025, 12000, 8000 }, { 22050, 24000, 16000 }, { 44100, 48000, 32000 } };   // 2.5, 2, 1
    static const int brV1[3][15] = { { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 },      // layer III
                                     { 0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384 },     // layer II
                                     { 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448 } };// layer I
    static const int brV2[2][15] = { { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 },            // layers II, III
                                     { 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256 } };   // layer I
    const bool mpeg1 = v == 3;
    f.version = mpeg1 ? 1 : v == 2 ? 2 : 25;
    f.layer = 4 - l;                                                         // 1, 2, 3
    f.sampleRate = rates[mpeg1 ? 2 : v == 2 ? 1 : 0][si];
    f.bitrateKbps = mpeg1 ? brV1[3 - f.layer][bi] : brV2[f.layer == 1 ? 1 : 0][bi];
    f.samples = f.layer == 1 ? 384 : (f.layer == 2 || mpeg1) ? 1152 : 576;
    f.bytes = f.layer == 1 ? (12 * f.bitrateKbps * 1000 / f.sampleRate + pad) * 4 : f.samples / 8 * f.bitrateKbps * 1000 / f.sampleRate + pad;
    f.channels = ((h[3] >> 6) & 3) == 3 ? 1 : 2;
    return f.bytes > 4;
}

std::uint32_t mpegBe32 (const std::uint8_t* p) { return ((std::uint32_t) p[0] << 24) | ((std::uint32_t) p[1] << 16) | ((std::uint32_t) p[2] << 8) | p[3]; }
} // namespace

std::int64_t mpegFramesUpperBound (const std::uint8_t* head, std::size_t n, std::uint64_t fileBytes)
{
    std::size_t at = 0;
    if (n >= 10 && head[0] == 'I' && head[1] == 'D' && head[2] == '3')
        at = 10 + (((std::size_t) head[6] & 0x7F) << 21 | ((std::size_t) head[7] & 0x7F) << 14 | ((std::size_t) head[8] & 0x7F) << 7 | ((std::size_t) head[9] & 0x7F))
             + ((head[5] & 0x10) ? 10 : 0);
    // The first frame whose successor also starts where its length says (rules out false syncs).
    MpegFrame first;
    for (; at + 4 <= n; ++at)
    {
        MpegFrame f, g;
        if (! parseMpegHeader (head + at, f)) continue;
        if (at + (std::size_t) f.bytes + 4 > n) { first = f; break; }      // cannot check further: accept
        if (parseMpegHeader (head + at + f.bytes, g) && g.sampleRate == f.sampleRate && g.layer == f.layer) { first = f; break; }
    }
    if (first.bytes == 0) return -1;
    const std::uint64_t data = fileBytes > at ? fileBytes - at : 0;
    const std::int64_t spf = first.samples;

    // Xing / Info (layer III) or VBRI: the encoder's own frame count.
    std::int64_t tagged = -1;
    if (first.layer == 3)
    {
        const std::size_t side = first.version == 1 ? (first.channels == 1 ? 17 : 32) : (first.channels == 1 ? 9 : 17);
        const std::size_t x = at + 4 + side;
        if (x + 16 <= n && (std::memcmp (head + x, "Xing", 4) == 0 || std::memcmp (head + x, "Info", 4) == 0))
        {
            const auto flags = mpegBe32 (head + x + 4);
            if (flags & 1)
            {
                const std::int64_t frames = mpegBe32 (head + x + 8);
                std::int64_t bytes = (flags & 2) && x + 16 <= n ? (std::int64_t) mpegBe32 (head + x + 12) : 0;
                tagged = frames + 1;
                if (bytes > 0 && (std::int64_t) data > bytes + bytes / 50)           // more data than the tag says: scale
                    tagged = std::max (tagged, (std::int64_t) ((double) frames * (double) data / (double) bytes) + 2);
            }
        }
        const std::size_t v = at + 4 + 32;
        if (tagged < 0 && v + 18 <= n && std::memcmp (head + v, "VBRI", 4) == 0) tagged = (std::int64_t) mpegBe32 (head + v + 14) + 1;
    }
    // Constant bit rate: every frame the same size (at least, without padding).
    const std::int64_t minFrame = first.layer == 1 ? (12 * first.bitrateKbps * 1000 / first.sampleRate) * 4
                                                   : first.samples / 8 * first.bitrateKbps * 1000 / first.sampleRate;
    bool constant = true;
    std::size_t p = at + (std::size_t) first.bytes;
    for (int k = 0; k < 8 && p + 4 <= n; ++k)
    {
        MpegFrame f;
        if (! parseMpegHeader (head + p, f)) break;
        if (f.bitrateKbps != first.bitrateKbps) { constant = false; break; }
        p += (std::size_t) f.bytes;
    }
    std::int64_t frames;
    if (tagged > 0) frames = tagged;
    else if (constant && minFrame > 0) frames = (std::int64_t) (data / (std::uint64_t) minFrame) + 2;
    else
    {
        // Variable bit rate without a tag: assume the lowest bit rate of this MPEG version.
        const int lowest = first.version == 1 ? 32 : 8;
        frames = (std::int64_t) ((double) data * 8.0 / (lowest * 1000.0) * first.sampleRate / (double) spf) + 2;
    }
    return frames * spf;
}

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
        // dr_wav opens some codecs it cannot decode (it then reads nothing); refuse them here so the
        // platform decoder can try and the failure names the codec (SV-R14).
        switch (r->wav.translatedFormatTag)
        {
            case DR_WAVE_FORMAT_PCM: case DR_WAVE_FORMAT_IEEE_FLOAT: case DR_WAVE_FORMAT_ALAW: case DR_WAVE_FORMAT_MULAW:
            case DR_WAVE_FORMAT_ADPCM: case DR_WAVE_FORMAT_DVI_ADPCM: break;
            default: if (error) *error = "WAV codec not supported by the portable decoder"; return nullptr;
        }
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
                // SV-ENG-001 (hook by Stream 3): Sonic Vault marks a loop written without a known root (the note field
                // cannot be left out); equal to sv/render/Encode.h smplUnknownRootProduct and smplUnknownRootNote.
                const bool rootNotStated = s.manufacturerId == 0 && s.productId == 0x524E5653 && s.midiUnityNote == 60;
                if (! i.sampleChunk)   // SV-ENG-002 (hook by Stream 3): as the file states it, for a conversion to carry
                {
                    auto& own = i.sampleChunk.emplace();
                    if (! rootNotStated) { own.note = s.midiUnityNote; own.pitchFraction = s.midiPitchFraction; }
                    for (drwav_uint32 l = 0; l < s.sampleLoopCount; ++l)
                        own.loops.push_back ({ s.pLoops[l].type, s.pLoops[l].firstSampleOffset, s.pLoops[l].lastSampleOffset, s.pLoops[l].playCount });
                }
                if (! rootNotStated && s.midiUnityNote > 0 && s.midiUnityNote <= 127 && ! i.embeddedRootMidi) i.embeddedRootMidi = (int) s.midiUnityNote;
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
    // Fixed-size frames: dr_wav seeks to the frame's byte offset in the data chunk (C1).
    bool seeksExactly() const override
    {
        switch (wav.translatedFormatTag)
        {
            case DR_WAVE_FORMAT_PCM: case DR_WAVE_FORMAT_IEEE_FLOAT: case DR_WAVE_FORMAT_ALAW: case DR_WAVE_FORMAT_MULAW: return true;
            default: return false;
        }
    }
    bool seek (std::int64_t frame) override
    {
        return seeksExactly() && frame >= 0 && drwav_seek_to_pcm_frame (&wav, (drwav_uint64) frame) == DRWAV_TRUE;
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
    // Lossless: dr_flac decodes the FLAC frame that holds the target and skips to it (C1).
    bool seeksExactly() const override { return true; }
    bool seek (std::int64_t frame) override
    {
        return frame >= 0 && drflac_seek_to_pcm_frame (flac, (drflac_uint64) frame) == DRFLAC_TRUE;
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
        if (file) r->path = *file;
        auto& i = r->info_;
        i.container = "mp3"; i.codec = "mp3";
        i.sampleRate = (int) r->mp3.sampleRate; i.channels = (int) r->mp3.channels;
        i.decoder = "dr_mp3/" + ver (DRMP3_VERSION_MAJOR, DRMP3_VERSION_MINOR, DRMP3_VERSION_REVISION);
        return r;
    }
    ~Mp3Reader() override { if (opened) drmp3_uninit (&mp3); }
    /** dr_mp3 knows the length only after decoding everything; the audition loader needs a bound
        to start playing progressively (SV-R18). Reads at most the first 256 KiB. */
    std::int64_t framesUpperBound() override
    {
        if (bound != 0) return bound;
        std::vector<std::uint8_t> head;
        std::uint64_t total = 0;
        if (bytes) { total = bytes->size(); head.assign (bytes->begin(), bytes->begin() + (std::ptrdiff_t) std::min<std::size_t> (bytes->size(), 256 * 1024)); }
        else
        {
            std::ifstream in (path, std::ios::binary);
            head.resize (256 * 1024);
            in.read ((char*) head.data(), (std::streamsize) head.size());
            head.resize ((std::size_t) std::max<std::streamsize> (0, in.gcount()));
            std::error_code ec;
            total = (std::uint64_t) std::filesystem::file_size (path, ec);
            if (ec) total = head.size();
        }
        bound = mpegFramesUpperBound (head.data(), head.size(), total);
        if (bound == 0) bound = -1;
        return bound;
    }
    std::int64_t read (float* out, std::int64_t frames) override
    {
        return (std::int64_t) drmp3_read_pcm_frames_f32 (&mp3, (drmp3_uint64) frames, out);
    }
private:
    drmp3 mp3 {};
    bool opened = false;
    Bytes bytes;
    std::filesystem::path path;
    std::int64_t bound = 0;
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
    OpenFailure f;
    auto r = openRobust (file, nullptr, ext, &f);
    if (! r && error) *error = f.code + ": " + f.detail;
    return r;
}

// ---- probing (SV-R14) -------------------------------------------------------------------------------
std::string sniffContainer (const std::uint8_t* h, std::size_t n)
{
    auto is = [&] (std::size_t at, const char* tag) { const auto len = std::strlen (tag); return n >= at + len && std::memcmp (h + at, tag, len) == 0; };
    if ((is (0, "RIFF") || is (0, "RIFX")) && is (8, "WAVE")) return "wav";
    if ((is (0, "RF64") || is (0, "BW64")) && is (8, "WAVE")) return "rf64";
    if (is (0, "riff") && n >= 16 && h[4] == 0x2E && h[5] == 0x91) return "w64";        // Sony Wave64 GUID
    if (is (0, "FORM") && (is (8, "AIFF") || is (8, "AIFC"))) return "aiff";
    if (is (0, "fLaC")) return "flac";
    if (is (0, "OggS")) return "ogg";
    if (is (0, "caff")) return "caf";
    if (is (4, "ftyp")) return "m4a";
    if (n >= 2 && h[0] == 0xFF && (h[1] & 0xF6) == 0xF0) return "aac";                  // ADTS
    if (is (0, "ID3")) return "mp3";
    if (n >= 2 && h[0] == 0xFF && (h[1] & 0xE0) == 0xE0 && (h[1] & 0x06) != 0) return "mp3";
    return {};
}

bool isCloudPlaceholder (const std::filesystem::path& file)
{
#if defined(__APPLE__) && defined(SF_DATALESS)
    struct stat st {};
    if (::stat (file.c_str(), &st) == 0) return (st.st_flags & SF_DATALESS) != 0;
#else
    (void) file;
#endif
    return false;
}

namespace {

std::uint32_t le32 (const std::uint8_t* p) { return (std::uint32_t) p[0] | ((std::uint32_t) p[1] << 8) | ((std::uint32_t) p[2] << 16) | ((std::uint32_t) p[3] << 24); }
std::uint16_t le16 (const std::uint8_t* p) { return (std::uint16_t) (p[0] | (p[1] << 8)); }
std::uint32_t be32 (const std::uint8_t* p) { return ((std::uint32_t) p[0] << 24) | ((std::uint32_t) p[1] << 16) | ((std::uint32_t) p[2] << 8) | (std::uint32_t) p[3]; }
std::uint16_t be16 (const std::uint8_t* p) { return (std::uint16_t) ((p[0] << 8) | p[1]); }

double extended80 (const std::uint8_t* p)     // AIFF sample rate
{
    const int expon = ((p[0] & 0x7F) << 8) | p[1];
    std::uint64_t mant = 0;
    for (int i = 0; i < 8; ++i) mant = (mant << 8) | p[2 + i];
    if (expon == 0 && mant == 0) return 0;
    return std::ldexp ((double) mant, expon - 16383 - 63);
}

std::string wavTagName (unsigned tag)
{
    switch (tag)
    {
        case 0x0001: return "PCM"; case 0x0003: return "IEEE float"; case 0x0006: return "A-law"; case 0x0007: return "mu-law";
        case 0x0002: return "Microsoft ADPCM"; case 0x0011: return "IMA ADPCM"; case 0x0031: return "GSM 6.10";
        case 0x0050: return "MPEG Layer 1/2"; case 0x0055: return "MPEG Layer 3 (MP3 inside WAV)"; case 0x0092: return "Dolby AC-3";
        case 0x0161: case 0x0162: case 0x0163: return "Windows Media Audio"; case 0x00FF: case 0x1610: return "AAC";
        case 0x2000: return "AC-3"; case 0xF1AC: return "FLAC inside WAV";
        default: return "unknown codec";
    }
}
bool portableWavTag (unsigned tag) { return tag == 1 || tag == 3 || tag == 6 || tag == 7 || tag == 2 || tag == 0x11; }

std::string hex4 (unsigned v) { char b[8]; std::snprintf (b, sizeof b, "0x%04X", v & 0xFFFF); return b; }

} // namespace

OpenFailure diagnoseHeader (const std::filesystem::path& file)
{
    std::error_code ec;
    const auto fileSize = std::filesystem::file_size (file, ec);
    errno = 0;
    std::ifstream in (file, std::ios::binary);                 // read-only (I-1)
    if (ec || ! in) return { "read_error", std::string ("cannot open the file for reading") + (ec ? ": " + ec.message() : errno != 0 ? std::string (": ") + std::strerror (errno) : std::string()) };
    if (fileSize == 0) return { "empty", "the file is 0 bytes long" };
    std::uint8_t head[16] {};
    in.read (reinterpret_cast<char*> (head), sizeof head);
    const auto got = (std::size_t) in.gcount();
    const std::string c = sniffContainer (head, got);
    auto readAt = [&] (std::uint64_t pos, std::uint8_t* dst, std::size_t len)
    {
        in.clear(); in.seekg ((std::streamoff) pos);
        in.read (reinterpret_cast<char*> (dst), (std::streamsize) len);
        return (std::size_t) in.gcount() == len;
    };
    if (c == "wav" || c == "rf64")
    {
        const bool bigEndian = std::memcmp (head, "RIFX", 4) == 0;
        auto u32 = [&] (const std::uint8_t* p) { return bigEndian ? be32 (p) : le32 (p); };
        auto u16 = [&] (const std::uint8_t* p) { return bigEndian ? be16 (p) : le16 (p); };
        std::uint64_t pos = 12, ds64Data = 0;
        bool haveFmt = false, haveData = false;
        unsigned tag = 0, channels = 0, bits = 0; std::uint32_t rate = 0;
        std::uint64_t dataDeclared = 0, dataStart = 0;
        for (int guard = 0; guard < 4096 && pos + 8 <= fileSize; ++guard)
        {
            std::uint8_t ch[8];
            if (! readAt (pos, ch, 8)) break;
            const std::string id (reinterpret_cast<char*> (ch), 4);
            std::uint64_t size = u32 (ch + 4);
            if (id == "ds64") { std::uint8_t d[16]; if (readAt (pos + 8, d, 16)) ds64Data = (std::uint64_t) le32 (d + 8) | ((std::uint64_t) le32 (d + 12) << 32); }
            if (id == "fmt ")
            {
                if (size < 16 || pos + 8 + size > fileSize)
                    return { "bad_header", "WAV: the 'fmt ' chunk is damaged (declares " + std::to_string (size) + " bytes)" };
                std::uint8_t f[40] {};
                readAt (pos + 8, f, (std::size_t) std::min<std::uint64_t> (40, size));
                tag = u16 (f); channels = u16 (f + 2); rate = u32 (f + 4); bits = u16 (f + 14);
                if (tag == 0xFFFE && size >= 40) tag = u16 (f + 24);        // WAVE_FORMAT_EXTENSIBLE: sub-format GUID
                haveFmt = true;
            }
            if (id == "data")
            {
                haveData = true; dataStart = pos + 8;
                dataDeclared = (size == 0xFFFFFFFFu && ds64Data) ? ds64Data : size;
                break;
            }
            pos += 8 + size + (size & 1);
        }
        const std::string what = std::string (c == "rf64" ? "RF64" : bigEndian ? "RIFX WAV" : "WAV");
        if (! haveFmt) return { "bad_header", what + ": no 'fmt ' chunk" };
        const std::string fmt = what + ": format " + hex4 (tag) + " (" + wavTagName (tag) + "), " + std::to_string (channels) + " ch, "
                              + std::to_string (rate) + " Hz, " + std::to_string (bits) + "-bit";
        if (! portableWavTag (tag)) return { "codec_unsupported", fmt };
        if (channels == 0 || rate == 0) return { "bad_header", fmt + ": zero channels or sample rate" };
        if (! haveData) return { "truncated", fmt + ": no 'data' chunk before the end of the file" };
        if (dataStart + dataDeclared > fileSize + 1)
            return { "truncated", fmt + ": data chunk declares " + std::to_string (dataDeclared) + " bytes, the file holds " + std::to_string (fileSize - dataStart) };
        return { "bad_header", fmt + ": header looks valid, but the decoder rejected it" };
    }
    if (c == "aiff")
    {
        const bool aifc = std::memcmp (head + 8, "AIFC", 4) == 0;
        std::uint64_t pos = 12;
        bool haveComm = false, haveSsnd = false;
        unsigned channels = 0, bits = 0; double rate = 0; std::string comp = "NONE";
        std::uint64_t ssndDeclared = 0, ssndStart = 0;
        for (int guard = 0; guard < 4096 && pos + 8 <= fileSize; ++guard)
        {
            std::uint8_t ch[8];
            if (! readAt (pos, ch, 8)) break;
            const std::string id (reinterpret_cast<char*> (ch), 4);
            const std::uint64_t size = be32 (ch + 4);
            if (id == "COMM")
            {
                std::uint8_t f[26] {};
                readAt (pos + 8, f, (std::size_t) std::min<std::uint64_t> (26, size));
                channels = be16 (f); bits = be16 (f + 6); rate = extended80 (f + 8);
                if (aifc && size >= 22) comp = std::string (reinterpret_cast<char*> (f + 18), 4);
                haveComm = true;
            }
            if (id == "SSND") { haveSsnd = true; ssndStart = pos + 8; ssndDeclared = size; }
            pos += 8 + size + (size & 1);
        }
        const std::string what = aifc ? "AIFF-C" : "AIFF";
        if (! haveComm) return { "bad_header", what + ": no 'COMM' chunk" };
        const std::string fmt = what + ": compression '" + comp + "', " + std::to_string (channels) + " ch, "
                              + std::to_string ((long long) std::llround (rate)) + " Hz, " + std::to_string (bits) + "-bit";
        static const char* portable[] = { "NONE", "none", "sowt", "SOWT", "twos", "fl32", "FL32", "fl64", "FL64", "alaw", "ALAW", "ulaw", "ULAW", "in24", "in32", "raw " };
        if (std::find_if (std::begin (portable), std::end (portable), [&] (const char* x) { return comp == x; }) == std::end (portable))
            return { "codec_unsupported", fmt };
        if (! haveSsnd) return { "truncated", fmt + ": no 'SSND' (sound data) chunk" };
        if (ssndStart + ssndDeclared > fileSize + 1)
            return { "truncated", fmt + ": sound data declares " + std::to_string (ssndDeclared) + " bytes, the file holds " + std::to_string (fileSize - ssndStart) };
        return { "bad_header", fmt + ": header looks valid, but the decoder rejected it" };
    }
    if (c.empty())
    {
        // An audio signature cut short: the file ends inside its own header (an interrupted copy or download).
        for (const char* sig : { "RIFF", "RIFX", "RF64", "BW64", "FORM", "fLaC", "OggS", "caff" })
            if (got >= 4 && std::memcmp (head, sig, 4) == 0)
                return { "truncated", std::string ("the file starts like ") + sig + " audio but ends after " + std::to_string (fileSize) + " bytes, inside its header" };
        std::string printable;
        for (std::size_t i = 0; i < std::min<std::size_t> (got, 8); ++i)
            printable += (head[i] >= 32 && head[i] < 127) ? (char) head[i] : '.';
        return { "not_audio", "the content is not a recognised audio format (first bytes \"" + printable + "\")" };
    }
    return { "decode_error", c + " stream could not be decoded" };
}

std::unique_ptr<AudioReader> openRobust (const std::filesystem::path& file, const Bytes* bytes, std::string_view ext, OpenFailure* failure)
{
    std::string attempts;   // decoders tried, for the failure report (SV-R14)
    auto fail = [&] (std::string code, std::string detail) -> std::unique_ptr<AudioReader>
    { if (failure) *failure = { std::move (code), std::move (detail), attempts }; return nullptr; };
    if (! bytes && isCloudPlaceholder (file))
        return fail ("cloud_placeholder", "stored in the cloud and not downloaded to this Mac (iCloud Drive, Dropbox or OneDrive online-only); download it in Finder to analyse it");
    std::uint8_t head[16] {};
    std::size_t got = 0;
    if (bytes && *bytes) { got = std::min<std::size_t> (16, (*bytes)->size()); if (got > 0) std::memcpy (head, (*bytes)->data(), got); }   // an empty buffer's data() may be null
    else
    {
        errno = 0;
        std::ifstream in (file, std::ios::binary);
        if (! in) return fail ("read_error", std::string ("cannot open the file for reading: ") + std::strerror (errno));
        in.read (reinterpret_cast<char*> (head), sizeof head);
        got = (std::size_t) in.gcount();
    }
    if (got == 0) return fail ("empty", "the file is 0 bytes long");
    const std::string sniffed = sniffContainer (head, got);
    std::string key = sniffed.empty() ? std::string (ext) : sniffed;
    if (key == "rf64" || key == "w64" || key == "aiff") key = "wav";
    std::string err;
    if (auto fn = portableDecoderFor (key))
    {
        attempts = "portable " + key + " decoder";
        auto r = bytes && *bytes ? fn (*bytes, nullptr, &err) : fn (nullptr, &file, &err);
        if (r)
        {
            if (! sniffed.empty() && portableDecoderFor (std::string (ext)) != fn && ! isPlatformExtension (ext))
                r->annotateDecoder ("; content is " + sniffed + ", extension ." + std::string (ext));
            return r;
        }
    }
#if defined(__APPLE__)
    // Core Audio is tried for its own formats, and as a fallback only when the content is a
    // recognised container (WAV, RF64, W64, AIFF/AIFC, CAF, MP4) whose codec the portable decoders
    // lack. Unrecognised bytes are not offered to it: it reads almost anything as MP3 and would
    // turn junk into "audio" (SV-R02 malformed corpus).
    const bool container = sniffed == "wav" || sniffed == "rf64" || sniffed == "w64" || sniffed == "aiff" || sniffed == "caf" || sniffed == "m4a";
    std::string appleErr;
    if (container || (sniffed.empty() && isPlatformExtension (ext)))
    {
        attempts += std::string (attempts.empty() ? "" : ", then ") + "Core Audio";
        if (auto r = openAppleFile (file, &appleErr))
        {
            r->annotateDecoder (portableDecoderFor (key) ? " (fallback)" : "");
            return r;
        }
    }
#endif
    OpenFailure f = diagnoseHeader (file);
    if (f.code == "bad_header" && ! err.empty()) f.detail += " (" + err + ")";
#if defined(__APPLE__)
    if (container) f.detail += "; Core Audio could not decode it either";
#endif
    f.attempts = attempts.empty() ? std::string ("none (format not recognised)") : attempts;
    if (failure) *failure = f;
    return nullptr;
}

std::optional<Bytes> readFileBytes (const std::filesystem::path& file, std::uint64_t maxBytes, std::string* error)
{
    std::error_code ec;
    const auto size = std::filesystem::file_size (file, ec);
    if (ec) { if (error) *error = "cannot stat: " + ec.message(); return std::nullopt; }
    if (size > maxBytes) { if (error) *error = "file larger than in-memory limit"; return std::nullopt; }
    errno = 0;
    std::ifstream in (file, std::ios::binary);          // read-only (I-1)
    if (! in) { if (error) *error = std::string ("cannot open for reading") + (errno != 0 ? std::string (": ") + std::strerror (errno) : std::string()); return std::nullopt; }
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
