#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestSupport.h"
#include "sv/audio_io/AudioReader.h"
#include "sv/audio_io/Peaks.h"
#include <cmath>

using Catch::Matchers::WithinAbs;
using namespace svtest;

static double peakOf (const std::vector<float>& v) { double p = 0; for (float x : v) p = std::max (p, (double) std::abs (x)); return p; }

TEST_CASE ("WAV decoding is sample-accurate for 16, 24, 32-bit int and 32-bit float", "[audio_io]")
{
    TempDir t;
    const auto src = sine (1000, 0.5, 0.25, 48000, 2);
    for (auto [bits, isFloat, tol] : { std::tuple { 16, false, 1.0 / 32767 }, { 24, false, 1.0 / 8388607 }, { 32, false, 1e-7 }, { 32, true, 0.0 } })
    {
        const auto file = t.path / ("t" + std::to_string (bits) + (isFloat ? "f" : "i") + ".wav");
        WavOptions o; o.bits = bits; o.isFloat = isFloat;
        writeWav (file, src, 48000, 2, o);
        std::string err;
        auto d = sv::audio::decodeFile (file, &err);
        REQUIRE (d);
        CHECK (d->info.sampleRate == 48000);
        CHECK (d->info.channels == 2);
        CHECK (d->info.bitDepth == bits);
        CHECK (d->info.isFloat == isFloat);
        CHECK (d->frames() == 12000);
        REQUIRE (d->samples.size() == src.size());
        double worst = 0;
        for (std::size_t i = 0; i < src.size(); ++i) worst = std::max (worst, (double) std::abs (d->samples[i] - src[i]));
        CHECK (worst <= tol + 1e-9);
    }
}

TEST_CASE ("Embedded root note, loop and tempo are read from smpl and acid chunks", "[audio_io]")
{
    TempDir t;
    WavOptions r; r.bits = 24; r.smplRoot = 30;
    writeWav (t.path / "reese.wav", sine (46.25, 0.5, 0.2, 44100), 44100, 1, r);
    WavOptions l; l.acidTempo = 170.0f; l.acidRoot = 42;
    writeWav (t.path / "loop.wav", sine (100, 0.5, 0.2, 44100), 44100, 1, l);
    std::string err;
    auto a = sv::audio::openFile (t.path / "reese.wav", &err);
    REQUIRE (a);
    CHECK (a->info().embeddedRootMidi == 30);
    CHECK (a->info().embeddedLoopJson == std::optional<std::string> ("[{\"start\":100,\"end\":999}]"));
    auto b = sv::audio::openFile (t.path / "loop.wav", &err);
    REQUIRE (b);
    CHECK (b->info().embeddedRootMidi == 42);
    REQUIRE (b->info().embeddedBpm);
    CHECK_THAT (*b->info().embeddedBpm, WithinAbs (170.0, 1e-4));
    CHECK (b->info().embeddedOneShot == false);
}

TEST_CASE ("Encoded fixtures decode on every platform (FLAC, MP3, Ogg, AIFF)", "[audio_io]")
{
    const auto dir = sourceDir() / "tests" / "fixtures" / "encoded";
    for (const char* name : { "tone440.flac", "tone440.mp3", "tone440.ogg", "tone440.aiff" })
    {
        INFO (name);
        std::string err;
        auto d = sv::audio::decodeFile (dir / name, &err);
        REQUIRE (d);
        CHECK (d->info.sampleRate == 44100);
        CHECK (d->info.channels == 2);
        // Lossy codecs add encoder delay and padding; lossless ones must be exact in length.
        const bool lossless = std::string (name).find (".mp3") == std::string::npos && std::string (name).find (".ogg") == std::string::npos;
        if (lossless) CHECK (d->frames() == 22050);
        else CHECK (std::abs (d->frames() - 22050) < 3000);
        CHECK_THAT (peakOf (d->samples), WithinAbs (0.5, lossless ? 0.001 : 0.05));
    }
}

#if defined(__APPLE__)
TEST_CASE ("Core Audio decodes AAC, ALAC and CAF on macOS", "[audio_io][macos]")
{
    const auto dir = sourceDir() / "tests" / "fixtures" / "encoded";
    for (const char* name : { "tone440_aac.m4a", "tone440_alac.m4a", "tone440.caf" })
    {
        INFO (name);
        std::string err;
        auto d = sv::audio::decodeFile (dir / name, &err);
        INFO (err);
        REQUIRE (d);
        CHECK (d->info.channels == 2);
        CHECK_THAT (peakOf (d->samples), WithinAbs (0.5, 0.05));
    }
}
#endif

