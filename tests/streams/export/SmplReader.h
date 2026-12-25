#pragma once
// Stream F's independent smpl reader (Python's struct and wave modules, written inline): shares no code with
// the application's writer or reader, nor with the fixtures' writer (SmplChunk.h).
#include "ExportTestSupport.h"
#include "RunProgram.h"

namespace svtest::exp {

/** Runs Python to read the smpl chunk; prints "<root> <loops> [<start> <end>]" and checks wave reads the
 *  audio. Returns the printed line, or "python missing". */
inline std::string readSmpl (const fs::path& file, const fs::path& out)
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
    if (runProgram ({ python, "-I", sv::pathToUtf8 (scriptFile), sv::pathToUtf8 (file), sv::pathToUtf8 (out) }) != 0) return "python failed";
    return readBytes (out);
}

/** The same walk, for files that may have no smpl chunk: "<root> <product> <pitch fraction> <loops> [<type>
 *  <first> <last>] frames <n> after <chunk before smpl>", or "none". Checks the chunk sizes, one smpl at most, the
 *  sample period against the file's rate, and that each loop lies inside the audio. */
inline std::string readSmplFully (const fs::path& file, const fs::path& out)
{
    const std::string python = SV_PYTHON3;
    if (python.empty()) return "python missing";
    const std::string script = R"PY(
import struct, sys, wave
data = open(sys.argv[1], 'rb').read()
assert data[:4] == b'RIFF' and data[8:12] == b'WAVE' and struct.unpack('<I', data[4:8])[0] + 8 == len(data)
pos, chunks = 12, []
while pos < len(data):
    cid, size = data[pos:pos+4], struct.unpack('<I', data[pos+4:pos+8])[0]
    assert pos + 8 + size <= len(data)
    chunks.append((cid, data[pos+8:pos+8+size]))
    pos += 8 + size + (size & 1)
assert pos == len(data)
smpl = [i for i, c in enumerate(chunks) if c[0] == b'smpl']
assert len(smpl) <= 1
with wave.open(sys.argv[1]) as w: frames, rate = w.getnframes(), w.getframerate()
if not smpl: text = 'none'
else:
    c = chunks[smpl[0]][1]
    f = struct.unpack('<9I', c[:36])
    assert len(c) == 36 + 24 * f[7] and f[0] == 0 and f[8] == 0 and abs(f[2] - 1e9 / rate) <= 0.5
    words = [str(f[3]), struct.pack('<I', f[1]).decode() if f[1] else '0', str(f[4]), str(f[7])]
    for i in range(f[7]):
        l = struct.unpack('<6I', c[36+24*i:60+24*i])
        assert l[2] <= l[3] < frames and l[4] == 0
        words += [str(l[1]), str(l[2]), str(l[3])] + (['times', str(l[5])] if l[5] else [])
    text = ' '.join(words + ['frames', str(frames), 'after', chunks[smpl[0]-1][0].decode()])
open(sys.argv[2], 'w').write(text)
)PY";
    const auto scriptFile = out.parent_path() / "read_smpl_fully.py";
    std::ofstream (scriptFile) << script;
    if (runProgram ({ python, "-I", sv::pathToUtf8 (scriptFile), sv::pathToUtf8 (file), sv::pathToUtf8 (out) }) != 0) return "python failed";
    return readBytes (out);
}

} // namespace svtest::exp
