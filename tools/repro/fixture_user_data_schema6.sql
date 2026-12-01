-- State added to the schema 6 fixture (build 8a1adc45b0ef, the owner's round 10 test build) after
-- that build has migrated and scanned it (make_schema_fixtures.sh). Schema 6 adds no new kind of data
-- you can edit, so this file only reproduces the volume state that the SV-R38 follow-up points to:
-- a library whose volume row was recorded with an identity that the mount-point list never reports
-- again (on macOS, the Data volume's UUID for a library in the home folder, while "/" reports the
-- system volume). Build 8a1adc45b0ef never matched such a row, so it stayed 'unknown'.
-- This is a constructed state for the regression test, not data from the owner's library.
UPDATE volumes SET volume_uuid = 'FIXTURE-DATA-VOLUME-UUID-NOT-REPORTED-BY-ANY-MOUNT', storage_kind = 'unknown', storage_evidence = NULL;
