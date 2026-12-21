# ADR-0033 — Audio-hash successions are recorded by the scanner (migration 14)

Status: **Proposed** 2026-12-15 by the lead (single schema and migration owner, D-29), on Stream A's proposal
`schema/proposed/A-audio-hash-successions.sql`, which Stream E requested for D-46. Implemented on the integration branch; it is accepted
when the owner approves it (ADR README).

## Context

The owner's pair decisions on near duplicates ("Not a duplicate", "Is a duplicate"; D-46) are keyed by decoded-audio hashes. When a rescan
decodes a file differently, because the decoder, the decode version or the hash method changed, the file's audio hash changes even though its
bytes do not. Its earlier decisions are then orphaned. D-46 allows them to be carried over only with recorded evidence, and with a confirmed
action (owner question Q55 and Q57). Nothing recorded these changes until now.

## Decision

1. **Migration 14 (`0014_audio_hash_successions.sql`), byte-identical to Stream A's proposal.** It applies on top of 13 and adds objects
   and columns only:
   - `sample_files.audio_hash_method` and `audio_hash_decoder`. Existing hashes are marked `sv-pcm-f32le/1`, the only method that ever
     shipped. Their decoder is not known, so it stays NULL.
   - Table `audio_hash_successions`, one row per change of a file's audio hash while its bytes stay the same: old and new hash, method,
     decoder and decode version; evidence `frames_identical`, `frames_differ` or `not_checked`; the time recorded.
   - A trigger refuses any UPDATE: the rows are history. Rows go only with their sample, by cascade.
2. **The scanner writes a succession in the same transaction as the new hash.** The evidence is the old method computed over the new decode
   in the same pass. A database without the migration scans exactly as before.
3. **Stream E reads successions** (`library::audioHashSuccessions`) for "Keep my earlier decisions". Nothing is carried over automatically
   until the owner answers Q55 and Q57.

## Consequences

- The owner's library migrates from 13 to 14 after the usual backup. The Phase 1 and earlier beta builds then refuse it, as with every
  migration.
- No existing row changes meaning. The new columns describe how existing hashes were made.
- E's preview test over real scanner output follows in E's test tree.
