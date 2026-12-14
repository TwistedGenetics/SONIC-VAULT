# ADR-0028 — Export renders in the render cache: kind `preview_render`, held by pins

Status: **Proposed** 2026-12-14, by the lead as schema and migration owner (D-29). Implementation follows it now;
accepted when the owner approves (ADR README). Raised by Stream F's request for migration 12.

## Context

Stream F renders virtual samples for export jobs and pack projects through the render cache (contract C6), and
holds entries it still needs with pins (`cache_pins`, proposed migration 12). The approved schema (migration
0001, `cache_entries.kind`) has two render kinds:

- `preview_render`: a render that can be regenerated and may be evicted by least-recently-used order when unpinned;
- `dragout_render`: a render whose file path external applications may keep referring to after a drag-out, so it
  is never evicted while pinned and is excluded from automatic unpinning.

Phase 0 (`10-virtual-folder-architecture.md`, `11-audio-engine-and-rendering.md`) names export as one of the uses
of an offline render but gives it no cache kind of its own. Stream F asked whether to add `export_render`, which
needs the approved table rebuilt (a CHECK constraint cannot be altered in SQLite), or to record export renders as
`preview_render`.

## Decision

Export renders are recorded as **`preview_render`**. While an export job or pack project needs an entry, it holds
a pin (`owner_kind` `export_job` or `pack_project`). When the last pin goes, the entry becomes evictable like any
preview render. `dragout_render` keeps its approved meaning and its exception in the pin-clearing trigger.
Migration 12 adds objects only and does not rebuild `cache_entries`.

## Reasons

- A render is a pure function of (source, recipe, settings) (rule 2), and the cache key already contains the recipe hash, algorithm version and
  parameters. An export render and a preview render with the same key are the same bytes, and a second kind would
  store them twice.
- An exported file is written to its destination by `sv_export`. The cached copy is an intermediate that
  can be regenerated, which is exactly the `preview_render` class. Only drag-outs are referred to from outside by path.
- Rebuilding an approved table for a label adds migration risk (backups, rollback tests, both orders with B,
  D and E) without changing behaviour.

## Consequences

- Cache accounting cannot separate "export" from "preview" bytes by `kind`. It can do so through `cache_pins.owner_kind`
  while an entry is pinned. If the owner later wants separate accounting or retention for export renders, a later
  migration can add a kind, and this ADR is then superseded.
- F's code and tests use `preview_render` for export renders. The render-key conformance test (INTEGRATION-TESTS.md) is unaffected.
