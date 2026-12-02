-- =====================================================================================
-- Sonic Vault — database schema, migration 0001 (approved with the Phase 0 architecture, 2026-11-30)
-- Twisted Genetics. SQLite >= 3.43 (FTS5, JSON1, contentless_delete).
--
-- Connection settings applied by the application on every open (not stored in the file):
--   PRAGMA journal_mode = WAL;   PRAGMA synchronous = NORMAL;   PRAGMA foreign_keys = ON;
--   PRAGMA busy_timeout = 5000;  PRAGMA temp_store = MEMORY;    PRAGMA mmap_size = 268435456;
--
-- Conventions
--   * Integer surrogate keys for joins; UUIDs (TEXT, canonical lowercase) for anything that
--     leaves the database (exports, portable collections, backups).
--   * Timestamps are ISO-8601 UTC text ('2026-11-30T14:03:00.000Z').
--   * Hashes are BLOBs: xxh3-128 = 16 bytes (identity), SHA-256 = 32 bytes (recipes).
--   * Audio is NEVER stored here. Derived binary data (peaks, spectrograms, renders, ANN
--     indexes) lives in the cache directory and is referenced by cache key.
--   * Rows for original samples are never deleted automatically (missing/offline files keep
--     their rows, classifications, collections and recipes — spec §23).
-- =====================================================================================

-- -------------------------------------------------------------------------------------
-- 0. Meta
-- -------------------------------------------------------------------------------------
CREATE TABLE schema_migrations (
    version      INTEGER PRIMARY KEY,
    name         TEXT    NOT NULL,
    checksum     TEXT    NOT NULL,            -- SHA-256 of the migration script
    applied_at   TEXT    NOT NULL
);

CREATE TABLE app_meta (                        -- database UUID, created-by version, last integrity check, ...
    key          TEXT PRIMARY KEY,
    value        TEXT NOT NULL
) WITHOUT ROWID;

-- -------------------------------------------------------------------------------------
-- 1. Storage: volumes, libraries, folders
-- -------------------------------------------------------------------------------------
CREATE TABLE volumes (
    id               INTEGER PRIMARY KEY,
    volume_uuid      TEXT UNIQUE,              -- macOS volume UUID; NULL for shares without one
    name             TEXT    NOT NULL,
    fs_type          TEXT,                     -- apfs, hfs, exfat, smbfs, ...
    is_removable     INTEGER NOT NULL DEFAULT 0 CHECK (is_removable IN (0,1)),
    is_network       INTEGER NOT NULL DEFAULT 0 CHECK (is_network IN (0,1)),
    capacity_bytes   INTEGER,
    last_mount_path  TEXT,                     -- e.g. /Volumes/SAMPLES SSD (a hint, not identity)
    state            TEXT    NOT NULL DEFAULT 'online' CHECK (state IN ('online','offline','unknown')),
    last_seen_at     TEXT
);

CREATE TABLE libraries (
    id                 INTEGER PRIMARY KEY,
    uuid               TEXT    NOT NULL UNIQUE,
    name               TEXT    NOT NULL,
    volume_id          INTEGER NOT NULL REFERENCES volumes(id),
    root_rel_path      TEXT    NOT NULL,       -- relative to the volume mount point ('' = whole volume)
    root_bookmark      BLOB,                   -- security-scoped bookmark (macOS)
    monitor_changes    INTEGER NOT NULL DEFAULT 1 CHECK (monitor_changes IN (0,1)),
    analysis_priority  INTEGER NOT NULL DEFAULT 0,
    state              TEXT    NOT NULL DEFAULT 'online'
                       CHECK (state IN ('online','offline','scanning','paused','error')),
    added_at           TEXT    NOT NULL,
    last_full_scan_at  TEXT,
    UNIQUE (volume_id, root_rel_path)
);

CREATE TABLE manufacturers (
    id     INTEGER PRIMARY KEY,
    name   TEXT NOT NULL UNIQUE COLLATE NOCASE
);

-- Source packs found in libraries (third-party or own). NOT the same as pack *projects* (§18).
CREATE TABLE packs (
    id               INTEGER PRIMARY KEY,
    name             TEXT    NOT NULL,
    manufacturer_id  INTEGER REFERENCES manufacturers(id),
    genre_hint       TEXT,
    licence_note     TEXT,                     -- F-23: where it came from / EULA reference
    source           TEXT    NOT NULL CHECK (source IN ('folder','embedded','user')),
    UNIQUE (name, manufacturer_id)
);

-- Mirror of the on-disk directory tree (browsable while the volume is offline).
CREATE TABLE folders (
    id          INTEGER PRIMARY KEY,
    library_id  INTEGER NOT NULL REFERENCES libraries(id) ON DELETE CASCADE,
    parent_id   INTEGER REFERENCES folders(id) ON DELETE CASCADE,
    name        TEXT    NOT NULL,
    rel_path    TEXT    NOT NULL,              -- relative to library root, '/'-separated, '' = root
    depth       INTEGER NOT NULL,
    pack_id     INTEGER REFERENCES packs(id),
    UNIQUE (library_id, rel_path)
);
CREATE INDEX idx_folders_parent ON folders(parent_id);

