// Contract C1 provider: exact, random-access PCM (see PcmReader.h).
#include "sv/audio_io/PcmReader.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <bit>
#include <fstream>
#include <mutex>
#include <vector>

static_assert (std::endian::native == std::endian::little, "the canonical PCM hash assumes little-endian floats");

namespace sv::audio {

namespace fs = std::filesystem;

namespace {

constexpr std::int64_t blockFrames = 8192;   // as the scanner

/** Size and modification time: what tells a reader that its file changed since open. */
struct FileStamp
{
    std::uintmax_t size = 0;
    fs::file_time_type::rep mtime = 0;
    bool ok = false;
    bool operator== (const FileStamp&) const = default;
};

FileStamp stampOf (const fs::path& file)
{
    FileStamp s;
    std::error_code e1, e2;
    s.size = fs::file_size (file, e1);
    const auto t = fs::last_write_time (file, e2);
    if (e1 || e2) return {};
    s.mtime = t.time_since_epoch().count();
    s.ok = true;
    return s;
}

std::string extensionOf (const fs::path& file)
{
    return toLower (pathToUtf8 (file.extension()).substr (file.has_extension() ? 1 : 0));
}

/** Reads exactly `frames` interleaved frames unless the decoder ends first; returns frames read. */
std::int64_t readFully (AudioReader& r, float* interleaved, std::int64_t frames, int channels)
{
    std::int64_t total = 0;
    while (total < frames)
    {
        const std::int64_t got = r.read (interleaved + total * channels, frames - total);
        if (got <= 0) break;
        total += got;
    }
    return total;
}

} // namespace

struct PcmReader::State
{
    fs::path file;
    contracts::PcmInfo info;
    AudioInfo audio;
    PcmAccessMode mode = PcmAccessMode::restart;
    FileStamp stamp;

    std::mutex lock;                              // guards everything below
    std::unique_ptr<AudioReader> decoder;         // seek and restart modes
    std::int64_t cursor = 0;                      // the decoder's position, in frames (restart mode)
    std::vector<std::vector<float>> memory;       // memory mode: planar
    std::vector<float> scratch;                   // interleaved block

    Result<void> reopen()
    {
        if (stampOf (file) != stamp) return Error { contracts::pcmErrorSourceChanged, "the file changed since it was opened: " + pathToUtf8 (file) };
        OpenFailure f;
        decoder = openRobust (file, nullptr, extensionOf (file), &f);
        if (! decoder) return Error { contracts::pcmErrorRead, "could not open the file again: " + f.code + ": " + f.detail };
        cursor = 0;
        return {};
    }

    /** Decodes and discards frames until the decoder is at `target` (restart mode). */
    Result<void> skipTo (std::int64_t target)
    {
        const int ch = info.channels;
        while (cursor < target)
        {
            const std::int64_t want = std::min (blockFrames, target - cursor);
            const std::int64_t got = readFully (*decoder, scratch.data(), want, ch);
            cursor += got;
            if (got < want) return Error { contracts::pcmErrorRead, "the decoder ended before frame " + std::to_string (target) + " (it decoded " + std::to_string (info.frames) + " frames at open)" };
        }
        return {};
    }

