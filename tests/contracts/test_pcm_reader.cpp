// Contract C1 provider (sv::audio::PcmReader): exact random access, hashes consistent with the scanner.
// Expectations are independent of the decoders: WAV files are written here from integer or float samples
// whose decoded values are known exactly; the FLAC and AIFF fixtures are a known sine (ffmpeg, 16-bit);
// lossy fixtures (MP3, Ogg) have no analytic expectation and are checked against one sequential decode.
// The scanner comparison scans copies into a temporary library and reads sample_files back.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/audio_io/PcmReader.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Hash.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <atomic>
#include <random>
#include <thread>

using namespace svtest;
namespace c = sv::contracts;
using sv::audio::PcmAccessMode;
using sv::audio::PcmReader;

namespace {

using Planar = std::vector<std::vector<float>>;

std::string fileBytes (const fs::path& p)
{
    std::ifstream in (p, std::ios::binary);
    return std::string (std::istreambuf_iterator<char> (in), {});
}
std::string contentHashOf (const fs::path& p)
{
    const auto b = fileBytes (p);
    return c::hashText (sv::xxh3_128 (b.data(), b.size()).hex());
}

/** The canonical PCM hash written out from its definition (sv/contracts/PcmAccess.h). */
std::string pcmHashOf (const Planar& planar, int rate)
{
    sv::Xxh3Stream h;
    const std::string header = "sv-pcm-f32le/1:" + std::to_string (rate) + ":" + std::to_string (planar.size());
    h.update (header.data(), header.size());
    for (std::size_t i = 0; i < planar[0].size(); ++i)
        for (const auto& ch : planar)
        {
            std::uint32_t u;
            std::memcpy (&u, &ch[i], 4);
            const unsigned char le[4] = { (unsigned char) u, (unsigned char) (u >> 8), (unsigned char) (u >> 16), (unsigned char) (u >> 24) };
            h.update (le, 4);
        }
    return c::hashText (h.digest().hex());
}

/** A minimal RIFF/WAVE writer for integer PCM (bits 16 or 24) or 32-bit float, written here so the
    expectations do not come from the decoder under test. */
void writeWavRaw (const fs::path& file, const std::string& data, int rate, int channels, int bits, bool isFloat)
{
    std::string chunks = "fmt ";
    put32 (chunks, 16);
    put16 (chunks, isFloat ? 3 : 1); put16 (chunks, (std::uint16_t) channels); put32 (chunks, (std::uint32_t) rate);
    put32 (chunks, (std::uint32_t) (rate * channels * bits / 8)); put16 (chunks, (std::uint16_t) (channels * bits / 8)); put16 (chunks, (std::uint16_t) bits);
    chunks += "data"; put32 (chunks, (std::uint32_t) data.size()); chunks += data;
    if (data.size() % 2) chunks += '\0';
    std::string out = "RIFF"; put32 (out, (std::uint32_t) (4 + chunks.size())); out += "WAVE"; out += chunks;
    fs::create_directories (file.parent_path());
    std::ofstream (file, std::ios::binary).write (out.data(), (std::streamsize) out.size());
}

/** Integer samples q[frame][channel] written as `bits`-bit PCM; returns the exactly decoded floats
    (q / 2^(bits-1): a power-of-two scale, so the float value is exact). */
Planar writeIntWav (const fs::path& file, std::int64_t frames, int channels, int bits, int rate, std::int64_t (*q) (std::int64_t, int))
{
    std::string data;
    Planar expected ((std::size_t) channels, std::vector<float> ((std::size_t) frames));
    const double scale = std::ldexp (1.0, -(bits - 1));
    for (std::int64_t n = 0; n < frames; ++n)
        for (int ch = 0; ch < channels; ++ch)
        {
            const std::int64_t v = q (n, ch);
            for (int b = 0; b < bits / 8; ++b) data += (char) ((v >> (8 * b)) & 0xff);
            expected[(std::size_t) ch][(std::size_t) n] = (float) ((double) v * scale);
        }
    writeWavRaw (file, data, rate, channels, bits, false);
    return expected;
}

/** Reads `count` frames at `start` through the reader into planar buffers. */
Planar readAt (const c::PcmSource& src, std::int64_t start, std::int64_t count, std::int64_t* got = nullptr)
{
    Planar out ((std::size_t) src.info().channels, std::vector<float> ((std::size_t) std::max<std::int64_t> (count, 0), -9.0f));
    std::vector<float*> ptrs;
    for (auto& ch : out) ptrs.push_back (ch.data());
    auto r = src.read (start, count, ptrs.data());
    REQUIRE (r.ok());
    if (got) *got = *r;
    for (auto& ch : out) ch.resize ((std::size_t) *r);
    return out;
}

/** Random reads (fixed seed) compared bit for bit with the expected frames; includes reads across the
    8192-frame block size, backward jumps, the last frame and reads past the end. */
void checkRandomReads (const c::PcmSource& src, const Planar& expected, int reads = 150)
{
    const std::int64_t frames = (std::int64_t) expected[0].size();
    REQUIRE (src.info().frames == frames);
    std::mt19937 g (12345);
    std::vector<std::pair<std::int64_t, std::int64_t>> plan { { 0, frames }, { frames - 1, 1 }, { frames - 5, 50 }, { 8191, 2 }, { 0, 1 }, { frames, 10 } };
    for (int i = 0; i < reads; ++i)
    {
        const std::int64_t start = std::uniform_int_distribution<std::int64_t> (0, frames) (g);
        const std::int64_t count = std::uniform_int_distribution<std::int64_t> (0, std::min<std::int64_t> (frames, 20000)) (g);
        plan.push_back ({ start, count });
    }
    std::int64_t mismatches = 0;
    for (auto [start, count] : plan)
    {
        std::int64_t got = 0;
        const auto out = readAt (src, start, count, &got);
        CHECK (got == std::min (count, frames - start));
        for (std::size_t ch = 0; ch < expected.size(); ++ch)
            for (std::int64_t k = 0; k < got; ++k)
            {
                const float a = out[ch][(std::size_t) k], b = expected[ch][(std::size_t) (start + k)];
                if (std::memcmp (&a, &b, 4) != 0) ++mismatches;
            }
    }
    CHECK (mismatches == 0);
}

Planar decodeSequential (const fs::path& file)
{
    std::string err;
    auto d = sv::audio::decodeFile (file, &err);
    INFO (err);
    REQUIRE (d);
    Planar p ((std::size_t) d->info.channels, std::vector<float> ((std::size_t) d->frames()));
    for (std::int64_t n = 0; n < d->frames(); ++n)
        for (int ch = 0; ch < d->info.channels; ++ch) p[(std::size_t) ch][(std::size_t) n] = d->samples[(std::size_t) (n * d->info.channels + ch)];
    return p;
}

std::int64_t ramp16 (std::int64_t n, int ch) { return ch == 0 ? ((n * 7919) % 65535) - 32767 : -((n * 104729 + 17) % 32768); }
std::int64_t ramp24 (std::int64_t n, int) { return ((n * 1000003) % 16777215) - 8388607; }

} // namespace