-- -------------------------------------------------------------------------------------
-- 2. Original samples
-- -------------------------------------------------------------------------------------
CREATE TABLE sample_files (
    id                INTEGER PRIMARY KEY,
    uuid              TEXT    NOT NULL UNIQUE,
    library_id        INTEGER NOT NULL REFERENCES libraries(id),
    folder_id         INTEGER NOT NULL REFERENCES folders(id),
    rel_path          TEXT    NOT NULL,        -- relative to library root
    filename          TEXT    NOT NULL,
    extension         TEXT    NOT NULL,        -- lower case, no dot
    bookmark          BLOB,                    -- per-file bookmark, created lazily (e.g. when collected)
    file_id           INTEGER,                 -- inode / file reference number (move detection hint)
    size_bytes        INTEGER NOT NULL,
    mtime_ns          INTEGER NOT NULL,
    content_hash      BLOB CHECK (content_hash IS NULL OR length(content_hash) = 16),  -- xxh3-128 of bytes
    audio_hash        BLOB CHECK (audio_hash   IS NULL OR length(audio_hash)   = 16),  -- xxh3-128 of canonical PCM
    container         TEXT,                    -- wav, aiff, flac, mp3, m4a, ogg, caf, rx2
    codec             TEXT,                    -- pcm_s24le, pcm_f32le, flac, mp3, aac, alac, vorbis, ...
    sample_rate       INTEGER,
    bit_depth         INTEGER,                 -- NULL for lossy codecs
    is_float          INTEGER CHECK (is_float IN (0,1)),
    channels          INTEGER,
    frames            INTEGER,
    duration_ms       INTEGER,
    embedded_root_midi INTEGER,                -- from smpl/inst/acid chunks when present
    embedded_bpm      REAL,
    embedded_loop     TEXT,                    -- JSON: loop points from the file, if any
    status            TEXT    NOT NULL DEFAULT 'discovered'
                      CHECK (status IN ('discovered','probed','analysed','offline','missing',
                                        'corrupt','unsupported','quarantined','trashed')),
    scan_stage        INTEGER NOT NULL DEFAULT 0 CHECK (scan_stage BETWEEN 0 AND 4),
                      -- 0 discovered, 1 probed, 2 decoded+hashed+peaks, 3 DSP features, 4 embedded
    pack_id           INTEGER REFERENCES packs(id),
    first_seen_at     TEXT    NOT NULL,
    last_seen_at      TEXT    NOT NULL,
    last_probed_at    TEXT,
    last_analysed_at  TEXT,
    error_code        TEXT,
    error_detail      TEXT,
    UNIQUE (library_id, rel_path)
);
CREATE INDEX idx_samples_folder        ON sample_files(folder_id, filename);
CREATE INDEX idx_samples_content_hash  ON sample_files(content_hash) WHERE content_hash IS NOT NULL;
CREATE INDEX idx_samples_audio_hash    ON sample_files(audio_hash)   WHERE audio_hash   IS NOT NULL;
CREATE INDEX idx_samples_status        ON sample_files(status, scan_stage);
CREATE INDEX idx_samples_duration      ON sample_files(duration_ms);
CREATE INDEX idx_samples_format        ON sample_files(extension, bit_depth, sample_rate);
CREATE INDEX idx_samples_channels      ON sample_files(channels);
CREATE INDEX idx_samples_pack          ON sample_files(pack_id);
CREATE INDEX idx_samples_first_seen    ON sample_files(first_seen_at);