    Result<std::int64_t> readFromDecoder (std::int64_t start, std::int64_t n, float* const* out)
    {
        const int ch = info.channels;
        if (stampOf (file) != stamp) return Error { contracts::pcmErrorSourceChanged, "the file changed since it was opened: " + pathToUtf8 (file) };
        if (mode == PcmAccessMode::seek)
        {
            if (decoder->seek (start)) cursor = start;
            else { mode = PcmAccessMode::restart; cursor = info.frames + 1; }   // never trust the position again
        }
        if (mode == PcmAccessMode::restart)
        {
            if (start < cursor) { auto r = reopen(); if (! r) return r.error(); }
            if (auto r = skipTo (start); ! r) return r.error();
        }
        std::int64_t done = 0;
        while (done < n)
        {
            const std::int64_t want = std::min (blockFrames, n - done);
            const std::int64_t got = readFully (*decoder, scratch.data(), want, ch);
            for (std::int64_t i = 0; i < got; ++i)
                for (int c = 0; c < ch; ++c) out[c][done + i] = scratch[(std::size_t) (i * ch + c)];
            done += got;
            cursor += got;
            if (got < want)
                return Error { contracts::pcmErrorRead, "the decoder returned " + std::to_string (start + done) + " frames, not the "
                                                        + std::to_string (info.frames) + " it decoded at open" };
        }
        return n;
    }
};

PcmReader::PcmReader() : s (std::make_unique<State>()) {}
PcmReader::~PcmReader() = default;

const contracts::PcmInfo& PcmReader::info() const { return s->info; }
std::string PcmReader::sourceFileUtf8() const { return pathToUtf8 (s->file); }
const AudioInfo& PcmReader::decoderInfo() const { return s->audio; }
const fs::path& PcmReader::file() const { return s->file; }
PcmAccessMode PcmReader::accessMode() const { std::lock_guard g (s->lock); return s->mode; }

Result<std::unique_ptr<PcmReader>> PcmReader::open (const fs::path& file, const PcmReaderOptions& options)
{
    std::unique_ptr<PcmReader> reader (new PcmReader());
    State& st = *reader->s;
    st.file = file;
    // A cloud placeholder must not be read: reading would download it (SV-R14).
    if (isCloudPlaceholder (file))
        return Error { "cloud_placeholder", "stored in the cloud and not downloaded to this Mac; download it in Finder first" };
    st.stamp = stampOf (file);
    if (! st.stamp.ok) return Error { "read_error", "cannot read the file's size and modification time: " + pathToUtf8 (file) };

    // contentHash: the file's bytes, streamed (read-only).
    {
        std::ifstream in (file, std::ios::binary);
        if (! in) return Error { "read_error", "cannot open the file for reading: " + pathToUtf8 (file) };
        Xxh3Stream h;
        std::vector<char> buf (1 << 20);
        std::uintmax_t total = 0;
        while (in)
        {
            in.read (buf.data(), (std::streamsize) buf.size());
            if (in.gcount() > 0) { h.update (buf.data(), (std::size_t) in.gcount()); total += (std::uintmax_t) in.gcount(); }
        }
        if (in.bad() || total != st.stamp.size) return Error { "read_error", "the file could not be read to its end: " + pathToUtf8 (file) };
        st.info.contentHash = contracts::hashText (h.digest().hex());
    }

    // pcmHash and frames: one full decode, exactly as the scanner does it.
    OpenFailure failure;
    auto dec = openRobust (file, nullptr, extensionOf (file), &failure);
    if (! dec) return Error { failure.code.empty() ? std::string ("decode_error") : failure.code, failure.detail };
    st.audio = dec->info();
    const int ch = st.audio.channels;
    if (st.audio.sampleRate < 1000 || st.audio.sampleRate > 768000 || ch <= 0 || ch > options.maxChannels)
        return Error { "bad_format", "implausible format: " + std::to_string (ch) + " channels at " + std::to_string (st.audio.sampleRate) + " Hz" };
    const auto frameLimit = (std::int64_t) (options.maxDurationSeconds * st.audio.sampleRate);
    const auto plausibleFrames = (std::int64_t) ((double) std::max<std::uintmax_t> (st.stamp.size, 1) * 256.0 / ch) + (std::int64_t) st.audio.sampleRate * 10;

    Xxh3Stream pcm;
    const std::string header = std::string (contracts::pcmHashMethod) + ":" + std::to_string (st.audio.sampleRate) + ":" + std::to_string (ch);
    pcm.update (header.data(), header.size());
    const bool exactSeek = dec->seeksExactly();
    bool keep = ! exactSeek;                       // memory mode while the decoded PCM fits the budget
    if (keep) st.memory.assign ((std::size_t) ch, {});
    st.scratch.resize ((std::size_t) (blockFrames * ch));
    std::int64_t frames = 0;
    for (;;)
    {
        const std::int64_t got = dec->read (st.scratch.data(), blockFrames);
        if (got <= 0) break;
        pcm.update (st.scratch.data(), (std::size_t) got * (std::size_t) ch * sizeof (float));
        frames += got;
        if (frames > frameLimit)
            return Error { "too_long", "longer than the " + std::to_string ((int) (options.maxDurationSeconds / 3600)) + "-hour limit" };
        if (frames > plausibleFrames)
            return Error { "decode_error", "the decoder produced more audio than a file of this size can hold (malformed stream)" };
        if (keep && (std::uint64_t) frames * (std::uint64_t) ch * sizeof (float) > options.memoryBudgetBytes)
        {
            keep = false;
            std::vector<std::vector<float>>().swap (st.memory);
        }
        if (keep)
            for (int c = 0; c < ch; ++c)
            {
                auto& dst = st.memory[(std::size_t) c];
                for (std::int64_t i = 0; i < got; ++i) dst.push_back (st.scratch[(std::size_t) (i * ch + c)]);
            }
    }
    if (frames == 0) return Error { "empty", "no audio frames" };
    if (stampOf (file) != st.stamp) return Error { "source_changed", "the file changed while it was being opened: " + pathToUtf8 (file) };

    st.info.channels = ch;
    st.info.sampleRate = (double) st.audio.sampleRate;
    st.info.frames = frames;
    st.info.pcmHash = contracts::hashText (pcm.digest().hex());
    st.info.decoder = st.audio.decoder;   // C1 1.2: decoder provenance

    if (exactSeek && dec->seek (0)) { st.mode = PcmAccessMode::seek; st.decoder = std::move (dec); st.cursor = 0; }
    else if (keep) { st.mode = PcmAccessMode::memory; st.decoder.reset(); }
    else { st.mode = PcmAccessMode::restart; st.decoder = std::move (dec); st.cursor = frames; }   // at the end; the first read reopens
    if (st.mode == PcmAccessMode::memory)
        for (auto& c : st.memory) c.shrink_to_fit();
    return reader;
}

Result<std::int64_t> PcmReader::read (std::int64_t start, std::int64_t count, float* const* channels) const
{
    const auto& info = s->info;
    if (start < 0 || count < 0 || start > info.frames)
        return Error { contracts::pcmErrorReadRange, "frames [" + std::to_string (start) + ", +" + std::to_string (count) + ") outside [0, "
                                                     + std::to_string (info.frames) + "]" };
    const std::int64_t n = std::min (count, info.frames - start);
    if (n == 0) return std::int64_t { 0 };
    std::lock_guard g (s->lock);
    if (s->mode == PcmAccessMode::memory)
    {
        for (int c = 0; c < info.channels; ++c)
            std::copy_n (s->memory[(std::size_t) c].data() + start, n, channels[c]);
        return n;
    }
    return s->readFromDecoder (start, n, channels);
}

} // namespace sv::audio