TEST_CASE ("C1 reader: 16-bit stereo WAV, exact frames, both hashes, seek mode", "[contracts][c1][pcm_reader]")
{
    TempDir t;
    const auto file = t.path / "ramp16.wav";
    const std::int64_t frames = 50021;                         // several 8192-frame blocks plus a remainder
    const auto expected = writeIntWav (file, frames, 2, 16, 44100, &ramp16);
    const std::string before = contentHashOf (file);

    auto r = PcmReader::open (file);
    REQUIRE (r.ok());
    const PcmReader& reader = **r;
    CHECK (reader.accessMode() == PcmAccessMode::seek);
    CHECK (reader.info().channels == 2);
    CHECK (reader.info().sampleRate == 44100.0);
    CHECK (reader.info().frames == frames);
    CHECK (reader.info().contentHash == before);
    CHECK (reader.info().pcmHash == pcmHashOf (expected, 44100));
    CHECK (reader.info().decoder.rfind ("dr_wav/", 0) == 0);    // C1 1.2: decoder provenance
    CHECK (reader.sourceFileUtf8() == sv::pathToUtf8 (file));
    checkRandomReads (reader, expected);

    float a[4], b[4];
    float* out[2] = { a, b };
    CHECK (reader.read (frames + 1, 1, out).error().code == "read_range");
    CHECK (reader.read (-1, 1, out).error().code == "read_range");
    CHECK (reader.read (0, -2, out).error().code == "read_range");
    CHECK (contentHashOf (file) == before);                   // the source was not written
}

