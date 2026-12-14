# fresh9: verification that it is untouched (14 December 2026)

**Result: fresh9 is declared USED from this commit on.** It is development material, like fresh7 and fresh8. The
method set it was meant to judge (set `0.5.0`: key/0.5.0-proto, tempo/0.5.0-proto, root-note/0.4.0-proto,
octave-check/0.2.0-proto) has **no untouched validation**. fresh10 is generated next (same session, committed
before any later method version) and judges the **next** revision. It is never run on a version set that exists
at its commit.

Rule: CLAUDE.md rule 13, D-48, D-49 (priority 3), D-50; HANDOVER-2026-12-13 §6: "if there is any doubt, declare
fresh9 used and generate a new set."

## 1. What was searched

Worktree `/home/claude/sv-wt/D`, branch `phase-4/ai-dsp`, head `1e3d80d`.

| Search | Command | Result |
|---|---|---|
| History depth | `git fetch --depth=500 origin phase-4/ai-dsp`, then `git fetch --unshallow origin phase-4/ai-dsp` | Complete: 278 commits back to the initial commit `719f527` (30 Nov); not shallow |
| Diffs that add or remove the text | `git log -S fresh9 HEAD` | 4 commits: `9247633`, `c5a2b24`, `0f201dd`, `1e3d80d` |
| Commit messages | `git log --grep=fresh9 -i HEAD` | The same 4 commits |
| Paths | `git log --name-only HEAD -- '*fresh9*'`, and `git ls-tree -r` of every remote branch incl. `handover/2026-12-13/*` | No path contains `fresh9` on any branch |
| Result records | `docs/research/ai-dsp/validation/` at HEAD; `git grep KEY9\|TEMPO9\|ROOT9 HEAD -- docs/` | No fresh9 record or ID in any document |
| Handover snapshot | `git diff --stat 1e3d80d origin/handover/2026-12-13/D` | Only the 6 embedding/1.2 files |
| Cloud workspace | `find /home/claude /tmp /root -iname '*fresh9*'` | Nothing. The workspace of 2–3 December no longer exists |
| CI | `gh run list --branch phase-4/ai-dsp`; logs of the Python prototype jobs | See section 2 |

## 2. What the record shows

1. **`9247633`** (2 Dec 13:55:42): fresh9 generator, seeds and roles committed. Its message says the matrix was
   "checked with stub methods" and that "the quick structure test passes". The structure test it adds,
   `test_quick_fresh9_matrix_runs_without_errors`, ran **real** methods (it called `run_validation.run(quick=True,
   matrix="fresh9")` with no stubs). The message is therefore inaccurate about that test.
2. **`c5a2b24`** (14:11:14, key/0.5.0) and **`0f201dd`** (14:15:42, tempo/0.5.0): both say "fresh9 not run". The key
   study names fresh8 as its material.
3. **`1e3d80d`** (3 Dec 11:50:18): the structure test switched to stub methods. Its disclosure says the earlier test
   ran "the then-default real methods ... key/0.4.0, tempo/0.4.2, root-note/0.4.0" locally and "key/0.5.0 and
   tempo/0.5.0" in CI. **That is wrong about the versions** (checked here, section 3).
4. **CI, Python prototype job, before `1e3d80d`** (the real-method structure test ran in each):

   | Run | Job | Commit | Test line in the log |
   |---|---|---|---|
   | 46896822092 | 143515360165 | `9247633` | `test_quick_fresh9_matrix_runs_without_errors ... ok` |
   | 47098915394 | 144227185834 | `0f201dd` | `test_quick_fresh9_matrix_runs_without_errors ... ok` |

   The logs hold only the test name and `ok`: no verdict, measured value or count of fresh9 records. At `1e3d80d`
   (job 144230324215) the test ran with stubs.

## 3. Which versions actually ran on fresh9 (checked without running a real method)

`run()` defaulted to version set `0.3.0+tempo0.4.0` at both commits, and the test passed no version. To confirm,
`git archive <commit> prototypes/ai-dsp` was extracted for `9247633` and `0f201dd`, and the historic test call was
replayed with **stub** methods that only record the `version` argument ([capture_fresh9_versions.py](capture_fresh9_versions.py);
no real method called):

