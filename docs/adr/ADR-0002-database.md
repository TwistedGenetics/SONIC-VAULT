# ADR-0002 — Database

Status: **Accepted** 2026-11-30 (owner authorised Phase 1 on the Phase 0 architecture).

## Context
Up to 1M+ original samples, many attributes with provenance, fast faceted and full-text search, concurrent background writes during scans while the UI reads, crash safety, migrations, backups. Audio must not be stored in the database.

## Decision
- **SQLite 3** in WAL mode, one database file per user (`~/Library/Application Support/Twisted Genetics/Sonic Vault/library.svdb`), `foreign_keys=ON`, `synchronous=NORMAL` with full sync at checkpoints and before backups.
- One writer thread with batched transactions; many readers with snapshot isolation.
- **FTS5** for names/tags/notes with a custom tokenizer for sample-name conventions.
- Typed columns for every searchable measurement; JSON (JSON1) only for long-tail values.
- Embeddings stored in the database as float16 BLOBs (source of truth); the ANN index (USearch) is a rebuildable cache file.
- Waveform peaks, spectrograms, preview renders: files in a managed cache directory, referenced by cache keys.
- Numbered, forward-only SQL migrations with an automatic online backup (`sqlite3_backup`) before each; `PRAGMA integrity_check` after unclean shutdown; scheduled backups with retention.

## Consequences
+ Proven, public domain, zero-admin, excellent at this size with the right indexes. − Large analytical scans (e.g. "all samples with centroid between X and Y") rely on covering indexes; benchmark at 1M in Phase 1 with synthetic data.

## Alternatives
DuckDB (great analytics, weaker for frequent small transactional writes and FTS), LMDB/RocksDB (key-value; would reinvent queries and FTS), Core Data (Mac only).