TEST_CASE ("C1 reader: 24-bit mono and 32-bit float WAV are exact", "[contracts][c1][pcm_reader]")
{
    TempDir t;
    {
        const auto file = t.path / "ramp24.wav";
        const auto expected = writeIntWav (file, 20000, 1, 24, 48000, &ramp24);
        auto r = PcmReader::open (file);
        REQUIRE (r.ok());
        CHECK ((*r)->accessMode() == PcmAccessMode::seek);
        CHECK ((*r)->info().pcmHash == pcmHashOf (expected, 48000));
        checkRandomReads (**r, expected, 60);
    }
    {
        // Float samples, including values a decoder must not touch: overs, a denormal, signed zero.
        const auto file = t.path / "float.wav";
        Planar expected (2, std::vector<float> (12000));
        std::string data;
        for (std::size_t n = 0; n < 12000; ++n)
            for (std::size_t ch = 0; ch < 2; ++ch)
            {
                float v = (float) (1.7 * std::sin (0.013 * (double) n + (double) ch));
                if (n == 5) v = ch ? 1e-40f : -0.0f;
                expected[ch][n] = v;
                std::uint32_t u; std::memcpy (&u, &v, 4);
                put32 (data, u);
            }
        writeWavRaw (file, data, 96000, 2, 32, true);
        auto r = PcmReader::open (file);
        REQUIRE (r.ok());
        CHECK ((*r)->info().pcmHash == pcmHashOf (expected, 96000));
        checkRandomReads (**r, expected, 60);
    }
}

TEST_CASE ("C1 reader: the FLAC and AIFF fixtures are the known 16-bit sine, read with exact seeks", "[contracts][c1][pcm_reader]")
{
    const auto dir = sourceDir() / "tests" / "fixtures" / "encoded";
    for (const char* name : { "tone440.flac", "tone440.aiff" })
    {
        INFO (name);
        const std::string before = contentHashOf (dir / name);
        auto r = PcmReader::open (dir / name);
        REQUIRE (r.ok());
        const auto& reader = **r;
        CHECK (reader.accessMode() == PcmAccessMode::seek);
        REQUIRE (reader.info().frames == 22050);
        REQUIRE (reader.info().channels == 2);
        // ffmpeg's aevalsrc 0.5*sin(2*pi*440*t) at 44.1 kHz, stored as 16-bit: every decoded sample is
        // within one quantisation step of the sine, and the channels are identical.
        const auto all = readAt (reader, 0, 22050);
        double worst = 0;
        for (std::size_t n = 0; n < 22050; ++n)
        {
            const double want = 0.5 * std::sin (2 * pi * 440.0 * (double) n / 44100.0);
            worst = std::max (worst, std::abs ((double) all[0][n] - want));
            REQUIRE (all[0][n] == all[1][n]);
            REQUIRE (std::fmod (std::abs ((double) all[0][n]) * 32768.0, 1.0) == 0.0);   // a 16-bit value
        }
        CHECK (worst <= 1.0 / 32768.0);
        CHECK (reader.info().pcmHash == pcmHashOf (all, 44100));
        CHECK (reader.info().decoder.rfind (std::string (name).ends_with (".flac") ? "dr_flac/" : "dr_wav/", 0) == 0);   // C1 1.2
        checkRandomReads (reader, decodeSequential (dir / name), 80);
        CHECK (contentHashOf (dir / name) == before);         // the fixture was not written
    }
}

