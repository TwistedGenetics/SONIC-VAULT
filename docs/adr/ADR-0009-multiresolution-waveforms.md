# ADR-0009 — Multiresolution waveform engine

Status: **Accepted** 2026-12-01: the owner approved the waveform style (D-28) and accepted the final waveform appearance at the Phase 1 engineering closeout (build `862e9c3d77d9`). Proposed 2026-12-01 (SV-R32, SV-R37). It supersedes the waveform paragraph of ADR-0008; ADR-0008's palette, layout and tokens still apply elsewhere. The screenshot baselines are replaced from the closeout build's renderings once the owner confirms them (they also carry D-24's refinements; see the decision register).

## Context
The reviewer found that waveforms did not show what the audio contains.

The overview peaks (ADR-0008, `peaks/1`) had four problems:
- They were made from fixed 256-frame chunks and resampled to 1,024 columns, so a 0.12 s hi-hat had only 21 chunks and was drawn as 21 blocks.
- They folded every channel into one.
- They were quantised to 8 bits.
- The tiles drew them as mirrored bars, which hid asymmetry.

The interface also read them from SQLite during paint. That came to 58,696 "peak loads" in the owner's session (SV-R37).

The reviewer asked for:
- signed min/max envelopes at a resolution fitting the display width, including Retina;
- one display per channel for stereo;
- preserved transients, asymmetry, silence and decay;
- asynchronous generation with bounded memory and disk caches;
- invalidation by file fingerprint and algorithm version;
- generation on demand, with no full re-analysis;
- levels of detail for thumbnails, the browser and the large display;
- no cosmetic smoothing;
- groundwork for zoom, sample-level view, cursor, ruler, transients and editing.

## Decision

**Levels** (`modules/sv_waveform`, `waveform/1`):
- Signed minimum and maximum per block and per channel (up to 8 channels), quantised to 16 bits relative to the file's own full scale. Minima round down and maxima round up, so a column is never smaller than its samples.
- The finest level keeps every sample of a sound shorter than 16,384 frames. For longer sounds, blocks double in size until 8,192–16,383 remain. Each coarser level merges four blocks.
- A view of F frames in C device columns uses the coarsest level whose block is at most F/4C. Each column is the minimum of minima and the maximum of maxima of the blocks it covers: nothing is averaged.
- `detailAvailable()` reports when a future zoomed view needs the source region instead of the stored levels.

**Drawing** (`drawWaveform`):
- One column per device pixel, aligned to device pixels, so a Retina display gets two columns per point. Each column is drawn from its minimum to its maximum, at least one device pixel high.
- When there are fewer samples than columns, the samples are drawn, joined by straight lines, with dots when there is room.
- Thumbnails (under 48 px high) draw all channels together. Browser rows and cards draw one lane per channel when there is room.
- The large display draws one labelled lane per channel.

**Service** (`waveform::Service`):
- `find()` looks only in memory: a short lock, never disk or decoding, so it is safe in paint.
- `request()` only queues. Requests for the same key are merged, and the highest priority and the newest are served first; the large display ranks above browser rows.
- Two workers read the disk cache or decode the source read-only. They never start a download of a cloud placeholder.
- Memory cache: least recently used, 96 MiB. Disk cache: a rebuildable SQLite file beside the peaks cache, least recently used, 1 GiB, trimmed to 90 % when full.
- The key is the audio hash plus the size and modification time recorded at scan. A file that no longer matches is drawn from its current content but not cached.
- Rows from another algorithm version are deleted when the service starts.
- Counters: lookups, hits, misses, merged requests, disk reads, hits and writes, generations, failures, evictions, time, and disk or decoding on the interface thread (which must be 0). They are reported in the evidence report and checked by the interaction self-test.

## Consequences
- \+ Short sounds show their samples, long ones their exact envelope, at any width up to 8,192 device pixels.
- \+ Stereo is shown per channel, asymmetry is kept, and nothing is smoothed.
- \+ Paint never touches the disk or the database for waveforms. The audio thread is not involved.
- \+ No library-wide re-analysis: levels are made the first time a sound is shown, then come from the cache.
- − The first view of many long files decodes each one (about 20 ms for a 4 s WAV; longer for long MP3s). They draw a centre line until ready.
- − The disk cache holds up to about 170 KB per stereo file (16,384 blocks); it is bounded and can be deleted at any time.
- **Design change, approved by the owner (D-28):** tiles no longer show the mockup's mirrored 4 px bars. They show the signed envelope at device resolution, in the same colours. The large display shows two labelled lanes for stereo files. Before-and-after renderings are in `docs/reviews/review-7-8-package.md`. Screenshot baselines change only with approval.

## Revision: `waveform/2` (final corrective release, SV-R39, SV-R40)

The decision stands; three parts are made exact or robust. The style (D-28) was approved with this revision at the Phase 1 engineering closeout.
- **Quantisation** is done in double precision with no allowance: a stored minimum is never above its samples and a maximum never below, each within one step (`waveform/1` added a 0.001-step allowance that could round a value just under a step the wrong way).
- **Columns** take whole blocks of the chosen level inside them and finer levels at their edges, down to the finest: a column reaches outside its frames only within the finest block at each edge (a single sample for sounds up to 16,384 frames). With `waveform/1` the edge blocks could be up to a quarter column, so a transient on a boundary also showed in the next column. Results are rounded outwards to float.
- **Non-finite samples** (NaN, infinity in float files) are counted and drawn at full scale; the full scale comes from finite samples.
- **Cache format 2**: an xxh3-128 checksum, and validation of every count and value the drawing relies on before an entry is used; damaged entries are made again; read and write errors leave the session on memory; an unusable cache file is set aside and replaced.
- Generation failures are counted by reason, and files whose analysis failed are not decoded again to draw them.

## Alternatives
- Keep the mirrored bars, fed with exact data. Rejected: bars at a 4 px pitch decimate, and mirroring hides asymmetry, which the reviewer ruled out. A non-mirrored bar style is possible if the owner prefers the look.
- Generate during scanning for every file. Rejected as the default: it costs disk for files never viewed. The builder could run during decoding later, if wanted.
- Store levels in the library database. Rejected: they are rebuildable derived data and belong in the cache (ADR-0002).
- A separate cache file per sound. Rejected: SQLite gives atomic writes and bounded eviction with less code.
