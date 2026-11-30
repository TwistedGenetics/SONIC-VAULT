-- 0003: findings from the first real-library test (SV-R13, SV-R14, SV-R16, SV-R19).

-- SV-R19 / SV-R13: library purpose and enable switch. Disabled libraries are not scanned and are
-- hidden from searches; nothing is deleted.
ALTER TABLE libraries ADD COLUMN purpose TEXT NOT NULL DEFAULT 'samples'
    CHECK (purpose IN ('samples', 'reference', 'mixed'));
ALTER TABLE libraries ADD COLUMN enabled INTEGER NOT NULL DEFAULT 1 CHECK (enabled IN (0, 1));

-- SV-R13: primary content type, separate from the instrument category.
ALTER TABLE sample_files ADD COLUMN content_type TEXT
    CHECK (content_type IS NULL OR content_type IN ('one_shot', 'break', 'loop', 'multisample', 'track',
                                                    'dj_mix', 'long_recording', 'unknown'));
ALTER TABLE sample_files ADD COLUMN content_type_confidence REAL;
ALTER TABLE sample_files ADD COLUMN content_type_reason TEXT;     -- short human-readable evidence
ALTER TABLE sample_files ADD COLUMN content_type_user TEXT        -- user override; never replaced by analysis
    CHECK (content_type_user IS NULL OR content_type_user IN ('one_shot', 'break', 'loop', 'multisample', 'track',
                                                              'dj_mix', 'long_recording', 'unknown'));
CREATE INDEX idx_samples_content_type ON sample_files(content_type);

-- SV-R16: clipping classification (thresholds in docs/registers/engineering-issues.md).
ALTER TABLE sample_features ADD COLUMN clip_status TEXT
    CHECK (clip_status IS NULL OR clip_status IN ('none', 'full_scale_peak', 'true_peak_over',
                                                  'suspected_hard_clipping', 'over_full_scale_float', 'inconclusive'));
ALTER TABLE sample_features ADD COLUMN full_scale_samples INTEGER;
ALTER TABLE sample_features ADD COLUMN max_full_scale_run INTEGER;
ALTER TABLE sample_features ADD COLUMN hard_clip_events INTEGER;

-- SV-R14: the one-hour limit (E-16) rejected long recordings as "unsupported". It is replaced by
-- a limit tied to file size; mark those files for analysis again.
UPDATE sample_files SET status = 'discovered', scan_stage = 0, error_code = NULL, error_detail = NULL
 WHERE status = 'unsupported' AND error_code = 'too_long';

-- SV-R13: "vinyl" alone named many release folders ("Vinyl rips") and became Texture.
UPDATE taxonomy SET synonyms = '["crackle", "vinyl crackle", "vinyl noise", "vinyl hiss"]'
 WHERE kind = 'category' AND slug = 'texture';
