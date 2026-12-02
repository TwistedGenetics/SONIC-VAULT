-- 0008 (Phase 1 closeout, SV-R44, decision D-30): the Finder aliases and folder links each library's
-- folder walk follows. Discovery records a file found through a Finder alias under the alias's name
-- ("Breaks alias/Apache.wav"), a path through a file that the system cannot open; this table keeps,
-- per library, each alias (and folder link) the walk followed, so every use of a file opens it by
-- the alias's target (library::SamplePaths, ADR-0010) without asking the file system.
--   item_rel          library-relative path of the alias file or link, as files under it are recorded
--   kind              finder_alias | folder_link (a folder link's files open through the link itself;
--                     it is recorded for its availability and its target's volume)
--   target_kind       folder | file (a Finder alias can point to one file)
--   bookmark          the alias's bookmark data as last read from the alias file (macOS), with which a
--                     target moved or renamed on its volume is found again; NULL for folder links
--   target_path       absolute path of the target when last found (UTF-8)
--   target_volume_id  the volume holding the target (also recorded in `volumes`, refreshed like any)
--   state             available | unavailable (its drive is not connected) | broken (its drive is
--                     connected but the target was not found, or the alias is no longer there)
--   reason            why not available, in plain words (may name a drive; never shown as "missing")
-- Written by scans and refreshed in the background when volumes change; existing libraries get their
-- rows at their next scan (until then their files are opened as before). Nothing else changes: no
-- existing row or column is touched, and the organisation tables (collection_nodes, saved_queries)
-- are left for migration 0009. No triggers or views, so a later table rebuild is unaffected.
CREATE TABLE library_links (
    id               INTEGER PRIMARY KEY,
    library_id       INTEGER NOT NULL REFERENCES libraries(id) ON DELETE CASCADE,
    item_rel         TEXT    NOT NULL CHECK (item_rel <> ''),
    kind             TEXT    NOT NULL CHECK (kind IN ('finder_alias', 'folder_link')),
    target_kind      TEXT    NOT NULL CHECK (target_kind IN ('folder', 'file')),
    bookmark         BLOB,
    target_path      TEXT    NOT NULL,
    target_volume_id INTEGER REFERENCES volumes(id) ON DELETE SET NULL,
    state            TEXT    NOT NULL DEFAULT 'available' CHECK (state IN ('available', 'unavailable', 'broken')),
    reason           TEXT,
    first_seen_at    TEXT    NOT NULL,
    last_seen_at     TEXT    NOT NULL,
    last_resolved_at TEXT    NOT NULL,
    UNIQUE (library_id, item_rel),
    CHECK (kind = 'folder_link' OR bookmark IS NOT NULL),
    CHECK (kind = 'finder_alias' OR target_kind = 'folder')
);
CREATE INDEX idx_library_links_volume ON library_links(target_volume_id);