-- -------------------------------------------------------------------------------------
-- 3. Signal measurements (DSP). Typed columns for everything searchable; extra_json for the
--    long tail. One row per sample for the CURRENT feature algorithm version.
-- -------------------------------------------------------------------------------------
CREATE TABLE sample_features (
    sample_id               INTEGER PRIMARY KEY REFERENCES sample_files(id) ON DELETE CASCADE,
    algo_version            TEXT    NOT NULL,          -- e.g. 'features/1.0.0'
    analysed_at             TEXT    NOT NULL,
    -- levels and dynamics
    peak_dbfs               REAL,
    true_peak_dbtp          REAL,
    rms_dbfs                REAL,
    loudness_lufs           REAL,                      -- integrated (gated); NULL if too short
    loudness_max_momentary  REAL,                      -- max 400 ms loudness (used for short one-shots)
    loudness_range_lu       REAL,
    crest_factor_db         REAL,
    dynamic_range_db        REAL,
    dc_offset               REAL,                      -- mean, linear, worst channel
    clipped_samples         INTEGER,                   -- runs at or above full scale
    lead_silence_ms         REAL,
    tail_silence_ms         REAL,
    noise_floor_dbfs        REAL,
    -- spectral (over active frames)
    spectral_centroid_hz    REAL,
    spectral_bandwidth_hz   REAL,
    spectral_rolloff_hz     REAL,                      -- 85 % energy
    spectral_flatness       REAL,
    spectral_flux           REAL,
    zero_crossing_rate      REAL,
    energy_low              REAL,                      -- share < 200 Hz
    energy_mid              REAL,                      -- 200 Hz – 4 kHz
    energy_high             REAL,                      -- > 4 kHz
    harmonicity             REAL,                      -- 0..1 harmonic-to-noise
    -- envelope and transients
    attack_ms               REAL,
    decay_ms                REAL,                      -- peak to -20 dB
    onset_count             INTEGER,
    transient_strength      REAL,
    one_shot_likelihood     REAL,
    loop_likelihood         REAL,
    loop_seam_score         REAL,                      -- end→start continuity 0..1
    -- pitch (gated)
    f0_hz                   REAL,
    f0_confidence           REAL,
    pitch_stability_cents   REAL,
    detected_midi           REAL,                      -- fractional MIDI note (69.0 = A4)
    pitch_gate              TEXT,                      -- 'ok' or reason: 'too_short','atonal','unstable'
    -- tonality (gated)
    key_tonic               INTEGER CHECK (key_tonic IS NULL OR key_tonic BETWEEN 0 AND 11),
    key_mode                TEXT    CHECK (key_mode IS NULL OR key_mode IN ('major','minor')),
    key_confidence          REAL,
    key_gate                TEXT,
    -- tempo (gated)
    bpm                     REAL,
    bpm_confidence          REAL,
    bpm_candidates          TEXT,                      -- JSON [[bpm, score], ...] incl. half/double
    beats_in_file           REAL,
    bpm_gate                TEXT,
    -- stereo
    stereo_correlation      REAL,
    stereo_width            REAL,
    is_dual_mono            INTEGER CHECK (is_dual_mono IN (0,1)),
    mono_compat_loss_db     REAL,
    extra_json              TEXT CHECK (extra_json IS NULL OR json_valid(extra_json))
);
CREATE INDEX idx_feat_midi      ON sample_features(detected_midi) WHERE pitch_gate = 'ok';
CREATE INDEX idx_feat_bpm       ON sample_features(bpm)           WHERE bpm_gate   = 'ok';
CREATE INDEX idx_feat_clipping  ON sample_features(clipped_samples) WHERE clipped_samples > 0;
CREATE INDEX idx_feat_centroid  ON sample_features(spectral_centroid_hz);
CREATE INDEX idx_feat_attack    ON sample_features(attack_ms);
CREATE INDEX idx_feat_loudness  ON sample_features(loudness_max_momentary);
CREATE INDEX idx_feat_width     ON sample_features(stereo_width);

-- -------------------------------------------------------------------------------------
-- 4. Classification with provenance
--    assertions        = every piece of evidence ever produced (audit trail, fusion input)
--    sample_attributes = the RESOLVED single-valued attributes the UI and search use
--    sample_labels     = the RESOLVED multi-valued taxonomy labels (categories, characters, genres)
--    Automatic writers may only replace rows whose source is NOT user_confirmed/user_override
--    and that are not locked. Enforced in code AND by the triggers at the end of this file.
-- -------------------------------------------------------------------------------------
CREATE TABLE attribute_defs (
    key          TEXT PRIMARY KEY,                     -- root_note, key, bpm, one_shot, processed, ...
    value_type   TEXT NOT NULL CHECK (value_type IN ('text','int','real','bool','midi_note','musical_key')),
    description  TEXT NOT NULL
) WITHOUT ROWID;

CREATE TABLE assertions (
    id             INTEGER PRIMARY KEY,
    sample_id      INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    subject        TEXT    NOT NULL,                   -- attribute key, or 'label' for taxonomy labels
    taxon_id       INTEGER REFERENCES taxonomy(id),    -- when subject = 'label'
    value_text     TEXT,
    value_num      REAL,
    source         TEXT    NOT NULL CHECK (source IN ('filename','folder','embedded','dsp','ai',
                                                      'user_confirmed','user_override')),
    confidence     REAL    CHECK (confidence IS NULL OR (confidence >= 0 AND confidence <= 1)),
    producer       TEXT    NOT NULL,                   -- 'name-parser/1.2', 'pitch/2.0', 'clap-head/2026.11', 'user'
    evidence_json  TEXT    CHECK (evidence_json IS NULL OR json_valid(evidence_json)),
    created_at     TEXT    NOT NULL,
    superseded_at  TEXT                                -- set when a newer run of the same producer replaces it
);
CREATE INDEX idx_assert_live ON assertions(sample_id, subject) WHERE superseded_at IS NULL;

CREATE TABLE sample_attributes (
    sample_id     INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    attr_key      TEXT    NOT NULL REFERENCES attribute_defs(key),
    value_text    TEXT,
    value_num     REAL,
    value_state   TEXT    NOT NULL DEFAULT 'known' CHECK (value_state IN ('known','unknown','not_applicable')),
    source        TEXT    NOT NULL CHECK (source IN ('filename','folder','embedded','dsp','ai','fused',
                                                     'user_confirmed','user_override')),
    confidence    REAL,
    locked        INTEGER NOT NULL DEFAULT 0 CHECK (locked IN (0,1)),
    has_conflict  INTEGER NOT NULL DEFAULT 0 CHECK (has_conflict IN (0,1)),  -- sources disagree
    updated_at    TEXT    NOT NULL,
    PRIMARY KEY (sample_id, attr_key)
) WITHOUT ROWID;
CREATE INDEX idx_attr_num  ON sample_attributes(attr_key, value_num,  sample_id);
CREATE INDEX idx_attr_text ON sample_attributes(attr_key, value_text, sample_id);
CREATE INDEX idx_attr_conflict ON sample_attributes(has_conflict) WHERE has_conflict = 1;