TEST_CASE ("C1 reader: lossy files in memory and restart modes match one sequential decode", "[contracts][c1][pcm_reader]")
{
    const auto dir = sourceDir() / "tests" / "fixtures" / "encoded";
    for (const char* name : { "tone440.mp3", "tone440.ogg" })
    {
        INFO (name);
        const std::string before = contentHashOf (dir / name);
        const auto expected = decodeSequential (dir / name);
        const int rate = 44100;
        {
            auto r = PcmReader::open (dir / name);
            REQUIRE (r.ok());
            CHECK ((*r)->accessMode() == PcmAccessMode::memory);
            CHECK ((*r)->info().pcmHash == pcmHashOf (expected, rate));
            CHECK ((*r)->info().contentHash == before);
            checkRandomReads (**r, expected, 80);
        }
        {
            sv::audio::PcmReaderOptions small;
            small.memoryBudgetBytes = 0;                         // forces the restart fallback
            auto r = PcmReader::open (dir / name, small);
            REQUIRE (r.ok());
            CHECK ((*r)->accessMode() == PcmAccessMode::restart);
            CHECK ((*r)->info().pcmHash == pcmHashOf (expected, rate));
            checkRandomReads (**r, expected, 40);
        }
        CHECK (contentHashOf (dir / name) == before);
    }
}

TEST_CASE ("C1 reader: hashes and lengths equal the scanner's for the same files", "[contracts][c1][pcm_reader][scan]")
{
    TempDir t;
    const auto root = t.path / "Library";
    writeIntWav (root / "ramp16.wav", 30001, 2, 16, 44100, &ramp16);
    writeIntWav (root / "ramp24.wav", 9000, 1, 24, 48000, &ramp24);
    WavOptions asFloat;
    asFloat.bits = 32;
    asFloat.isFloat = true;
    writeWav (root / "sine_float.wav", sine (220, 0.8, 0.3, 32000, 2), 32000, 2, asFloat);
    const auto fixtures = sourceDir() / "tests" / "fixtures" / "encoded";
    std::map<std::string, std::string> fixtureHashes;
    for (const char* name : { "tone440.flac", "tone440.aiff", "tone440.mp3", "tone440.ogg" })
    {
        fixtureHashes[name] = contentHashOf (fixtures / name);
        fs::copy_file (fixtures / name, root / name);          // a copy: the fixture itself is only read
    }
    const auto dbFile = t.path / "lib.sqlite";
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        sv::library::registerLibrary (*db, root);
        sv::library::Scanner s (dbFile);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
    }
    auto db = sv::db::openLibraryDatabase (dbFile);
    auto st = db->prepare ("SELECT filename, content_hash, audio_hash, frames, sample_rate, channels, status FROM sample_files ORDER BY filename");
    int rows = 0;
    while (st.step())
    {
        const std::string name = st.text (0);
        INFO (name);
        REQUIRE (st.text (6) == "analysed");
        const auto content = st.blob (1), audio = st.blob (2);
        REQUIRE (content.size() == 16);
        REQUIRE (audio.size() == 16);
        auto r = PcmReader::open (root / name);
        REQUIRE (r.ok());
        const auto& info = (*r)->info();
        CHECK (info.contentHash == c::hashText (sv::toHex (content.data(), 16)));
        CHECK (info.pcmHash == c::hashText (sv::toHex (audio.data(), 16)));
        CHECK (info.frames == st.int64 (3));
        CHECK (info.sampleRate == (double) st.int64 (4));
        CHECK (info.channels == (int) st.int64 (5));
        ++rows;
    }
    CHECK (rows == 7);
    for (auto& [name, hash] : fixtureHashes) CHECK (contentHashOf (fixtures / name) == hash);
}

