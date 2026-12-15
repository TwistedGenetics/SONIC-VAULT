# PNG decoding for user icons: in-house decoder or an established library? (Stream B evaluation)

**Asked by:** Parallel Development Independent Review 01, through the lead (2 December 2026).
**Status:** evaluation and recommendation. **No dependency was added.** The lead and the owner decide.
Facts about other projects come from the sources linked inline, read on 2 December 2026. Two pages
could not be read because the permission request was not answered in time: the lodepng GitHub page
and stb's README. The statements about those two libraries rely on other sources only.

## 1. Where PNG files are decoded in Sonic Vault
1. **The import gate** (`sv_virtual`, `Png.h`). This is Stream B's decoder, written from the PNG,
   zlib and deflate specifications. It checks a user's PNG before Sonic Vault stores it as app data,
   and it checks PNGs embedded in backups and `.svcollection` archives. It runs in the headless library
   on every platform, including Linux CI under ASan and UBSan.
2. **Drawing the icon** (`app/`, JUCE). JUCE's `PNGImageFormat::decodeImage` uses Apple ImageIO
   (`CGImageSource`) on macOS when `USE_COREGRAPHICS_RENDERING` and `JUCE_USE_COREIMAGE_LOADER` are on,
   which is JUCE's default. On Linux and Windows it uses the libpng bundled with JUCE. Both are verified
   in JUCE 8.0.15 at `91ad83a`: `juce_PNGLoader.cpp` lines 520–526 and `juce_graphics.h` lines 77–99.
   The bundled copy is **libpng 1.6.37** (`pnglib/png.h`, 2019). Its configuration enables
   `PNG_READ_zTXt/iTXt/iCCP` and it reads with `png_read_image`.

Whichever decoder is the gate, **the stored file is later parsed by ImageIO on the Mac** (and by
libpng 1.6.37 in Linux and Windows builds). The gate decides which files reach that second decoder;
it does not replace it. This is the most important fact for the recommendation (§5).

## 2. What the gate needs
- **Licence:** compatible with a personal-use app that may become commercial. No GPL/AGPL (CLAUDE.md rule 6).
- **Headless:** no JUCE or GUI headers in `sv_*` modules (SHARED-ARCHITECTURE §3.1). It must build on macOS, Linux (CI with sanitizers) and Windows (tests, D-08).
- **Bounded:** the file size limit is applied before reading; dimensions are checked from IHDR before any decompression; decompression is capped at the image's own size.
- **Strict:** every chunk CRC, the zlib header and Adler-32, every filter and every palette index are checked. Damage is refused, never repaired. Refusals give a reason a person can read.
- **Small, maintained, and continuously fuzzed** if it is someone else's code.

