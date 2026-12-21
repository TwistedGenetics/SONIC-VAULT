"""Every stored suggestion and suggestion stage of a library database, all columns except timestamps, one per line."""
import sqlite3, sys
db = sqlite3.connect(f"file:{sys.argv[1]}?mode=ro", uri=True)
for r in db.execute("SELECT s.rel_path, a.subject, quote(a.value_text), quote(a.value_num), a.source, quote(a.confidence), a.producer, quote(a.evidence_json)"
                    " FROM assertions a JOIN sample_files s ON s.id = a.sample_id WHERE a.superseded_at IS NULL"
                    " AND a.subject IN ('bpm_suggestion','key_suggestion','root_note_suggestion','octave_check') ORDER BY 1, 2"):
    print("assertion|" + "|".join(str(c) for c in r))
for r in db.execute("SELECT s.rel_path, a.stage, a.version, a.state, quote(a.detail) FROM analysis_stages a JOIN sample_files s ON s.id = a.sample_id"
                    " WHERE a.stage IN ('tempo','key','root_note','octave_check') ORDER BY 1, 2"):
    print("stage|" + "|".join(str(c) for c in r))
