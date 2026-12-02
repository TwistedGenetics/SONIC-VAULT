#!/usr/bin/env python3
"""Fault models for the Windows PNG failure (run 46814131472): which wrong behaviour of the inflater gives
exactly what MSVC gave? Builds the decoder of a given revision several times, each with one injected fault,
plus the decoder in the working tree unchanged, and decodes the PNG fixtures and the multi-block zlib stream
of make_zlib_multiblock.py with each build. Evidence only; not part of ctest.

Windows gave: grey8-huffman-avg.png and rgba8-dynamic-allfilters.png (dynamic Huffman) -> "a stored block's
length is damaged"; rgba8-fixed-paeth.png, palette4-dynamic.png, grey1-dynamic.png (fixed Huffman) -> ok.

Usage (from the worktree, through the build lock):
  tools/dev/locked-build.sh python3 -I tests/streams/organisation/png_fault_models.py [REV] [WORKDIR]
REV is the revision whose Png.cpp gets the faults (default daa6065, before the block-header rewrite).
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
REV = sys.argv[1] if len(sys.argv) > 1 else "daa6065"
WORK = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(prefix="sv-png-faults-")
FIXTURES = os.path.join(ROOT, "tests", "streams", "organisation", "fixtures", "png")
NAMES = ["grey1-dynamic.png", "palette4-dynamic.png", "rgba8-fixed-paeth.png", "grey8-huffman-avg.png",
         "rgba8-dynamic-allfilters.png", "greyalpha16-dynamic.png", "rgb8-stored-sub.png"]

DRIVER = r'''
#include "sv/virtual/Png.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
static std::string slurp (const char* f) { std::ifstream in (f, std::ios::binary); std::ostringstream s; s << in.rdbuf(); return s.str(); }
int main (int argc, char** argv)
{
    // argv[1]: multi-block zlib stream, argv[2]: its data length, argv[3..]: PNG files
    auto z = sv::virt::png::inflateZlib (slurp (argv[1]), (std::size_t) std::stoul (argv[2]));
    std::printf ("  %-30s %s\n", "multi-block stream", z.ok() ? "ok" : (z.error().code + ": " + z.error().message).c_str());
    for (int i = 3; i < argc; ++i)
    {
        auto r = sv::virt::png::decode (slurp (argv[i]));
        const char* name = std::strrchr (argv[i], '/') ? std::strrchr (argv[i], '/') + 1 : argv[i];
        std::printf ("  %-30s %s\n", name, r.ok() ? "ok" : (r.error().code + ": " + r.error().message).c_str());
    }
}
'''.replace("#include <cstdio>", "#include <cstdio>\n#include <cstring>")

# Each fault replaces exactly one piece of the decoder at REV (asserted to occur once).
FAULTS = {
    "F1 HLIT/HDIST/HCLEN read in reverse order": [(
        'if (! in.get (5, hlit) || ! in.get (5, hdist) || ! in.get (4, hclen)) return damaged ("the image data ends early");',
        'if (! in.get (4, hclen) || ! in.get (5, hdist) || ! in.get (5, hlit)) return damaged ("the image data ends early");')],
    "F2 block type from header bit 1 only": [(
        "const unsigned type = header >> 1;", "const unsigned type = (header >> 1) & 1u;")],
    "F3 BFINAL read as 0": [("last = header & 1;", "last = false; (void) (header & 1);")],
    "F4 one extra bit consumed after a dynamic block": [(
        "if (auto r = inflateBlock (in, lit, dist, out, expected); ! r) return r.error();\n        }\n        else return damaged",
        "if (auto r = inflateBlock (in, lit, dist, out, expected); ! r) return r.error();\n"
        "            { std::uint32_t skip; (void) in.get (1, skip); }\n        }\n        else return damaged")],
}


def build_and_run(label, source):
    src = os.path.join(WORK, "png_variant.cpp")
    drv = os.path.join(WORK, "driver.cpp")
    exe = os.path.join(WORK, "variant")
    open(src, "w").write(source)
    open(drv, "w").write(DRIVER)
    inc = [f"-I{os.path.join(ROOT, 'modules', m, 'include')}" for m in ("sv_virtual", "sv_core", "sv_contracts", "sv_db", "sv_search", "sv_library")]
    subprocess.run(["g++", "-std=c++20", "-O1", *inc, src, drv, "-o", exe], check=True)
    print(label)
    sys.stdout.flush()
    subprocess.run([exe, stream_file, "1696", *[os.path.join(FIXTURES, n) for n in NAMES]], check=False)


os.makedirs(WORK, exist_ok=True)
gen = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tests", "streams", "organisation", "fixtures", "make_zlib_multiblock.py")],
                     check=True, capture_output=True, text=True).stdout
stream_file = os.path.join(WORK, "multiblock.zlib")
open(stream_file, "wb").write(bytes.fromhex("".join(l.strip().strip('"') for l in gen.splitlines() if l.startswith('        "'))))
original = subprocess.run(["git", "-C", ROOT, "show", f"{REV}:modules/sv_virtual/src/Png.cpp"], check=True, capture_output=True, text=True).stdout
build_and_run(f"== {REV} unchanged", original)
for label, reps in FAULTS.items():
    s = original
    for a, b in reps:
        assert s.count(a) == 1, (label, a)
        s = s.replace(a, b)
    build_and_run(f"== {REV} with {label}", s)
build_and_run("== working tree (block header read one field per statement)", open(os.path.join(ROOT, "modules", "sv_virtual", "src", "Png.cpp")).read())
