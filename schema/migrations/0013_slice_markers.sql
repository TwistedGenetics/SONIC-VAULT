-- =====================================================================================
-- PROPOSAL (Stream C, for D-40): slice markers of a virtual sample. Not a migration yet:
-- the lead is the single schema and migration owner (D-29) and assigns the number.
-- Applies on top of the current schema (0001 sonic_vault.sql + 0002 .. 0008).
-- Checked by tests/streams/editor/tools/check_slice_storage.py.
--
-- D-40: breakbeat slices become independent, non-destructive virtual samples. Each slice is
-- an ordinary virtual sample with its own recipe (region = the slice, every other stage as
-- the sliced sample; EditSession::sliceRecipes), so it needs no new table. What needs one
-- is the set of markers itself:
--   * markers are not render input: moving one must not change the sliced sample's recipe
--     or its hash (ADR proposal P-7), so they are not a recipe member;
--   * they exist before any slice is made, are edited one by one and can be many (64+);
--   * the app must know which marker made which slice, so that moving a marker can offer
--     to save a NEW version of that slice (virtual_recipe_history), never to rewrite it.
-- A slice's end is the next marker, or the sliced sample's region end for the last one.
-- =====================================================================================

CREATE TABLE virtual_slices (                          -- slice markers of a virtual sample (not render input)
    virtual_id        INTEGER NOT NULL REFERENCES virtual_samples(id) ON DELETE CASCADE,   -- the sliced sample
    seq               INTEGER NOT NULL CHECK (seq >= 0),                                   -- 0-based, in source order
    start_frame       INTEGER NOT NULL CHECK (start_frame >= 0),                           -- source frames (C1)
    detector          TEXT    NOT NULL CHECK (detector IN ('beat_grid', 'equal', 'user')
                                              OR detector GLOB '[a-z]*.[a-z]*/[0-9]*'),   -- e.g. 'tg.onset.flux/1'
    sensitivity       REAL    CHECK (sensitivity IS NULL OR (sensitivity >= 0 AND sensitivity <= 1)),
    strength          REAL    CHECK (strength IS NULL OR (strength >= 0 AND strength <= 1)),  -- onset strength when detected
    slice_virtual_id  INTEGER UNIQUE REFERENCES virtual_samples(id) ON DELETE SET NULL,    -- the virtual sample made from it
    created_at        TEXT    NOT NULL,
    PRIMARY KEY (virtual_id, seq),
    UNIQUE (virtual_id, start_frame),
    CHECK (slice_virtual_id IS NULL OR slice_virtual_id <> virtual_id)
) WITHOUT ROWID;
CREATE INDEX idx_virtual_slices_made ON virtual_slices(slice_virtual_id) WHERE slice_virtual_id IS NOT NULL;
