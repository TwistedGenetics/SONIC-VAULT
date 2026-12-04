-- =====================================================================================
-- PROPOSED migration 9 (Stream B, library organisation), written on top of schema 8 (0008_library_links,
-- SV-R44). Number 9 is allocated in docs/registers/migration-register.md; the lead copies this file to
-- schema/migrations/0009_organisation.sql and registers it in modules/sv_db at integration. It is
-- independent of 0008: it touches no object 0008 created (library_links) and 0008 touches none of
-- these (collection_nodes, saved_queries, collection_items; 0008 adds no trigger or view, so the
-- collection_nodes rebuild below is unaffected).
-- Tested by tests/streams/organisation/test_schema.cpp, which applies it the way the migration runner
-- applies a numbered migration (foreign keys OFF, one transaction, PRAGMA foreign_key_check before
-- commit, the schema_migrations row with the script's SHA-256): 7 -> 9 (a populated schema-7 database
-- taken to 8 by the real runner, then 9), 8 -> 9 (a populated schema-8 database), and the released
-- schema-7 library tests/fixtures/legacy/library-532f7f9-schema7.sqlite upgraded 7 -> 8 by
-- openLibraryDatabase, then to 9; each followed by PRAGMA integrity_check and foreign_key_check and a
-- row-for-row comparison of the organisation tables and library_links. The script also applies
-- directly to fresh and populated schema 7 (no 0008), which the older cases in that file still check.
--
-- 1. The 'collection' node kind (contract C3: NodeKind::collection): an ordered list of samples with no
--    child nodes. SQLite cannot change a CHECK constraint, so collection_nodes is rebuilt exactly as
--    0002 did; ids, uuids and every column are copied unchanged.
-- 2. Defence in depth for the organisation rules the code enforces first (sv_virtual): a node is never
--    its own parent; collections and smart folders have no child nodes; items never go in a group or
--    a smart folder. (Cycles and the depth limit need recursion, which triggers cannot use; the code
--    refuses them.)
-- 3. saved_queries.sort_key: the user's order of saved searches (NULL for smart folders, which are
--    ordered as nodes). Existing saved searches get keys in name order.
-- 4. collection_pending_items: references from a restored organisation backup that matched no sample
--    yet (contract C7: never dropped). They are kept with their node and matched again later.
-- Nothing here touches audio, sample rows or user metadata.
-- =====================================================================================

CREATE TABLE collection_nodes_new (
    id           INTEGER PRIMARY KEY,
    uuid         TEXT    NOT NULL UNIQUE,
    parent_id    INTEGER REFERENCES collection_nodes(id) ON DELETE CASCADE,
    kind         TEXT    NOT NULL CHECK (kind IN ('group','folder','collection','song_project','pack_project','smart_folder')),
    name         TEXT    NOT NULL,
    description  TEXT,
    colour       TEXT    CHECK (colour IS NULL OR (length(colour) = 7 AND substr(colour, 1, 1) = '#')),
    icon_id      INTEGER REFERENCES icons(id) ON DELETE SET NULL,
    collapsed    INTEGER NOT NULL DEFAULT 0 CHECK (collapsed IN (0,1)),
    sort_key     TEXT    NOT NULL,
    tempo_bpm    REAL,
    key_text     TEXT,
    created_at   TEXT    NOT NULL,
    updated_at   TEXT    NOT NULL,
    trashed_at   TEXT
);
INSERT INTO collection_nodes_new (id, uuid, parent_id, kind, name, description, colour, icon_id, collapsed,
                                  sort_key, tempo_bpm, key_text, created_at, updated_at, trashed_at)
SELECT id, uuid, parent_id, kind, name, description, colour, icon_id, collapsed,
       sort_key, tempo_bpm, key_text, created_at, updated_at, trashed_at
  FROM collection_nodes;
DROP TABLE collection_nodes;
ALTER TABLE collection_nodes_new RENAME TO collection_nodes;
CREATE INDEX idx_nodes_parent ON collection_nodes(parent_id, sort_key);

CREATE TRIGGER trg_nodes_not_own_parent_insert BEFORE INSERT ON collection_nodes
WHEN NEW.parent_id IS NOT NULL AND NEW.parent_id = NEW.id
BEGIN
    SELECT RAISE(ABORT, 'a collection node cannot be its own parent');
END;
CREATE TRIGGER trg_nodes_not_own_parent_update BEFORE UPDATE OF parent_id ON collection_nodes
WHEN NEW.parent_id IS NOT NULL AND NEW.parent_id = NEW.id
BEGIN
    SELECT RAISE(ABORT, 'a collection node cannot be its own parent');
END;
CREATE TRIGGER trg_nodes_leaf_parent_insert BEFORE INSERT ON collection_nodes
WHEN NEW.parent_id IS NOT NULL
 AND (SELECT kind FROM collection_nodes WHERE id = NEW.parent_id) IN ('collection', 'smart_folder')
BEGIN
    SELECT RAISE(ABORT, 'collections and smart folders cannot contain other nodes');
END;
CREATE TRIGGER trg_nodes_leaf_parent_update BEFORE UPDATE OF parent_id ON collection_nodes
WHEN NEW.parent_id IS NOT NULL
 AND (SELECT kind FROM collection_nodes WHERE id = NEW.parent_id) IN ('collection', 'smart_folder')
BEGIN
    SELECT RAISE(ABORT, 'collections and smart folders cannot contain other nodes');
END;
CREATE TRIGGER trg_items_container_insert BEFORE INSERT ON collection_items
WHEN (SELECT kind FROM collection_nodes WHERE id = NEW.node_id) IN ('group', 'smart_folder')
BEGIN
    SELECT RAISE(ABORT, 'groups and smart folders do not hold samples');
END;
CREATE TRIGGER trg_items_container_update BEFORE UPDATE OF node_id ON collection_items
WHEN (SELECT kind FROM collection_nodes WHERE id = NEW.node_id) IN ('group', 'smart_folder')
BEGIN
    SELECT RAISE(ABORT, 'groups and smart folders do not hold samples');
END;

ALTER TABLE saved_queries ADD COLUMN sort_key TEXT;
UPDATE saved_queries
   SET sort_key = (SELECT 'a' || printf('%06d', r.rn)
                     FROM (SELECT id, row_number() OVER (ORDER BY name COLLATE NOCASE, id) AS rn
                             FROM saved_queries WHERE node_id IS NULL) AS r
                    WHERE r.id = saved_queries.id)
 WHERE node_id IS NULL;
CREATE INDEX idx_saved_searches_order ON saved_queries(sort_key) WHERE node_id IS NULL;

CREATE TABLE collection_pending_items (
    id               INTEGER PRIMARY KEY,
    node_id          INTEGER NOT NULL REFERENCES collection_nodes(id) ON DELETE CASCADE,
    sort_key         TEXT    NOT NULL,
    reference_json   TEXT    NOT NULL CHECK (json_valid(reference_json)),   -- the item as in the backup
    reason           TEXT    NOT NULL,                                      -- why it did not match
    created_at       TEXT    NOT NULL,
    last_checked_at  TEXT
);
CREATE INDEX idx_pending_items_node ON collection_pending_items(node_id, sort_key);
