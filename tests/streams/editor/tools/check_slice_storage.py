#!/usr/bin/env python3
"""Checks the slice-marker storage proposal (schema/proposed/C-slice-markers.sql, D-40).

Applies the current schema (0001 sonic_vault.sql, then 0002 .. 0008 in order) to a fresh in-memory
database, then the proposal, and checks what the proposal promises: markers are stored apart from the
recipe (no recipe row changes when a marker moves), the order and uniqueness rules hold, deleting the
sliced sample removes its markers, and deleting a slice's virtual sample keeps the marker (its link is
cleared). Synthetic rows only. Exit status 0 when every check passes; a missing file is an error.

Usage: check_slice_storage.py REPO_ROOT
"""
from __future__ import annotations

import sqlite3
import sys
from pathlib import Path

failures = 0


def check(ok: bool, what: str) -> None:
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures += 1


def raises(con: sqlite3.Connection, sql: str, args=()) -> bool:
    try:
        con.execute(sql, args)
    except sqlite3.IntegrityError:
        return True
    return False


def main() -> int:
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(".")
    files = [root / "schema/sonic_vault.sql"] + sorted((root / "schema/migrations").glob("0*.sql"))
    proposal = root / "schema/proposed/C-slice-markers.sql"
    for f in files + [proposal]:
        if not f.exists():
            print(f"ERROR missing {f}")
            return 1
    con = sqlite3.connect(":memory:")
    con.execute("PRAGMA foreign_keys = ON")
    print(f"SQLite {sqlite3.sqlite_version}")
    for f in files:
        con.executescript(f.read_text(encoding="utf-8"))
    version = [r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type='table'")]
    check("virtual_samples" in version and "recipes" in version, "the current schema (0001 + every numbered migration) applies")
    wired = root / "schema/migrations/0013_slice_markers.sql"
    if wired.exists():   # lead, integration: the proposal is migration 13 (ADR-0031); it must be the same bytes
        check(wired.read_bytes() == proposal.read_bytes(), "migration 0013 is byte-identical to the proposal")
    else:
        con.executescript(proposal.read_text(encoding="utf-8"))
    check(con.execute("SELECT count(*) FROM sqlite_master WHERE name='virtual_slices'").fetchone()[0] == 1, "the proposal applies on top of it")
    check(con.execute("PRAGMA foreign_key_check").fetchall() == [], "foreign keys consistent")

    # synthetic rows: a volume, library, folder, sample file, a recipe, the sliced virtual sample and two
    # slice samples; every NOT NULL column without a default gets a synthetic value
    t = "2026-12-02T12:00:00.000Z"

    def insert(table: str, values: dict) -> int:
        row = dict(values)
        for _, name, typ, notnull, default, pk in con.execute(f"PRAGMA table_info({table})"):
            if name in row or pk or not notnull or default is not None:
                continue
            typ = (typ or "").upper()
            row[name] = 0 if "INT" in typ else (0.0 if "REAL" in typ else (b"\x00" * 16 if "BLOB" in typ else f"{table}-{name}"))
        cur = con.execute(f"INSERT INTO {table} ({', '.join(row)}) VALUES ({', '.join('?' * len(row))})", tuple(row.values()))
        return cur.lastrowid

    try:
        vol_id = insert("volumes", {"name": "Synthetic"})
        lib_id = insert("libraries", {"volume_id": vol_id, "added_at": t})
        folder_cols = {r[1] for r in con.execute("PRAGMA table_info(folders)")}
        folder_id = insert("folders", {k: v for k, v in (("library_id", lib_id), ("rel_path", ""), ("name", "")) if k in folder_cols})
        sample_id = insert("sample_files", {"library_id": lib_id, "folder_id": folder_id, "first_seen_at": t, "last_seen_at": t})
        recipe_id = insert("recipes", {"hash": b"\x01" * 32, "schema_version": "1.0.0", "render_version": "0.3.0", "json": "{}", "created_at": t})
        vs = lambda uuid, name, parent=None: insert("virtual_samples", {"uuid": uuid, "source_sample_id": sample_id, "recipe_id": recipe_id, "name": name,
                                                                        "variation_of_id": parent, "created_at": t, "updated_at": t})
        parent = vs("p", "Amen_174_Pitched")
        s1 = vs("s1", "Amen_174_Pitched_s01", parent)
        s2 = vs("s2", "Amen_174_Pitched_s02", parent)
    except sqlite3.Error as e:
        print(f"ERROR cannot build the synthetic rows: {e}")
        return 1
    ins = "INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, sensitivity, strength, slice_virtual_id, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?)"
    con.execute(ins, (parent, 0, 62264, "user", None, None, s1, t))
    con.execute(ins, (parent, 1, 70010, "tg.onset.flux/1", 0.62, 0.8, s2, t))
    con.execute(ins, (parent, 2, 77839, "tg.onset.flux/1", 0.62, 0.4, None, t))
    check(con.execute("SELECT count(*) FROM virtual_slices WHERE virtual_id = ?", (parent,)).fetchone()[0] == 3, "markers of the sliced sample are stored, before and after their slices exist")
    check(raises(con, ins, (parent, 1, 99999, "user", None, None, None, t)), "a position (seq) is used once per sample")
    check(raises(con, ins, (parent, 3, 70010, "user", None, None, None, t)), "a start frame is used once per sample")
    check(raises(con, ins, (parent, 3, 99999, "magic", None, None, None, t)), "the detector is a method id or beat_grid, equal, user")
    check(raises(con, ins, (parent, 3, 99999, "user", 1.5, None, None, t)), "sensitivity is 0..1")
    check(raises(con, ins, (parent, 3, 99999, "user", None, None, s1, t)), "a virtual sample is made from one marker at most")
    check(raises(con, ins, (parent, 3, -1, "user", None, None, None, t)), "start frames are not negative")
    before = con.execute("SELECT id, hash, json FROM recipes ORDER BY id").fetchall()
    con.execute("UPDATE virtual_slices SET start_frame = 70100 WHERE virtual_id = ? AND seq = 1", (parent,))
    check(con.execute("SELECT id, hash, json FROM recipes ORDER BY id").fetchall() == before, "moving a marker changes no recipe row (markers are not render input)")
    con.execute("DELETE FROM virtual_samples WHERE id = ?", (s2,))
    row = con.execute("SELECT start_frame, slice_virtual_id FROM virtual_slices WHERE virtual_id = ? AND seq = 1", (parent,)).fetchone()
    check(row == (70100, None), "deleting a slice's virtual sample keeps the marker and clears its link")
    con.execute("DELETE FROM virtual_samples WHERE id = ?", (s1,))
    con.execute("DELETE FROM virtual_samples WHERE id = ?", (parent,))
    check(con.execute("SELECT count(*) FROM virtual_slices").fetchone()[0] == 0, "deleting the sliced sample deletes its markers")
    check(con.execute("PRAGMA foreign_key_check").fetchall() == [], "foreign keys consistent afterwards")
    print(f"{failures} check(s) failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