| Commit | Records | Calls and versions received |
|---|---|---|
| `9247633` | 25 | key/0.3.0-proto 11, tempo/0.4.0-proto 11, root-note/0.3.0-proto 2 |
| `0f201dd` | 25 | key/0.3.0-proto 11, tempo/0.4.0-proto 11, root-note/0.3.0-proto 2 |

So the real methods that processed fresh9 stimuli were the frozen key/0.3.0, tempo/0.4.0 and root-note/0.3.0, on
the 25-record quick subset, at least three times (once locally at `9247633`, per the disclosure, and in the two CI
jobs). key/0.5.0 and tempo/0.5.0 appear in no recorded fresh9 run.

The 25 quick records (their IDs also occur in the full matrix; the stimuli differ only by seed):
`KEY9-NONTONIC-HELD-{C#,F#}-minor-VII-i-VII-VI-saw`, `KEY9-NONTONIC-HELD-{C#,F#}-major-V-V-I-IV-saw`,
`KEY9-I-iii-{C#,F#}-major-I-iii-ii-V-saw`, `KEY9-CONTROL-{C#,F#}-major-I-vi-ii-V-saw`,
`KEY9-CONTROL-{C#,F#}-minor-i-iv-VI-V-saw`, `KEY9-SINGLE-reese-28-5saws-21c-rel0.4-48000`,
`TEMPO9-SPARSE2-kd9_a-163-kit1-48000`, `TEMPO9-SPARSE2-kdg9_a-163-kit2-44100`, `TEMPO9-SPARSE4-kd9_a-169.5-kit0`,
`TEMPO9-SPARSE4-kdg9_a-169.5-kit1`, `TEMPO9-STRAIGHT-st9_kd-165.5-2bar`, `TEMPO9-DENSE-jungle_b-164.5-2bar`,
`TEMPO9-NULL-random-hits-{0,1}`, `TEMPO9-PAD-C-minor-0.6s-saw-44100`, `TEMPO9-THREEHITS-kick-0.4s-cut-48000`,
`TEMPO9-FOURHITS-kick-0.4s-cut-44100`, `ROOT9-WIDE-30-9saws-30c-48000` (and its `-CANDIDATES` row),
`ROOT9-CLEAN-38-saw`.

## 4. Why this is doubt, not proof of absence

- **fresh9 is not literally untouched:** real methods processed 25 of its stimuli at least three times.
- **The record about fresh9 is not reliable enough to prove more.** Two commit messages misdescribe what ran on it
  (`9247633`: "stub methods"; `1e3d80d`: the wrong versions).
- **The versions it was meant to judge were committed 16 and 20 minutes after it,** in a workspace that no longer
  exists. Nothing can show that no ad hoc fresh9 run took place while they were written. The commit messages say
  none did; that is the only evidence.

Nothing shows misuse either: no fresh9 outcome appears in any log, document or commit. The decision rests on the
rule (any doubt → used), not on evidence of tuning.

## 5. Consequences (applied in the following commits)

- **fresh9** is development material from this commit on. It may be run, labelled as development evidence on a
  partly exposed synthetic set, and never as an untouched validation of any version set.
- **The `0.5.0` set** (frozen as committed at `0f201dd`, unchanged since) has no untouched validation. Source
  fingerprints at `1e3d80d` (first 16 hex digits of SHA-256 of the file at HEAD): `svproto/key.py` 6e92e71730d605b4,
  `tempo.py` 4e365db473e3b41c, `pitch.py` 7c8e6c89a40785f0, `spectral.py` 49449ebc7f18d4de, `signals.py`
  318b6c8a2a215c96, `validation.py` 2e09a791bd6eff44.
- **fresh10:** generated and committed now, before any later method version. It judges the next revision of key,
  tempo and root-note. `run_validation.py` refuses to run fresh10 with real methods on any version set that exists
  at fresh10's commit; its structure test uses stub methods only.
- **F-D12, F-D24, F-D25, F-D22, F-D8, F-D27** cannot be confirmed as fixed on untouched data in this session.
  Synthetic results are never real-world accuracy (D-14 is the real reference set, owner review pending).
