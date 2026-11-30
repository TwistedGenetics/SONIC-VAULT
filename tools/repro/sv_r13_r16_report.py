# Prints status, error, active categories, clipped samples, content type and clip status per file.
# usage: python3 -I sv_r13_r16_report.py DATABASE old|new
import sqlite3, sys
db = sqlite3.connect(sys.argv[1])
new = sys.argv[2] == "new"
cols = "COALESCE(s.content_type,''), COALESCE(f.clip_status,'')" if new else "'', ''"
for r in db.execute(f"""SELECT s.filename, s.status, COALESCE(s.error_code,''),
   (SELECT group_concat(t.slug) FROM sample_labels l JOIN taxonomy t ON t.id=l.taxon_id WHERE l.sample_id=s.id AND t.kind='category' AND l.state='active'),
   COALESCE(f.clipped_samples,''), {cols} FROM sample_files s LEFT JOIN sample_features f ON f.sample_id=s.id ORDER BY s.rel_path"""):
    print(" | ".join(str(x) for x in r))