CREATE TABLE taxonomy (
    id          INTEGER PRIMARY KEY,
    kind        TEXT    NOT NULL CHECK (kind IN ('category','characteristic','genre')),
    parent_id   INTEGER REFERENCES taxonomy(id),
    slug        TEXT    NOT NULL,                      -- 'drums.kick.909'
    name        TEXT    NOT NULL,                      -- '909 kick'
    synonyms    TEXT    CHECK (synonyms IS NULL OR json_valid(synonyms)),   -- name-parser vocabulary
    builtin     INTEGER NOT NULL DEFAULT 1 CHECK (builtin IN (0,1)),
    sort_order  INTEGER NOT NULL DEFAULT 0,
    UNIQUE (kind, slug)
);
CREATE INDEX idx_taxonomy_parent ON taxonomy(parent_id);

CREATE TABLE sample_labels (
    sample_id   INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    taxon_id    INTEGER NOT NULL REFERENCES taxonomy(id),
    state       TEXT    NOT NULL DEFAULT 'active' CHECK (state IN ('active','rejected')),
                -- 'rejected' = the user removed it; automation must never re-add it (spec §2.7)
    source      TEXT    NOT NULL CHECK (source IN ('filename','folder','embedded','dsp','ai','fused',
                                                   'user_confirmed','user_override')),
    confidence  REAL,
    is_primary  INTEGER NOT NULL DEFAULT 0 CHECK (is_primary IN (0,1)),
    locked      INTEGER NOT NULL DEFAULT 0 CHECK (locked IN (0,1)),
    updated_at  TEXT    NOT NULL,
    PRIMARY KEY (sample_id, taxon_id)
) WITHOUT ROWID;
CREATE INDEX idx_labels_taxon   ON sample_labels(taxon_id, sample_id) WHERE state = 'active';
CREATE INDEX idx_labels_review  ON sample_labels(confidence) WHERE state = 'active' AND source IN ('ai','fused','filename','folder');

CREATE TABLE tags (
    id      INTEGER PRIMARY KEY,
    name    TEXT NOT NULL UNIQUE COLLATE NOCASE,
    colour  TEXT
);
CREATE TABLE sample_tags (
    sample_id   INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    tag_id      INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,
    source      TEXT    NOT NULL CHECK (source IN ('user','ai','filename','folder','embedded')),
    confidence  REAL,
    PRIMARY KEY (sample_id, tag_id)
) WITHOUT ROWID;
CREATE INDEX idx_sample_tags_tag ON sample_tags(tag_id, sample_id);

CREATE TABLE sample_user (
    sample_id    INTEGER PRIMARY KEY REFERENCES sample_files(id) ON DELETE CASCADE,
    rating       INTEGER CHECK (rating IS NULL OR rating BETWEEN 0 AND 5),
    favourite    INTEGER NOT NULL DEFAULT 0 CHECK (favourite IN (0,1)),
    colour       TEXT,
    notes        TEXT,
    licence_note TEXT,
    updated_at   TEXT NOT NULL
);
CREATE INDEX idx_user_fav    ON sample_user(favourite) WHERE favourite = 1;
CREATE INDEX idx_user_rating ON sample_user(rating)    WHERE rating > 0;

-- Corrections become labelled data for the personal head (§7). Never applied to the base model.
CREATE TABLE label_feedback (
    id            INTEGER PRIMARY KEY,
    sample_id     INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    subject       TEXT    NOT NULL,
    taxon_id      INTEGER REFERENCES taxonomy(id),
    old_value     TEXT,
    new_value     TEXT,
    action        TEXT    NOT NULL CHECK (action IN ('confirm','override','reject','lock','unlock')),
    created_at    TEXT    NOT NULL,
    used_in_model INTEGER REFERENCES ml_models(id)      -- personal-head version that consumed it
);

-- -------------------------------------------------------------------------------------
-- 5. Full-text search (contentless; the app writes pre-tokenised text:
--    'Dark_Jungle_Reese_Bass_F#_174' -> 'dark jungle reese bass f# fsharp note_fs 174 bpm_174')
-- -------------------------------------------------------------------------------------
CREATE VIRTUAL TABLE sample_fts USING fts5(
    name, folders, pack, labels, tags, notes,
    content = '', contentless_delete = 1,
    tokenize = 'unicode61 remove_diacritics 2 tokenchars ''#''',
    prefix = '2 3'
);

