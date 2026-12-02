-- =====================================================================================
-- Migration 0002 — named groups, collapsible tree state, built-in and custom icons.
-- Owner approvals 2026-11-30 (AP-05): named virtual groups, nested folders, collapsible groups,
-- custom PNG folder/group icons, built-in genre and sample-category icons, custom colours.
--
-- The migration runner executes this with foreign_keys OFF inside one transaction and runs
-- PRAGMA foreign_key_check before committing (SQLite's documented table-rebuild procedure),
-- so rebuilding collection_nodes cannot cascade into collection_items.
-- =====================================================================================

-- Icons. Built-in icons ship in the app and are referenced by key; custom icons are PNG files the
-- user imports, copied into <data folder>/icons/<sha256>.png so the original can move or vanish.
CREATE TABLE icons (
    id             INTEGER PRIMARY KEY,
    kind           TEXT    NOT NULL CHECK (kind IN ('builtin','custom')),
    builtin_key    TEXT    UNIQUE,                 -- 'category.drums', 'genre.jungle', 'ui.folder'
    sha256         TEXT    UNIQUE,                 -- custom PNG content hash (64 hex)
    width          INTEGER,
    height         INTEGER,
    original_name  TEXT,                           -- file name at import, for display only
    created_at     TEXT    NOT NULL,
    CHECK ((kind = 'builtin' AND builtin_key IS NOT NULL AND sha256 IS NULL)
        OR (kind = 'custom'  AND sha256 IS NOT NULL AND length(sha256) = 64))
);

-- Rebuild collection_nodes: add the 'group' kind (named, collapsible sidebar group), an icon and
-- the collapsed state. Groups may hold any node kind; folders nest without limit.
CREATE TABLE collection_nodes_new (
    id           INTEGER PRIMARY KEY,
    uuid         TEXT    NOT NULL UNIQUE,
    parent_id    INTEGER REFERENCES collection_nodes(id) ON DELETE CASCADE,
    kind         TEXT    NOT NULL CHECK (kind IN ('group','folder','song_project','pack_project','smart_folder')),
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
SELECT id, uuid, parent_id, kind, name, description, colour, NULL, 0,
       sort_key, tempo_bpm, key_text, created_at, updated_at, trashed_at
  FROM collection_nodes;
DROP TABLE collection_nodes;
ALTER TABLE collection_nodes_new RENAME TO collection_nodes;
CREATE INDEX idx_nodes_parent ON collection_nodes(parent_id, sort_key);

-- Built-in icon per taxonomy node (categories and genres); children fall back to their parent's.
ALTER TABLE taxonomy ADD COLUMN icon_key TEXT;

-- Library folders (physical tree) can carry a colour and an icon too, and remember collapse state.
ALTER TABLE folders ADD COLUMN colour TEXT;
ALTER TABLE folders ADD COLUMN icon_id INTEGER REFERENCES icons(id) ON DELETE SET NULL;
ALTER TABLE folders ADD COLUMN collapsed INTEGER NOT NULL DEFAULT 1 CHECK (collapsed IN (0,1));
ALTER TABLE libraries ADD COLUMN colour TEXT;

-- Peak data for the browser lives in a separate, rebuildable cache database (decision E-04);
-- this records which peak algorithm produced a sample's cached overview.
ALTER TABLE sample_files ADD COLUMN peaks_version INTEGER;

-- Browsing the whole library sorted by name stops after one page instead of sorting every row.
CREATE INDEX idx_samples_name ON sample_files(filename COLLATE NOCASE);