## 3. Candidates
| Candidate | Licence | Maintenance (as found) | Security history (as found) | Fuzzing | Size / integration | Fit for the gate |
|---|---|---|---|---|---|---|
| **In-house** `sv::virt::png` | ours | Stream B | none known; no outside users, no CVE process | sandbox mutation campaign and differential run under ASan/UBSan (§4); not coverage-guided, not continuous | 432 lines in `Png.cpp` + 51-line header; no dependencies; its own inflate | meets every requirement in §2; the maintenance burden is ours |
| **libpng** | PNG Reference Library License v2 (from the LICENSE file JUCE ships) | current release **1.6.59, 30 Sep 2026** ([libpng.org](https://libpng.org/pub/png/libpng.html)) | 2025: CVE-2025-64505, -64506, -64720, -65018 (fixed in 1.6.51, [ANNOUNCE](https://raw.githubusercontent.com/pnggroup/libpng/v1.6.51/ANNOUNCE)) and CVE-2025-66293 (1.6.52). 2026: CVE-2026-22695, -22801, -25646, -33416, -33636, -34757, -46675 (1.6.54–1.6.59) ([libpng.org](https://libpng.org/pub/png/libpng.html), [2026 history](https://png-mng.sourceforge.net/pub/png/png2026.html)). Many are in the simplified, transform or write APIs. CVE-2026-46675 affects 1.6.0–1.6.58 on the sequential read path in an unusual call order ([oss-security](https://www.openwall.com/lists/oss-security/2026/09/29/4)) | not verified here | large: JUCE's copy is 30,924 lines of `.c` plus zlib (7,701 lines); a new dependency for the headless libraries | mature and maintained; a steady stream of memory-safety fixes; far more than an icon check needs |
| **libspng** | BSD-2-Clause | latest upstream **0.7.4**; Debian first packaged it on 2023-05-09 and has no newer upstream release ([tracker](https://tracker.debian.org/libspng)); no notice about maintenance status on the repository page ([GitHub](https://github.com/randy408/libspng)) | the README claims no known security bugs | README: "continuously fuzzed by OSS-Fuzz"; CERT C; "all integer arithmetic is checked for overflow" ([GitHub](https://github.com/randy408/libspng)) | single C file; zlib or miniz (a new dependency either way) | good design; recent maintenance activity is unclear |
| **lodepng** | zlib licence ([Qt attribution](https://doc.qt.io/QtForMCUs/quickultralite-attribution-lodepng.html)) | no numbered releases; Debian packages a 2025-04-02 git snapshot that includes `lodepng_fuzzer.cpp` ([Debian sources](https://sources.debian.org/src/lodepng/0.0~git20250402.c45ed79-2/lodepng_fuzzer.cpp)) | not researched beyond the above | ships a fuzzer; OSS-Fuzz status not verified | one `.cpp` + `.h`, its own inflate | plausible; facts thin (main page not readable here) |
| **stb_image** | public domain / MIT (stb is registered, for stb_vorbis only) | single-author header library | 2023 GHSL series CVE-2023-45661 to -45667; Debian lists CVE-2023-45663 as **unfixed upstream** ([Debian](https://security-tracker.debian.org/tracker/CVE-2023-45663)) | not verified | one header; already pinned in `third_party` | **not recommended** for untrusted input |
| **Wuffs** | Apache-2.0 and MIT ([README](https://skia.googlesource.com/external/github.com/google/wuffs/+show/HEAD/README.md)) | latest stable **0.3 (April 2023)**; 0.x, no long-term support ([README](https://skia.googlesource.com/external/github.com/google/wuffs/+show/HEAD/README.md)); in Chromium's third_party, marked security-critical ([README.chromium](https://chromium.googlesource.com/chromium/src/+/refs/tags/90.0.4430.64/third_party/wuffs/README.chromium)) | memory safety proven at compile time (bounds, integer overflow, null); no allocation, so no use-after-free or double-free ([README](https://skia.googlesource.com/external/github.com/google/wuffs/+show/HEAD/README.md)) | fuzz targets in its tree, for example [zlib_fuzzer.c](https://fuchsia.googlesource.com/third_party/wuffs/+/HEAD/fuzz/c/std/zlib_fuzzer.c); continuous status not verified | generated C, vendored; size not measured here | strongest safety argument of the outside options; cost is a large vendored file and a 0.x API |
| **Apple ImageIO** (through `sv_platform`) | system framework | updated with macOS | CVE-2025-43300, an out-of-bounds write **exploited in the wild**, fixed 20 Aug 2025 in macOS 15.6.1, 14.7.8 and 13.7.8 ([The Register](https://www.theregister.com/2025/08/21/apple_imageio_exploit/)) | Apple's own | no code to ship; macOS only, so Linux CI and Windows would need a second implementation | already the **display** decoder on the Mac, through JUCE. Using it as the gate would add no independent check |
| **JUCE `PNGImageFormat`** | JUCE 8 (registered) | JUCE releases | ImageIO on Mac; elsewhere libpng **1.6.37**, which predates every fix listed above | — | `app/` only | not allowed in headless modules (§3.1) |

## 4. Evidence for the in-house decoder (all runs in this sandbox: x86_64 Linux, GCC 13.3)
- **Unit tests** (`sv_tests_organisation`, `[png]`, 5 cases; also run under ASan and UBSan):
  - CRC-32 and Adler-32 match their published check values.
  - 13 fixtures from an independent encoder (Python's zlib, every filter type, four deflate strategies) decode to the encoder's pixel hashes, or are refused with the expected code (interlaced; palette index out of range; unknown critical chunk).
  - Refusals carry readable reasons: JPEG, GIF, ICO and unknown files; too large and too small (checked from IHDR before inflating); oversize files; CRC failure; damage inside the image data; trailing data; missing IEND.
  - Every truncation length of a fixture is refused.
  - 3,000 random mutations: anything accepted is internally consistent.
- **Differential run:** `make_png_corpus.py /tmp/b-pngcorpus 1500 2026` generated 1,500 random valid PNGs. They cover all 15 legal colour-type and bit-depth combinations, at 16–160 px, with random filters per row, random zlib levels, window sizes and strategies, split IDATs and ancillary chunks.
  - **Pillow 12.3** decoded the 813 files whose output maps byte-for-byte onto scanlines and agreed with the generator's oracle on all 813 (0 disagreements).
  - `sv_fuzz_organisation differential` (ASan and UBSan build) decoded **1,500 of 1,500 identically** to the oracle, with 0 mismatches.
- **Mutation campaign:** `sv_fuzz_organisation mutate /tmp/b-pngcorpus 2000000 2026`, ASan + UBSan, `halt_on_error=1`; results in §4a. The mutations are bit and byte changes, inserts, deletes, truncation, chunk duplication and swapping, IHDR and size fields, IDAT bytes and splices between files. Half of them have their chunk CRCs repaired, so they reach the inflater and the filters. The same run also exercises the ZIP, `.svcollection` and backup readers.
- **Limits of this evidence:**
  - No coverage-guided fuzzing: the sandbox has no libFuzzer runtime (`libclang_rt.fuzzer` is missing).
  - No continuous fuzzing, and no outside review yet.
  - The fuzz and differential runs are Linux-only. The unit tests also pass in CI on macOS (run 46793416768) and Windows (below).
- **Windows:** the in-house decoder now passes on Windows (CI run 46817207078 at `d6e2168`). The earlier MSVC failure, dynamic-Huffman blocks taken for stored ones (run 46814131472), was cured by the block-header rewrite in `fc4895f` (BFINAL and BTYPE read separately). The root cause in MSVC's code generation was not identified (see the stream status, "Windows PNG follow-up 2").
  - No measurement against malicious files written for other decoders.

### 4a. Mutation campaign result (commit `0deedac`, ASan + UBSan build, `halt_on_error=1`)
`sv_fuzz_organisation mutate /tmp/b-pngcorpus 2000000 2026` ran in 249.8 s on a corpus of 1,513 PNGs (1,500 generated plus the 13 fixtures). It ended with **no sanitizer report** and **0 invariant failures** (exit 0).

| Reader | Runs | Accepted | Refused (by error code) |
|---|---|---|---|
| PNG | 1,400,000 | 13,259 | damaged 1,255,949; too-large 111,240; not-png 15,780; unsupported 2,246; too-small 1,526 |
| ZIP | 200,000 | 10,071 | damaged 189,535; unsupported 394 |
| `.svcollection` | 200,000 | 9,253 | damaged 190,723; unsupported 24 |
| backup | 200,000 | 747 | damaged 199,247; newer-version 6 |

How to read the accepted inputs:
- **PNG:** every accepted PNG satisfied the invariants: dimensions within limits, row size, buffer size equal to rows × height, and file within the size limit. Accepted inputs are mutations that leave a valid PNG, such as changes inside ancillary chunks or palette colours with their CRCs repaired.
- **ZIP and `.svcollection`:** accepted archives differ only in fields not covered by checksums, such as timestamps and version or attribute fields. The content of a `.svcollection` is checked by SHA-256.
- **Backup:** the accepted backups are about 1/3 × 1/95 of runs, which is consistent with a single substitution that replaced a character by itself. They were not verified one by one.

The campaign is not coverage-guided, so these numbers show robustness against this mutator only.

## 5. Recommendation (for the lead and the owner)
1. **Keep the in-house decoder as the import gate for now.** It meets every requirement in §2 and adds no dependency (and so no registers entry). It refuses rather than repairs, and the evidence above is clean. An outside library would not remove the display decoder (§1).
2. **Make its evidence continuous** (the lead owns CI). Add `sv_fuzz_organisation mutate` with a fixed iteration budget (for example 200,000 iterations: 2,000,000 took 250 s under ASan here) and the differential corpus to the stream checks. When CI runs a clang with libFuzzer, add a coverage-guided target with the same entry point. Ask the independent reviewer to review `Png.cpp`.
3. **Defence in depth for the display path (proposed, not implemented):** after the gate accepts a PNG, store a **canonical re-encoding** written by Sonic Vault instead of the user's bytes. That is 8-bit RGBA with only IHDR, IDAT and IEND, written by a few lines of our own code. ImageIO (and libpng in Linux and Windows builds) would then only ever parse files Sonic Vault produced, never a user-supplied file. Consequences to decide:
   - the stored file is no longer byte-identical to the original;
   - icons are de-duplicated by the canonical file's hash;
   - backups embed the canonical file.
4. **If an established library is preferred:** choose **Wuffs** for the safety argument, or **libspng** if its maintenance can be confirmed (no upstream release since 0.7.4 was found). Either goes through the dependency and licence registers first. **stb_image is not recommended** for untrusted input. **libpng** is mature, but its 2025–2026 CVE stream shows how large its attack surface is; an icon gate does not need it.
5. **Separate finding (for the lead and Stream A):**
   - JUCE 8.0.15 bundles libpng 1.6.37 (2019) for Linux and Windows. Whether each later CVE reaches JUCE's `png_read_image` path has not been analysed here. Upgrading JUCE's copy or using a current system libpng in those builds should be considered. They are developer and CI builds today, but they parse PNGs (screenshots, embedded icons).
   - On the Mac, ImageIO's fixes arrive with macOS updates. The app supports macOS 13, and CVE-2025-43300 was fixed in 13.7.8, so a Mac on an older 13.x would still be exposed whatever decoder the gate uses. Point 3 removes user bytes from that path.