-- -------------------------------------------------------------------------------------
-- 6. Machine learning: models, embeddings, similarity features, ANN index files
-- -------------------------------------------------------------------------------------
CREATE TABLE ml_models (
    id            INTEGER PRIMARY KEY,
    name          TEXT    NOT NULL,
    version       TEXT    NOT NULL,
    role          TEXT    NOT NULL CHECK (role IN ('embedding','text_embedding','head','personal_head','tagger','beats','pitch')),
    sha256        TEXT    NOT NULL,
    licence       TEXT    NOT NULL,                    -- SPDX id or 'LicenseRef-...'
    dims          INTEGER,
    file_rel_path TEXT,                                -- relative to the models directory
    parent_id     INTEGER REFERENCES ml_models(id),    -- personal head lineage (rollback)
    active        INTEGER NOT NULL DEFAULT 0 CHECK (active IN (0,1)),
    installed_at  TEXT    NOT NULL,
    UNIQUE (name, version)
);

CREATE TABLE embeddings (
    sample_id   INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    model_id    INTEGER NOT NULL REFERENCES ml_models(id),
    segment     INTEGER NOT NULL DEFAULT -1,           -- -1 = whole file (pooled); >= 0 window/bar index
    dtype       TEXT    NOT NULL CHECK (dtype IN ('f16','f32','i8')),
    vector      BLOB    NOT NULL,
    created_at  TEXT    NOT NULL,
    PRIMARY KEY (sample_id, model_id, segment)
) WITHOUT ROWID;

CREATE TABLE feature_vectors (                         -- specialised similarity modes (§10)
    sample_id    INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    mode         TEXT    NOT NULL CHECK (mode IN ('spectral','transient','tonal','rhythmic','envelope','timbre','pitch_invariant')),
    algo_version TEXT    NOT NULL,
    vector       BLOB    NOT NULL,                     -- float16 array
    PRIMARY KEY (sample_id, mode)
) WITHOUT ROWID;

CREATE TABLE ann_indexes (
    id            INTEGER PRIMARY KEY,
    model_id      INTEGER REFERENCES ml_models(id),
    mode          TEXT    NOT NULL,                    -- 'embedding' or a feature_vectors mode
    rel_path      TEXT    NOT NULL,                    -- cache-relative path of the USearch file
    item_count    INTEGER NOT NULL,
    params_json   TEXT    NOT NULL CHECK (json_valid(params_json)),
    state         TEXT    NOT NULL CHECK (state IN ('building','ready','stale')),
    built_at      TEXT
);

-- -------------------------------------------------------------------------------------
-- 7. Derived-data cache registry (peaks, spectrograms, renders). Files can always be
--    regenerated, except PINNED drag-out renders that external apps may still reference.
-- -------------------------------------------------------------------------------------
CREATE TABLE cache_entries (
    id            INTEGER PRIMARY KEY,
    owner_kind    TEXT    NOT NULL CHECK (owner_kind IN ('original','virtual')),
    owner_id      INTEGER NOT NULL,
    kind          TEXT    NOT NULL CHECK (kind IN ('peaks_overview','peaks_detail','spectrogram',
                                                   'preview_render','dragout_render')),
    cache_key     BLOB    NOT NULL UNIQUE,             -- hash(source identity, recipe hash, algo version, params)
    rel_path      TEXT    NOT NULL,
    bytes         INTEGER NOT NULL,
    algo_version  TEXT    NOT NULL,
    pinned        INTEGER NOT NULL DEFAULT 0 CHECK (pinned IN (0,1)),
    created_at    TEXT    NOT NULL,
    last_used_at  TEXT    NOT NULL
);
CREATE INDEX idx_cache_owner ON cache_entries(owner_kind, owner_id, kind);
CREATE INDEX idx_cache_lru   ON cache_entries(last_used_at) WHERE pinned = 0;

-- -------------------------------------------------------------------------------------
-- 8. Recipes and virtual samples (§16)
-- -------------------------------------------------------------------------------------
CREATE TABLE recipes (                                 -- IMMUTABLE: never UPDATEd (trigger below)
    id              INTEGER PRIMARY KEY,
    hash            BLOB    NOT NULL UNIQUE CHECK (length(hash) = 32),   -- SHA-256 of canonical JSON
    schema_version  TEXT    NOT NULL,                  -- recipe schema version, e.g. '1.0.0'
    render_version  TEXT    NOT NULL,                  -- renderer version the recipe was authored with
    json            TEXT    NOT NULL CHECK (json_valid(json)),
    created_at      TEXT    NOT NULL
);

CREATE TABLE virtual_samples (
    id                    INTEGER PRIMARY KEY,
    uuid                  TEXT    NOT NULL UNIQUE,
    source_sample_id      INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE RESTRICT,
    recipe_id             INTEGER NOT NULL REFERENCES recipes(id),
    name                  TEXT    NOT NULL,            -- 'Reese_Fsharp'
    variation_of_id       INTEGER REFERENCES virtual_samples(id) ON DELETE SET NULL,   -- lineage
    -- derived from the recipe for fast browsing (recomputed when the recipe changes)
    out_duration_ms       INTEGER,
    out_root_midi         INTEGER,
    out_bpm               REAL,
    out_channels          INTEGER,
    rating                INTEGER CHECK (rating IS NULL OR rating BETWEEN 0 AND 5),
    favourite             INTEGER NOT NULL DEFAULT 0 CHECK (favourite IN (0,1)),
    colour                TEXT,
    notes                 TEXT,
    created_at            TEXT    NOT NULL,
    updated_at            TEXT    NOT NULL,
    trashed_at            TEXT                         -- in-app "Recently deleted" (recoverable)
);
CREATE INDEX idx_virtual_source ON virtual_samples(source_sample_id);
CREATE INDEX idx_virtual_recipe ON virtual_samples(recipe_id);

