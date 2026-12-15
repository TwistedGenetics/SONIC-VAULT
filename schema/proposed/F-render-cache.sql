-- Stream F proposal (D-29): pins of the rendered-audio cache per owner (contract C6, render-cache/1.0;
-- docs/research/export/ARCHITECTURE.md section 4.2 and 11). NOT a migration: the lead assigns the number
-- at integration (docs/registers/migration-register.md); planned as 0012, after B (0009), D (0010) and
-- E (0011). Written to apply on top of the current schema, 8 (0008_library_links). It adds objects only
-- and changes no existing one, so it does not depend on the order of the other streams' proposals.
-- Tested by prototypes/export/test_proposed_schema.py (a fresh database with schema/sonic_vault.sql and
-- every file in schema/migrations/, then this file).
--
-- Why: cache_entries.pinned is one flag, so two exports pinning the same render would release each
-- other's pin. A row per owner keeps pins independent; the flag stays as the fast "any pin" test used by
-- the LRU index (idx_cache_lru ... WHERE pinned = 0). Drag-out renders (kind 'dragout_render', D-10) are
-- kept by their kind, not by pins, and their flag is never cleared here.
--
-- Not included, decision for the lead (ARCHITECTURE.md section 13, question 5): cache_entries.kind has
-- no 'export_render'; adding it needs a table rebuild (SQLite cannot alter a CHECK constraint).

CREATE TABLE cache_pins (
    id              INTEGER PRIMARY KEY,
    cache_entry_id  INTEGER NOT NULL REFERENCES cache_entries(id) ON DELETE CASCADE,
    owner_kind      TEXT    NOT NULL CHECK (owner_kind IN ('export_job','pack_project')),
    owner_ref       TEXT    NOT NULL,                  -- export_jobs.uuid, or the pack project's node id
    created_at      TEXT    NOT NULL,
    UNIQUE (cache_entry_id, owner_kind, owner_ref)
);
CREATE INDEX idx_cache_pins_owner ON cache_pins(owner_kind, owner_ref);

CREATE TRIGGER trg_cache_pins_set AFTER INSERT ON cache_pins
BEGIN
    UPDATE cache_entries SET pinned = 1 WHERE id = NEW.cache_entry_id AND pinned = 0;
END;

CREATE TRIGGER trg_cache_pins_clear AFTER DELETE ON cache_pins
WHEN NOT EXISTS (SELECT 1 FROM cache_pins WHERE cache_entry_id = OLD.cache_entry_id)
BEGIN
    UPDATE cache_entries SET pinned = 0 WHERE id = OLD.cache_entry_id AND kind <> 'dragout_render';
END;
