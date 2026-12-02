// Stream F's own smpl writer for fixtures (SmplChunk.h), read back by a reader that shares no code with it
// (Python's struct module, written inline here), and by Python's wave for the audio.
#include "ExportTestSupport.h"
#include "SmplChunk.h"

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>

using namespace svtest::exp;

namespace {

/** Runs Python to read the smpl chunk; prints "<root> <loops> [<start> <end>]" and checks wave reads the
 *  audio. Returns the printed line, or "python missing". */
std::string readSmpl (const fs::path& file, const fs::path& out)
{
    const std::string python = SV_PYTHON3;
    if (python.empty()) return "python missing";
    const std::string script =
        "import struct, sys, wave\n"
        "data = open(sys.argv[1], 'rb').read()\n"
        "assert data[:4] == b'RIFF' and data[8:12] == b'WAVE' and struct.unpack('<I', data[4:8])[0] + 8 == len(data)\n"
        "pos, found = 12, None\n"
        "while pos + 8 <= len(data):\n"
        "    cid, size = data[pos:pos+4], struct.unpack('<I', data[pos+4:pos+8])[0]\n"
        "    if cid == b'smpl': found = data[pos+8:pos+8+size]\n"
        "    pos += 8 + size + (size & 1)\n"
        "f = struct.unpack('<9I', found[:36])\n"
        "words = [str(f[3]), str(f[7])]\n"
        "for i in range(f[7]):\n"
        "    l = struct.unpack('<6I', found[36+24*i:60+24*i]); words += [str(l[2]), str(l[3])]\n"
        "assert len(found) == 36 + 24 * f[7]\n"
        "with wave.open(sys.argv[1]) as w: assert w.getnframes() > 0\n"
        "open(sys.argv[2], 'w').write(' '.join(words))\n";
    const auto scriptFile = out.parent_path() / "read_smpl.py";
    std::ofstream (scriptFile) << script;
    const std::string cmd = "\"" + python + "\" -I \"" + sv::pathToUtf8 (scriptFile) + "\" \"" + sv::pathToUtf8 (file) + "\" \"" + sv::pathToUtf8 (out) + "\"";
    if (std::system (cmd.c_str()) != 0) return "python failed";
    return readBytes (out);
}

} // namespace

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