TEST_CASE ("Supported extensions match the specification's initial list on macOS", "[audio_io]")
{
    for (const char* e : { "wav", "aiff", "aif", "flac", "mp3", "ogg" }) CHECK (sv::audio::isSupportedExtension (e));
#if defined(__APPLE__)
    for (const char* e : { "aac", "m4a", "caf" }) CHECK (sv::audio::isSupportedExtension (e));
#endif
    CHECK_FALSE (sv::audio::isSupportedExtension ("txt"));
}

TEST_CASE ("Corrupt and truncated files fail cleanly", "[audio_io]")
{
    TempDir t;
    { std::ofstream (t.path / "junk.wav", std::ios::binary) << "RIFF\x10\0\0\0WAVEjunkjunk"; }
    { std::ofstream (t.path / "empty.flac", std::ios::binary); }
    std::string err;
    CHECK_FALSE (sv::audio::decodeFile (t.path / "junk.wav", &err));
    CHECK_FALSE (err.empty());
    CHECK_FALSE (sv::audio::decodeFile (t.path / "empty.flac", &err));
    CHECK_FALSE (sv::audio::decodeFile (t.path / "missing.wav", &err));
}

// An empty file read into memory (the scanner reads small files whole) is opened without undefined
// behaviour. Opening copied the first bytes with memcpy from the buffer's data(), which an empty vector
// may leave null; memcpy from null is undefined even for 0 bytes. UBSan reported it at Readers.cpp:594
// during the [discovery] tests (SV-R44 closeout). Under -DSV_SANITIZE=ON with
// UBSAN_OPTIONS=halt_on_error=1 this test stopped the process before the correction; in other builds it
// checks the outcome.
TEST_CASE ("An empty file read into memory is reported as empty, with no undefined behaviour (UBSan)", "[audio_io][discovery]")
{
    TempDir t;
    { std::ofstream (t.path / "Empty.wav", std::ios::binary); }
    std::string err;
    const auto bytes = sv::audio::readFileBytes (t.path / "Empty.wav", 1u << 20, &err);
    REQUIRE (bytes);
    REQUIRE (*bytes);
    CHECK ((*bytes)->empty());
    sv::audio::OpenFailure failure;
    CHECK (sv::audio::openRobust (t.path / "Empty.wav", &*bytes, "wav", &failure) == nullptr);
    CHECK (failure.code == "empty");
    // An empty buffer of the caller's own, as any caller may pass.
    const sv::audio::Bytes none = std::make_shared<const std::vector<std::uint8_t>>();
    sv::audio::OpenFailure f2;
    CHECK (sv::audio::openRobust (t.path / "Empty.wav", &none, "wav", &f2) == nullptr);
    CHECK (f2.code == "empty");
}

TEST_CASE ("Overview peaks follow the envelope and round-trip through encoding", "[audio_io][peaks]")
{
    // First half silent, second half a full-scale sine: columns 0..511 ~0, 512..1023 ~±127.
    auto v = silence (0.5, 48000);
    append (v, sine (220, 1.0, 0.5, 48000));
    sv::audio::PeakBuilder pb (1);
    for (std::size_t off = 0; off < v.size(); off += 1000) pb.add (v.data() + off, (std::int64_t) std::min<std::size_t> (1000, v.size() - off));
    const auto p = pb.finish (1024);
    REQUIRE (p.columns() == 1024);
    CHECK (p.maxv[100] == 0);
    CHECK (p.minv[100] == 0);
    CHECK (p.maxv[900] >= 120);
    CHECK (p.minv[900] <= -120);
    const auto enc = p.encode();
    const auto back = sv::audio::OverviewPeaks::decode (enc.data(), enc.size());
    CHECK (back.maxv == p.maxv);
    CHECK (back.minv == p.minv);
    // Fewer samples than columns still yields a full overview.
    sv::audio::PeakBuilder tiny (2);
    const auto s = sine (1000, 0.5, 0.001, 48000, 2);
    tiny.add (s.data(), 48);
    CHECK (tiny.finish (1024).columns() == 1024);
}
