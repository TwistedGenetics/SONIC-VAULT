"""D-14 tooling on synthetic data only: manifest format (hashes and labels only), leakage-free splits, the split audit,
and read-only candidate proposal from a synthetic Sonic Vault database. No audio, no real library."""
import copy
import hashlib
import json
import os
import sqlite3
import subprocess
import sys
import tempfile
import unittest

from svpipe import d14

HERE = os.path.dirname(os.path.abspath(__file__))
SECRET = b"synthetic-test-secret-0123456789"


def h(i, salt="c"):
    return "xxh3-128:" + hashlib.sha256(f"{salt}{i}".encode()).hexdigest()[:32]


def confirmed_rows(n=240, groups=60):
    cats = ["drums.kick.808", "drums.snare", "bass.reese", "bass.808", "instrument.pad", "loop.break", "fx.riser", "vocals.chop"]
    return [{"content_hash": h(i), "pcm_hash": h(i, "p"), "labels": {"category": cats[i % len(cats)]},
             "label_source": "owner_confirmed", "group": d14.group_id(SECRET, f"pack{i % groups}"), "source_kind": "commercial"}
            for i in range(n)]


class TestManifest(unittest.TestCase):
    def test_built_manifest_is_valid_and_has_no_leakage(self):
        rows = confirmed_rows()
        rows[200]["pcm_hash"] = rows[3]["pcm_hash"]                       # same audio in two packs
        near = [(rows[10]["content_hash"], rows[77]["content_hash"])]     # an owner-confirmed near-duplicate pair
        for seed in range(4):
            doc = d14.build_manifest(rows, near, "2026-12-02", "1.0.0", seed=seed)
            self.assertEqual(d14.validate_manifest(doc), [])
            rep = d14.audit(doc)
            self.assertTrue(rep["ok"], rep["leaks"])
            split = {it["id"]: it["split"] for it in doc["items"]}
            self.assertEqual(split["r0201"], split["r0004"])
            self.assertEqual(split["r0011"], split["r0078"])
            self.assertEqual({it["split"] for it in doc["items"]}, set(d14.SPLITS))
            for s, c in rep["counts"].items():
                self.assertEqual(set(c), set(d14.SPLITS), s)              # every stratum reaches every split
        self.assertEqual(d14.build_manifest(rows, near, "2026-12-02", "1.0.0", seed=2), d14.build_manifest(rows, near, "2026-12-02", "1.0.0", seed=2))

    def test_library_metadata_paths_and_names_are_refused(self):
        doc = d14.build_manifest(confirmed_rows(40, 10), [], "2026-12-02", "1.0.0")
        for mutate in (lambda d: d["items"][0].__setitem__("path", "Packs/Jungle/kick.wav"),
                       lambda d: d["items"][0].__setitem__("filename", "kick"),
                       lambda d: d["items"][0]["labels"].__setitem__("pack", "Some Pack"),
                       lambda d: d["items"][0]["labels"].__setitem__("category", "kick_01.wav"),
                       lambda d: d["items"][0].__setitem__("group", "Some Pack Vol 2"),
                       lambda d: d["items"][0].__setitem__("content_hash", "0123456789abcdef0123456789abcdef"),
                       lambda d: d["items"][0].__setitem__("label_source", "ai"),
                       lambda d: d.__setitem__("library", "/Users/someone/Samples")):
            bad = copy.deepcopy(doc)
            mutate(bad)
            self.assertNotEqual(d14.validate_manifest(bad), [])

    def test_audit_reports_leaks_and_group_caps(self):
        doc = d14.build_manifest(confirmed_rows(40, 10), [], "2026-12-02", "1.0.0")
        bad = copy.deepcopy(doc)
        a, b = bad["items"][0], bad["items"][1]
        b["group"] = a["group"]
        b["split"] = "test" if a["split"] != "test" else "train"
        self.assertFalse(d14.audit(bad)["ok"])
        many = copy.deepcopy(doc)
        for it in many["items"][:7]:
            it["group"] = many["items"][0]["group"]
            it["split"] = many["items"][0]["split"]
        self.assertTrue(d14.audit(many)["group_cap"])

    def test_strata(self):
        self.assertEqual(d14.stratum("drums.kick.808"), "drums.kick")
        self.assertEqual(d14.stratum("bass.fm"), "bass.other")
        self.assertEqual(d14.stratum("vocals.chop"), "vocals")
        self.assertEqual(d14.stratum("loop.break"), "loop.break")
        self.assertIsNone(d14.stratum("loop.full"))
        self.assertEqual(sum(d14.TARGETS.values()), 500)


