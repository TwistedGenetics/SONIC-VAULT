# Review of the libpng bundled with JUCE (Stream B, Review 02 / E-115)

**Status:** review and proposal, 2 December 2026. Nothing was changed in `app/`, in the JUCE dependency or in any register; no dependency was added. The lead decides; the registers are the lead's.

## 1. What is bundled, and where it is used
- **Version.** JUCE 8.0.15 (`/home/claude/deps/JUCE`, commit `91ad83a`, "JUCE version 8.0.15") bundles **libpng 1.6.37**: `modules/juce_graphics/image_formats/pnglib/png.h` defines `PNG_LIBPNG_VER_STRING "1.6.37"`. libpng 1.6.37 was released in April 2019.
- **Platforms.**
  - On **macOS**, `JUCE_USE_COREIMAGE_LOADER` defaults to 1, so PNGs are decoded by Apple ImageIO. Its fixes come with macOS updates; this review is about the bundled libpng only.
  - On **Linux and Windows**, `JUCE_INCLUDE_PNGLIB_CODE` defaults to 1, so the bundled libpng decodes and writes PNGs in-process. These are the CI and developer builds today, and Windows is a D-08 target.
- **Decode path (non-Apple).** `juce_PNGLoader.cpp` uses only libpng's **classic sequential API**:
  - `png_create_read_struct`, `png_set_read_fn`, `png_read_info`, `png_get_IHDR`;
  - the transformations `png_set_strip_16`, `png_set_expand`, `png_set_gray_to_rgb` and `png_set_add_alpha`;
  - `png_get_valid`/`png_get_tRNS`, then `png_read_image` and `png_read_end`.

  It does **not** use the simplified `png_image_*` API, `png_set_quantize`/`png_set_dither`, or the progressive (push) reader.
- **Write path.** The classic API: `png_write_info`, `png_write_rows`, `png_write_end`. It is used for screenshots.
- **Chunks parsed.** JUCE's `pnglibconf` equivalent enables reading of the ancillary chunks: `PNG_READ_zTXt`, `iTXt`, `iCCP`, `tEXt`, `tRNS`, `hIST`, `sPLT`, `pCAL` and others, all `_SUPPORTED`. These handlers run inside `png_read_info` for any file JUCE is given.
- **ARM Neon.** It is defined only for `JUCE_ANDROID` (`PNG_ARM_NEON_SUPPORTED`), and the `arm/` sources are not bundled.

## 2. Published vulnerabilities after 1.6.37, and whether JUCE's decode path reaches them
The list is libpng's own security list on its home page, which names 1.6.59 (30 September 2026) as current. Each advisory was read for its trigger. "Not reached" means that **the trigger stated in the advisory** is not part of JUCE's call sequence. It is not a source-level proof, and no exploit was attempted.

