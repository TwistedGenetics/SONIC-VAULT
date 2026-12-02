# Stream B: library organisation

**Branch:** `phase-2/library-organisation`, head `1826686`. Pull request into `develop`: see the dashboard (draft until this review).

The stream's own documents (on its branch) are:
- `docs/streams/B-library-organisation.md` (status);
- `docs/streams/B-mockup-approval-package.md`;
- `docs/streams/B-png-decoder-evaluation.md`;
- `design/organisation/proposals/toggle-collapsed.{md,patch}`.

## Delivered over three increments (stream-reported)

- **`sv_virtual` organiser** (headless):
  - groups, subgroups, nested folders up to 16 levels, collections, smart folders, saved searches and project shells;
  - every operation is one transaction and one undo step, persisted in `command_journal`;
  - conflicts are refused.
- **`SmartQuery`**, compiled to the search bar's query.
- **C3 `CollectionStore`**, with 1.1 paging (`count`, paged `items`), now also in `sv_contracts`.
- **C7 backup:**
  - checksum, version and integrity checks;
  - matching by content hash;
  - pending items are never dropped.
- **Portable collections** (`.svcollection`, doc 10 §5), as a strict stored-only ZIP.
- **D-09 in the organisation:**
  - a move keeps identity;
  - copy and duplicate make an independent virtual sample by default, through the narrow `VirtualSampleCopier` interface, which Stream C implements. Without it, a copy is refused with a reason;
  - linked references are counted and marked;
  - change sets can never modify an existing virtual sample.
- **Edit > Undo.** A JUCE-free `UndoSession` takes the newest step of either kind (a metadata edit or an organisation step), limited to this session. `Organiser::toggleCollapsed` goes through it.
  - The `app/` patch is a proposal for the lead, not applied: `git apply --check` passes, and it compiles syntax-only. It has not been linked or run.
- **PNG checks and icons:**
  - an in-house bounded PNG decoder, with icon import into app data;
  - 29 new original icons;
  - nine organisation mockups, unchanged since the first increment.
- **PNG decoder evaluation.**
  - Candidates: in-house, libpng, libspng, lodepng, stb_image, Wuffs, Apple ImageIO and JUCE.
  - Recommendation: keep the in-house decoder as the import gate, with continuous evidence. Store a re-encoded copy written by Sonic Vault, so that system decoders never read user bytes (proposed, not implemented). If an outside library is wanted, use Wuffs or libspng, not stb_image.
- **Performance harness** `sv_bench_organisation` (no thresholds).

## Tests (stream-reported unless marked)

- **Sandbox:**
  - 47/47 cases;
  - under ASan and UBSan: 35,296 assertions, no reports.
- **Differential decoding:** 1,500 of 1,500 generated PNGs (all 15 colour-type and bit-depth combinations) decoded identically to the generator's oracle. Pillow agreed on 813 of 813 comparable files.
- **Mutation campaign** (ASan and UBSan, `halt_on_error`): 2,000,000 iterations, no sanitizer reports, 0 invariant failures.
- **CI stream checks:** green at `61c6728` (run 46771532995). The push of `1826686` triggers a new run, recorded on the dashboard.

## Findings and limitations

- **Phase 1 `Search.cpp`** builds SQL text from status and content-type values (internal callers only; low severity). Stream A will fix it.
- **JUCE 8.0.15 bundles libpng 1.6.37 (2019)** for Linux and Windows builds. Which later CVEs reach `png_read_image` is not analysed. For the lead and Stream A.
- **On macOS, ImageIO decodes icons for display.** CVE-2025-43300 was fixed in macOS 13.7.8. The re-encoding proposal removes user bytes from that path.
- **Doc 10 conflicts with D-09** on duplicating folders that hold virtual samples. B follows D-09 (owner question 12).
- **Not run:** macOS, Windows, TSan, the app with the patch, coverage-guided fuzzing.

## Owner decisions

- Approve the nine mockups and five visual proposals.
- Twelve questions with defaults: flat collections; nesting limit 16; collapse as an undo step; restore default; undo-history size; icon limits and interlaced PNGs; icons in backups; canonical icon storage; applying ratings from imported collections; "any of" smart folders; D-09 against doc 10; duplicate sibling names.

## Integration

- Schema proposal 9 is rewritten onto 0008 at integration.
- The GUI waits for mockup approval.
- The toggleCollapsed patch is applied at GUI integration, with Stream A's agreement.