CREATE TABLE virtual_recipe_history (                  -- every saved state of a virtual sample (undo across sessions)
    virtual_id  INTEGER NOT NULL REFERENCES virtual_samples(id) ON DELETE CASCADE,
    seq         INTEGER NOT NULL,
    recipe_id   INTEGER NOT NULL REFERENCES recipes(id),
    saved_at    TEXT    NOT NULL,
    note        TEXT,
    PRIMARY KEY (virtual_id, seq)
) WITHOUT ROWID;

CREATE TABLE virtual_labels (                          -- overrides; otherwise labels are inherited from the source
    virtual_id  INTEGER NOT NULL REFERENCES virtual_samples(id) ON DELETE CASCADE,
    taxon_id    INTEGER NOT NULL REFERENCES taxonomy(id),
    state       TEXT    NOT NULL DEFAULT 'active' CHECK (state IN ('active','rejected')),
    PRIMARY KEY (virtual_id, taxon_id)
) WITHOUT ROWID;

CREATE TABLE virtual_tags (
    virtual_id  INTEGER NOT NULL REFERENCES virtual_samples(id) ON DELETE CASCADE,
    tag_id      INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE,
    PRIMARY KEY (virtual_id, tag_id)
) WITHOUT ROWID;

-- -------------------------------------------------------------------------------------
-- 9. Collections: virtual folders, song projects, pack projects, smart folders (§17)
-- -------------------------------------------------------------------------------------
CREATE TABLE collection_nodes (
    id           INTEGER PRIMARY KEY,
    uuid         TEXT    NOT NULL UNIQUE,
    parent_id    INTEGER REFERENCES collection_nodes(id) ON DELETE CASCADE,
    kind         TEXT    NOT NULL CHECK (kind IN ('folder','song_project','pack_project','smart_folder')),
    name         TEXT    NOT NULL,
    description  TEXT,
    colour       TEXT,
    sort_key     TEXT    NOT NULL,                     -- fractional index: reorder = rewrite one row
    tempo_bpm    REAL,                                 -- song projects: audition tempo source
    key_text     TEXT,
    created_at   TEXT    NOT NULL,
    updated_at   TEXT    NOT NULL,
    trashed_at   TEXT
);
CREATE INDEX idx_nodes_parent ON collection_nodes(parent_id, sort_key);

CREATE TABLE collection_items (
    id            INTEGER PRIMARY KEY,
    node_id       INTEGER NOT NULL REFERENCES collection_nodes(id) ON DELETE CASCADE,
    item_kind     TEXT    NOT NULL CHECK (item_kind IN ('original','virtual')),
    sample_id     INTEGER REFERENCES sample_files(id)    ON DELETE RESTRICT,
    virtual_id    INTEGER REFERENCES virtual_samples(id) ON DELETE RESTRICT,
    sort_key      TEXT    NOT NULL,
    display_name  TEXT,                                -- optional per-collection name
    added_at      TEXT    NOT NULL,
    CHECK ((item_kind = 'original' AND sample_id IS NOT NULL AND virtual_id IS NULL)
        OR (item_kind = 'virtual'  AND virtual_id IS NOT NULL AND sample_id IS NULL))
);
CREATE INDEX idx_items_node    ON collection_items(node_id, sort_key);
CREATE INDEX idx_items_sample  ON collection_items(sample_id)  WHERE sample_id  IS NOT NULL;
CREATE INDEX idx_items_virtual ON collection_items(virtual_id) WHERE virtual_id IS NOT NULL;

CREATE TABLE saved_queries (                            -- saved searches and smart-folder definitions
    id          INTEGER PRIMARY KEY,
    node_id     INTEGER UNIQUE REFERENCES collection_nodes(id) ON DELETE CASCADE,   -- set for smart folders
    name        TEXT    NOT NULL,
    query_json  TEXT    NOT NULL CHECK (json_valid(query_json)),
    created_at  TEXT    NOT NULL,
    updated_at  TEXT    NOT NULL
);

CREATE TABLE pack_projects (                            -- §18, one per pack_project node
    node_id              INTEGER PRIMARY KEY REFERENCES collection_nodes(id) ON DELETE CASCADE,
    pack_name            TEXT    NOT NULL,
    manufacturer         TEXT,
    version              TEXT,
    description          TEXT,
    genre                TEXT,
    artwork_rel_path     TEXT,
    naming_template      TEXT    NOT NULL,             -- '{pack_short}_{category}_{root}_{n:03}'
    numbering_json       TEXT    CHECK (numbering_json IS NULL OR json_valid(numbering_json)),
    export_settings_json TEXT    NOT NULL CHECK (json_valid(export_settings_json)),
    updated_at           TEXT    NOT NULL
);

