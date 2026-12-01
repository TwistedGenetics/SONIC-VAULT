# Per file: status, error, duration, content type, active categories with their source and
# confidence, the producers of the live label evidence, and the clipping measurement version.
# usage: python3 -I round4_report.py DATABASE
import sqlite3, sys
db = sqlite3.connect(sys.argv[1])
cols = {r[1] for r in db.execute("PRAGMA table_info(sample_files)")}
ct = "COALESCE(s.content_type_user, s.content_type, '-')" if 'content_type' in cols else "'(no column)'"
fcols = {r[1] for r in db.execute("PRAGMA table_info(sample_features)")}
clip = "COALESCE(f.clip_status, 'NULL')" if 'clip_status' in fcols else "'(no column)'"
q = f"""SELECT s.filename, s.status, COALESCE(s.error_code, ''), COALESCE(s.duration_ms, 'NULL'), {ct},
  (SELECT group_concat(t.slug || ' [' || l.source || ' ' || round(l.confidence, 2) || ']', ', ') FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id
     WHERE l.sample_id = s.id AND t.kind = 'category' AND l.state = 'active'),
  (SELECT group_concat(DISTINCT a.producer) FROM assertions a WHERE a.sample_id = s.id AND a.subject = 'label' AND a.superseded_at IS NULL),
  COALESCE(f.algo_version, '-'), {clip}
  FROM sample_files s LEFT JOIN sample_features f ON f.sample_id = s.id ORDER BY s.rel_path"""
print("file | status | error | duration_ms | content type | categories | live label producers | features | clip")
for r in db.execute(q):
    print(" | ".join('' if x is None else str(x) for x in r))
