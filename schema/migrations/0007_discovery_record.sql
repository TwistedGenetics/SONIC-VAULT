-- 0007 (round 10, SV-R42): each scan keeps what its folder walk saw, so a library that shows fewer
-- files than its folder holds can be explained from the report: directories visited, files seen,
-- audio candidates, files left out with their reasons and examples, and every folder that could not
-- be read with the system's error. JSON written by the scanner (library::DiscoveryReport::toJson).
-- Existing scan records keep NULL (recorded before this build). No other change.
ALTER TABLE scan_jobs ADD COLUMN discovery_json TEXT CHECK (discovery_json IS NULL OR json_valid(discovery_json));