-- -------------------------------------------------------------------------------------
-- 10. Export (§19), drag-out, physical file operations (§22)
-- -------------------------------------------------------------------------------------
CREATE TABLE export_jobs (
    id                    INTEGER PRIMARY KEY,
    uuid                  TEXT    NOT NULL UNIQUE,
    source_node_id        INTEGER REFERENCES collection_nodes(id) ON DELETE SET NULL,
    destination_path      TEXT    NOT NULL,
    destination_bookmark  BLOB,
    settings_json         TEXT    NOT NULL CHECK (json_valid(settings_json)),
    state                 TEXT    NOT NULL CHECK (state IN ('pending','running','cancelled','completed',
                                                            'completed_with_errors','failed')),
    started_at            TEXT,
    finished_at           TEXT,
    report_json           TEXT    CHECK (report_json IS NULL OR json_valid(report_json))
);

CREATE TABLE export_items (
    id               INTEGER PRIMARY KEY,
    job_id           INTEGER NOT NULL REFERENCES export_jobs(id) ON DELETE CASCADE,
    item_kind        TEXT    NOT NULL CHECK (item_kind IN ('original','virtual')),
    sample_id        INTEGER REFERENCES sample_files(id),
    virtual_id       INTEGER REFERENCES virtual_samples(id),
    recipe_hash      BLOB,                             -- pinned recipe actually rendered
    method           TEXT    NOT NULL CHECK (method IN ('copy','render')),
    output_rel_path  TEXT    NOT NULL,
    state            TEXT    NOT NULL CHECK (state IN ('pending','done','skipped','failed','cancelled')),
    error_code       TEXT,
    error_detail     TEXT,
    output_hash      BLOB,
    output_bytes     INTEGER
);
CREATE INDEX idx_export_items_job ON export_items(job_id, state);

CREATE TABLE file_operations (                          -- audit log of every confirmed physical operation
    id            INTEGER PRIMARY KEY,
    op            TEXT    NOT NULL CHECK (op IN ('copy','move','rename','trash','delete')),
    sample_id     INTEGER REFERENCES sample_files(id),
    from_path     TEXT    NOT NULL,
    to_path       TEXT,
    confirmed_at  TEXT    NOT NULL,
    finished_at   TEXT,
    result        TEXT    NOT NULL CHECK (result IN ('ok','failed','cancelled')),
    detail        TEXT
);

-- -------------------------------------------------------------------------------------
-- 11. Duplicates (§21) — suggestions only, never automatic deletion
-- -------------------------------------------------------------------------------------
CREATE TABLE duplicate_groups (
    id          INTEGER PRIMARY KEY,
    kind        TEXT    NOT NULL CHECK (kind IN ('exact','audio','near')),
    created_at  TEXT    NOT NULL,
    reviewed    INTEGER NOT NULL DEFAULT 0 CHECK (reviewed IN (0,1)),
    dismissed   INTEGER NOT NULL DEFAULT 0 CHECK (dismissed IN (0,1))
);
CREATE TABLE duplicate_members (
    group_id   INTEGER NOT NULL REFERENCES duplicate_groups(id) ON DELETE CASCADE,
    sample_id  INTEGER NOT NULL REFERENCES sample_files(id) ON DELETE CASCADE,
    score      REAL,
    relation   TEXT CHECK (relation IS NULL OR relation IN ('identical','same_audio','gain','trim','pitch',
                                                            'resample','encoding','processed')),
    PRIMARY KEY (group_id, sample_id)
) WITHOUT ROWID;
CREATE INDEX idx_dup_sample ON duplicate_members(sample_id);

-- -------------------------------------------------------------------------------------
-- 12. Scanning, history, undo journal
-- -------------------------------------------------------------------------------------
CREATE TABLE scan_jobs (
    id                INTEGER PRIMARY KEY,
    library_id        INTEGER NOT NULL REFERENCES libraries(id) ON DELETE CASCADE,
    kind              TEXT    NOT NULL CHECK (kind IN ('full','incremental','watch','reanalyse')),
    state             TEXT    NOT NULL CHECK (state IN ('queued','running','paused','cancelled','completed','failed')),
    files_discovered  INTEGER NOT NULL DEFAULT 0,
    files_probed      INTEGER NOT NULL DEFAULT 0,
    files_analysed    INTEGER NOT NULL DEFAULT 0,
    files_failed      INTEGER NOT NULL DEFAULT 0,
    started_at        TEXT,
    updated_at        TEXT,
    finished_at       TEXT
);
CREATE TABLE scan_errors (
    id          INTEGER PRIMARY KEY,
    job_id      INTEGER NOT NULL REFERENCES scan_jobs(id) ON DELETE CASCADE,
    sample_id   INTEGER REFERENCES sample_files(id) ON DELETE CASCADE,
    rel_path    TEXT    NOT NULL,
    stage       TEXT    NOT NULL,
    error_code  TEXT    NOT NULL,
    detail      TEXT,
    at          TEXT    NOT NULL
);