TEST_CASE ("C1 reader: a file changed after open is refused, except by a reader holding it in memory", "[contracts][c1][pcm_reader]")
{
    TempDir t;
    const auto wav = t.path / "changes.wav";                   // generated here; not a library file
    writeIntWav (wav, 10000, 1, 16, 44100, &ramp16);
    const auto mp3 = t.path / "changes.mp3";
    fs::copy_file (sourceDir() / "tests" / "fixtures" / "encoded" / "tone440.mp3", mp3);

    auto seekReader = PcmReader::open (wav);
    auto memReader = PcmReader::open (mp3);
    sv::audio::PcmReaderOptions small;
    small.memoryBudgetBytes = 0;
    auto restartReader = PcmReader::open (mp3, small);
    REQUIRE (seekReader.ok()); REQUIRE (memReader.ok()); REQUIRE (restartReader.ok());
    const auto memBefore = readAt (**memReader, 0, (*memReader)->info().frames);
    const auto seekBefore = readAt (**seekReader, 0, (*seekReader)->info().frames);
    const auto restartBefore = readAt (**restartReader, 0, (*restartReader)->info().frames);
    const auto wavSize = fs::file_size (wav), mp3Size = fs::file_size (mp3);

    std::ofstream (wav, std::ios::binary | std::ios::app).write ("JUNKJUNK", 8);
    std::ofstream (mp3, std::ios::binary | std::ios::app).write ("JUNKJUNK", 8);
    const bool wavChanged = fs::file_size (wav) != wavSize, mp3Changed = fs::file_size (mp3) != mp3Size;
    float buf[16];
    float* out[2] = { buf, buf };
    auto seekRead = (*seekReader)->read (0, 4, out);
    auto restartRead = (*restartReader)->read (0, 4, out);
#if defined(_WIN32)
    // On Windows the decoders (dr_wav, dr_mp3) open files with _wfopen_s, which shares no access: while a
    // seek or restart reader holds the file, the system refuses every other writer, so the file cannot
    // change under the reader. The appends above fail, and the readers keep returning the original frames.
    INFO ("Windows: a file held by a reader cannot be written by anyone else");
    REQUIRE_FALSE (wavChanged);
    REQUIRE_FALSE (mp3Changed);
    REQUIRE (seekRead.ok());
    REQUIRE (restartRead.ok());
    CHECK (readAt (**seekReader, 0, (*seekReader)->info().frames) == seekBefore);
    CHECK (readAt (**restartReader, 0, (*restartReader)->info().frames) == restartBefore);
#else
    // macOS and Linux let another writer change the file; the next read must notice and refuse.
    REQUIRE (wavChanged);
    REQUIRE (mp3Changed);
    REQUIRE_FALSE (seekRead.ok());
    CHECK (seekRead.error().code == "source_changed");
    REQUIRE_FALSE (restartRead.ok());
    CHECK (restartRead.error().code == "source_changed");
    (void) seekBefore; (void) restartBefore;
#endif
    // Memory mode never reads the file again: it still returns exactly the frames its pcmHash describes.
    CHECK (readAt (**memReader, 0, (*memReader)->info().frames) == memBefore);
}

TEST_CASE ("C1 reader: concurrent reads from two threads on one reader are exact", "[contracts][c1][pcm_reader]")
{
    TempDir t;
    const auto file = t.path / "ramp16.wav";
    const auto expected = writeIntWav (file, 40000, 2, 16, 44100, &ramp16);
    auto r = PcmReader::open (file);
    REQUIRE (r.ok());
    const PcmReader& reader = **r;
    std::atomic<std::int64_t> bad { 0 }, failed { 0 };
    auto work = [&] (unsigned seed)
    {
        std::mt19937 g (seed);
        std::vector<float> a (4096), b (4096);
        float* out[2] = { a.data(), b.data() };
        for (int i = 0; i < 200; ++i)
        {
            const std::int64_t start = std::uniform_int_distribution<std::int64_t> (0, 40000 - 4096) (g);
            auto got = reader.read (start, 4096, out);
            if (! got || *got != 4096) { ++failed; continue; }
            for (std::size_t k = 0; k < 4096; ++k)
                if (a[k] != expected[0][(std::size_t) start + k] || b[k] != expected[1][(std::size_t) start + k]) ++bad;
        }
    };
    std::thread t1 (work, 1u), t2 (work, 2u);
    t1.join(); t2.join();
    CHECK (failed == 0);
    CHECK (bad == 0);
}

TEST_CASE ("C1 reader: open failures carry the scanner's error codes", "[contracts][c1][pcm_reader]")
{
    TempDir t;
    CHECK (PcmReader::open (t.path / "missing.wav").error().code == "read_error");
    std::ofstream (t.path / "empty.wav").close();
    CHECK (PcmReader::open (t.path / "empty.wav").error().code == "empty");
    std::ofstream (t.path / "notes.wav") << "these are not audio samples, just text";
    CHECK (PcmReader::open (t.path / "notes.wav").error().code == "not_audio");
}