def synthetic_db(path):
    con = sqlite3.connect(path)
    con.executescript("""
        CREATE TABLE taxonomy (id INTEGER PRIMARY KEY, kind TEXT, slug TEXT);
        CREATE TABLE sample_files (id INTEGER PRIMARY KEY, folder_id INTEGER, rel_path TEXT, filename TEXT, content_hash BLOB,
                                   audio_hash BLOB, status TEXT, pack_id INTEGER);
        CREATE TABLE sample_labels (sample_id INTEGER, taxon_id INTEGER, state TEXT, source TEXT, confidence REAL, is_primary INTEGER);
    """)
    slugs = ["drums.kick", "drums.snare", "bass.reese", "bass.808", "instrument.pad", "loop.break"]
    con.executemany("INSERT INTO taxonomy VALUES (?, 'category', ?)", list(enumerate(slugs, start=1)))
    for i in range(1, 301):
        ch = hashlib.sha256(f"c{i}".encode()).digest()[:16]
        ah = hashlib.sha256(f"a{i % 290}".encode()).digest()[:16]            # a few identical PCMs
        con.execute("INSERT INTO sample_files VALUES (?, ?, ?, ?, ?, ?, 'analysed', ?)",
                    (i, i % 7, f"Secret Pack {i % 40}/sample_{i}.wav", f"sample_{i}.wav", ch, ah, (i % 40) or None))
        con.execute("INSERT INTO sample_labels VALUES (?, ?, 'active', ?, ?, 1)",
                    (i, 1 + i % len(slugs), "user_confirmed" if i % 5 == 0 else "ai", (i % 10) / 10.0))
    con.commit()
    con.close()


class TestLocalTooling(unittest.TestCase):
    def test_candidates_are_read_read_only_and_carry_no_paths(self):
        with tempfile.TemporaryDirectory() as d:
            db = os.path.join(d, "sv.db")
            synthetic_db(db)
            before = hashlib.sha256(open(db, "rb").read()).hexdigest()
            rows = d14.read_candidates(db)
            self.assertEqual(hashlib.sha256(open(db, "rb").read()).hexdigest(), before)
            self.assertEqual(len(rows), 300)
            text = json.dumps(rows)
            self.assertNotIn("Secret Pack", text)
            self.assertNotIn(".wav", text)
            queue = d14.propose(rows, SECRET, targets={"drums.kick": 20, "bass.reese": 20, "loop.break": 10})
            per = {}
            for q in queue:
                per[q["group"]] = per.get(q["group"], 0) + 1
            self.assertLessEqual(max(per.values()), d14.MAX_PER_GROUP)
            self.assertNotIn("Secret Pack", json.dumps(queue))
            pcm = [r["pcm_hash"] for r in rows if r["sample_id"] in {q["sample_id"] for q in queue}]
            self.assertEqual(len(pcm), len(set(pcm)))                        # one copy per PCM hash

    def test_command_line_end_to_end_on_a_synthetic_database(self):
        with tempfile.TemporaryDirectory() as d:
            db = os.path.join(d, "sv.db")
            synthetic_db(db)
            secret = os.path.join(d, "secret")
            with open(secret, "wb") as f:
                f.write(SECRET)
            cli = os.path.join(HERE, "d14_refset.py")
            subprocess.run([sys.executable, cli, "propose", "--db", db, "--secret", secret, "--out", d], check=True, capture_output=True)
            queue = json.load(open(os.path.join(d, "d14-queue.json")))["queue"]
            con = sqlite3.connect(db)
            kinds = {"xxh3-128:" + r[0].lower(): "commercial" for r in con.execute("SELECT hex(content_hash) FROM sample_files")}
            con.close()
            with open(os.path.join(d, "kinds.json"), "w") as f:
                json.dump(kinds, f)
            out = subprocess.run([sys.executable, cli, "manifest", "--db", db, "--secret", secret, "--queue", os.path.join(d, "d14-queue.json"),
                                  "--source-kinds", os.path.join(d, "kinds.json"), "--created", "2026-12-02", "--out", d],
                                 capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            doc = json.load(open(os.path.join(d, "d14-manifest.json")))
            self.assertEqual(d14.validate_manifest(doc), [])
            self.assertTrue(all(it["label_source"] in d14.LABEL_SOURCES for it in doc["items"]))
            self.assertTrue(0 < len(doc["items"]) <= len(queue))           # only owner-confirmed labels enter
            text = json.dumps(doc)
            self.assertNotIn("Secret Pack", text)
            self.assertNotIn(".wav", text)
            aud = subprocess.run([sys.executable, cli, "audit", "--manifest", os.path.join(d, "d14-manifest.json")], capture_output=True, text=True)
            self.assertEqual(aud.returncode, 0, aud.stdout)


if __name__ == "__main__":
    unittest.main()
