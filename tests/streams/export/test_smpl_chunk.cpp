// Stream F's own smpl writer for fixtures (SmplChunk.h), read back by a reader that shares no code with it
// (Python's struct module, written inline here), and by Python's wave for the audio.
#include "ExportTestSupport.h"
#include "SmplChunk.h"
#include "SmplReader.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>

using namespace svtest::exp;

TEST_CASE ("own smpl writer: a root note with or without a loop, read back independently", "[export][smpl]")
{
    svtest::TempDir tmp;
    const auto audio = svtest::sine (440, 0.5, 0.5, 44100);
    svtest::WavOptions o;
    o.bits = 24;
    o.smplRoot = 99;   // ignored: the shared writer must not add its own chunk
    writeWavWithSmpl (tmp.path / "root.wav", audio, 44100, 1, o, 36, std::nullopt);
    writeWavWithSmpl (tmp.path / "loop.wav", audio, 44100, 1, o, 48, SmplLoop { 100, 999 });
    const auto root = readSmpl (tmp.path / "root.wav", tmp.path / "root.txt");
    const auto loop = readSmpl (tmp.path / "loop.wav", tmp.path / "loop.txt");
    if (root == "python missing") SKIP ("python3 was not found when configuring; the independent read-back did not run");
    CHECK (root == "36 0");
    CHECK (loop == "48 1 100 999");
    // The audio itself is the shared writer's: same samples as a file written without smpl.
    svtest::writeWav (tmp.path / "plain.wav", audio, 44100, 1, [] { svtest::WavOptions p; p.bits = 24; return p; }());
    const auto plain = readBytes (tmp.path / "plain.wav"), withRoot = readBytes (tmp.path / "root.wav");
    CHECK (withRoot.size() == plain.size() + 8 + 36);
    CHECK (withRoot.substr (withRoot.size() - (plain.size() - 36)) == plain.substr (36));   // fmt chunk end onwards: data unchanged
}