CREATE TABLE play_history (                             -- trimmed to the last N entries by the app
    id          INTEGER PRIMARY KEY,
    item_kind   TEXT NOT NULL CHECK (item_kind IN ('original','virtual')),
    sample_id   INTEGER REFERENCES sample_files(id) ON DELETE CASCADE,
    virtual_id  INTEGER REFERENCES virtual_samples(id) ON DELETE CASCADE,
    played_at   TEXT NOT NULL
);
CREATE INDEX idx_play_history_time ON play_history(played_at);

CREATE TABLE command_journal (                          -- app-wide undo/redo (A-14)
    id            INTEGER PRIMARY KEY,
    session_uuid  TEXT    NOT NULL,
    command       TEXT    NOT NULL,
    payload_json  TEXT    NOT NULL CHECK (json_valid(payload_json)),
    inverse_json  TEXT    NOT NULL CHECK (json_valid(inverse_json)),
    at            TEXT    NOT NULL,
    undone        INTEGER NOT NULL DEFAULT 0 CHECK (undone IN (0,1))
);

-- -------------------------------------------------------------------------------------
-- 13. Integrity rules as triggers (defence in depth; the code enforces them first)
-- -------------------------------------------------------------------------------------
-- Recipes are immutable.
CREATE TRIGGER trg_recipes_immutable BEFORE UPDATE ON recipes
BEGIN
    SELECT RAISE(ABORT, 'recipes are immutable: insert a new recipe instead');
END;

-- Automatic sources may not overwrite user values or locked values (spec §2.7).
CREATE TRIGGER trg_attr_protect_user BEFORE UPDATE ON sample_attributes
WHEN (OLD.source IN ('user_confirmed','user_override') OR OLD.locked = 1)
 AND NEW.source NOT IN ('user_confirmed','user_override')
BEGIN
    SELECT RAISE(ABORT, 'automatic update of a user-set or locked attribute refused');
END;

CREATE TRIGGER trg_label_protect_user BEFORE UPDATE ON sample_labels
WHEN (OLD.source IN ('user_confirmed','user_override') OR OLD.locked = 1 OR OLD.state = 'rejected')
 AND NEW.source NOT IN ('user_confirmed','user_override')
BEGIN
    SELECT RAISE(ABORT, 'automatic update of a user-set, locked or rejected label refused');
END;

-- Deleting a collection never deletes audio or virtual samples: only collection rows cascade.
-- (No trigger needed: collection_items references are ON DELETE CASCADE from nodes only.)

-- -------------------------------------------------------------------------------------
-- 14. Convenience view used by the browser (the app generates its own filtered queries)
-- -------------------------------------------------------------------------------------
CREATE VIEW v_browser_originals AS
SELECT s.id, s.uuid, s.filename, s.extension, s.sample_rate, s.bit_depth, s.channels,
       s.duration_ms, s.status, s.pack_id,
       (SELECT t.name FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id
         WHERE l.sample_id = s.id AND l.state = 'active' AND l.is_primary = 1 AND t.kind = 'category' LIMIT 1)
           AS primary_category,
       (SELECT l.confidence FROM sample_labels l
         WHERE l.sample_id = s.id AND l.state = 'active' AND l.is_primary = 1 LIMIT 1) AS category_confidence,
       (SELECT a.value_num FROM sample_attributes a WHERE a.sample_id = s.id AND a.attr_key = 'root_note' AND a.value_state = 'known') AS root_midi,
       (SELECT a.value_text FROM sample_attributes a WHERE a.sample_id = s.id AND a.attr_key = 'key' AND a.value_state = 'known') AS musical_key,
       (SELECT a.value_num FROM sample_attributes a WHERE a.sample_id = s.id AND a.attr_key = 'bpm' AND a.value_state = 'known') AS bpm,
       u.rating, COALESCE(u.favourite, 0) AS favourite
  FROM sample_files s
  LEFT JOIN sample_user u ON u.sample_id = s.id;

-- -------------------------------------------------------------------------------------
-- 15. Seed data
-- -------------------------------------------------------------------------------------
INSERT INTO attribute_defs (key, value_type, description) VALUES
 ('root_note',   'midi_note',   'Assigned root note (MIDI number) of a pitched sample'),
 ('key',         'musical_key', 'Musical key of tonal material, e.g. "F# minor"'),
 ('bpm',         'real',        'Tempo of loop material'),
 ('one_shot',    'bool',        '1 = one-shot, 0 = loop'),
 ('processed',   'bool',        '1 = processed/wet, 0 = dry'),
 ('acoustic',    'bool',        '1 = acoustic, 0 = electronic'),
 ('variation',   'int',         'Variation number parsed from the name'),
 ('genre',       'text',        'Genre (pack/folder/user; AI only for loops, labelled)'),
 ('pack',        'text',        'Source pack name'),
 ('manufacturer','text',        'Source pack manufacturer');

INSERT INTO schema_migrations (version, name, checksum, applied_at)
VALUES (1, '0001_initial', 'filled-in-by-migration-runner', '1970-01-01T00:00:00.000Z');