| CVE | Fixed in | Where (per advisory) | JUCE 8.0.15 decode path |
|---|---|---|---|
| CVE-2025-64505 | 1.6.51 | `png_do_quantize`: palette quantization | Not reached: JUCE never calls `png_set_quantize`. |
| CVE-2025-64506 | 1.6.51 | `png_write_image_8bit`: simplified write API | Not reached: JUCE writes with the classic API. |
| CVE-2025-64720 | 1.6.51 | `png_image_read_composite`: simplified read API | Not reached: classic API only. |
| CVE-2025-65018 | 1.6.51 | `png_combine_row` via `png_image_finish_read`: simplified API | Not reached. |
| CVE-2025-66293 | 1.6.52 | `png_image_read_composite`: simplified API. The maintainer states that the classic low-level read path is not affected. | Not reached. |
| CVE-2026-22695 | 1.6.54 | `png_image_finish_read` over-read: simplified API, 1.6.26 to 1.6.53 | Not reached. |
| CVE-2026-22801 | 1.6.54 | Integer truncation in the simplified write API | Not reached. |
| CVE-2026-25646 | 1.6.55 | Heap overflow in `png_set_quantize()`/`png_set_dither()` | Not reached: not called. |
| CVE-2026-33416 | 1.6.56 | Use-after-free when `png_set_tRNS`/`png_set_PLTE` buffers are freed or reset through the setter API (the application's free-and-reuse sequence) | Not reached as described: JUCE's loader calls no setter or `png_free_data` on the read structures. |
| CVE-2026-33636 | 1.6.56 | ARM/AArch64 Neon palette expansion. The maintainer: "Only ARM/AArch64 builds with Neon enabled are affected." | Not reached: x86-64 Linux and Windows; Neon only on Android. |
| CVE-2026-34757 | 1.6.57 | Use-after-free when a getter's pointer is passed back to the matching setter (`PLTE`, `tRNS`, `hIST`) | Not reached as described: JUCE calls `png_get_tRNS` but no setter. |
| CVE-2026-46675 | 1.6.59 | Read-after-free in `png_read_end` after an aborted zTXt/iTXt/iCCP decompression. The maintainer: "It affects applications that call png_read_end without first starting to read the image rows." | Not reached as described: JUCE calls `png_read_image` before `png_read_end`. The chunk handlers themselves do run in JUCE's path (§1). |

**Limits of this review:**
- It covers the CVE list on libpng's home page and the advisories it links. The roughly 22 releases between 1.6.37 and 1.6.59 also carry bug fixes without CVEs; their changelogs were not reviewed line by line.
- The conclusions rest on the advisories' descriptions of their triggers, not on running crafted files against JUCE's build.
- The age of the bundled copy is itself a risk: future advisories against the classic path will reach it.

## 3. What Sonic Vault already does, and what the organisation GUI must keep
- **Canonical icons.** Since `4b6f516`, every imported, restored or collection-imported custom icon is checked by Sonic Vault's own bounded decoder and stored as Sonic Vault's canonical re-encoding: 8-bit RGBA, only IHDR, IDAT and IEND, never interlaced (`png::canonicalise`). JUCE, and so libpng or ImageIO, therefore only ever decodes files Sonic Vault wrote. These files contain none of the chunks named in the advisories above (zTXt, iTXt, iCCP, tRNS, PLTE, hIST, sPLT).
- **Rule for the GUI** (Stream B, being implemented): custom icons are drawn only from the stored canonical file, `<icons>/<sha256>.png`, and never from the user's original file. The built-in icons are SVG, drawn by JUCE's SVG parser, not by libpng.
- **Other decode paths to check (lead or Stream A):** this review did not inventory other places where the app decodes images that come from outside, for example embedded artwork in audio files, if any. Each such path either goes through the same validate-and-re-encode step or is listed.

## 4. Proposal: do not ship libpng 1.6.37 in non-Apple builds
Both options need the dependency and licence registers first, and nothing is adopted here.
1. **Preferred: build JUCE with `JUCE_INCLUDE_PNGLIB_CODE=0` and link a current libpng** (1.6.59 or later at adoption), vendored under `third_party/` with a pinned source archive and SHA-256, or the system libpng on Linux.
   - JUCE's loader then uses the external `png.h`; JUCE supports this through that configuration flag.
   - Its `pnglibconf` should disable what Sonic Vault does not need: the simplified API, quantize, the progressive reader, and the text, iCCP, sPLT, hIST and pCAL readers. Smaller code reached by files means a smaller attack surface.
   - libpng's ARM Neon code must stay disabled or be at 1.6.56 or later (CVE-2026-33636).
2. **Alternative: a JUCE release whose bundled pnglib is current.** Whether a JUCE 8.0.x release has updated `pnglib` was not checked here. The lead owns the JUCE pin.

**Proposed register rows (for the lead):**
- **Dependency register:** `libpng`, version 1.6.59 (or the current one at adoption), source `https://www.libpng.org/pub/png/libpng.html` / `github.com/pnggroup/libpng`. Use: PNG decode and encode in the application on Linux and Windows (through JUCE, `JUCE_INCLUDE_PNGLIB_CODE=0`). Linked statically, with a pinned archive SHA-256 recorded at adoption. Owner: lead or Stream A (`app/`, JUCE configuration). Risk note: the CVE list above; Neon disabled.
- **Licence register:** `libpng`, "PNG Reference Library License version 2" (libpng 1.6.36 and later; OSI-approved, permissive). The notice is to be kept in the distribution, with no copyleft obligations. It replaces the libpng licence row implied by JUCE's bundled copy, if the register has one.
- **Until adopted:** the risk is listed in the known-issues register as "bundled libpng 1.6.37 in non-Apple builds; mitigated for icons by canonical re-encoding; other decode paths to be inventoried".

## Sources
- libpng home page (current release and security list): https://www.libpng.org/pub/png/libpng.html
- oss-security, libpng 1.6.51 (CVE-2025-64505, -64506, -64720, -65018): https://openwall.com/lists/oss-security/2025/11/22/1
- oss-security, libpng 1.6.52 (CVE-2025-66293): https://openwall.com/lists/oss-security/2025/12/03/5
- OpenCVE, CVE-2026-22695: https://app.opencve.io/cve/CVE-2026-22695
- oss-security, libpng 1.6.56 (CVE-2026-33416, CVE-2026-33636): https://seclists.org/oss-sec/2026/q1/387
- Red Hat, CVE-2026-34757: https://access.redhat.com/security/cve/CVE-2026-34757
- oss-security, libpng 1.6.59 (CVE-2026-46675): https://www.openwall.com/lists/oss-security/2026/09/29/4
- Freexian ELA-1589-1 (libpng1.6, five CVEs): https://www.freexian.com/lts/extended/updates/ela-1589-1-libpng1.6
