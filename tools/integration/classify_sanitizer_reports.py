"""Sorts sanitizer reports (ASan, LSan, UBSan, TSan log files) into ours and third-party, per run.
Ours: a report with a frame in the tree's own sources (app/, modules/, tools/, tests/). Third-party: every
other report (JUCE, system libraries, SQLite and other dependencies).
usage: python3 -I classify_sanitizer_reports.py TREE OUT_DIR   (OUT_DIR as gui_sanitizer_runs.sh leaves it)"""
import os, re, sys
tree, root = os.path.realpath(sys.argv[1]), sys.argv[2]
own = re.compile(re.escape(tree) + r"/(app|modules|tools|tests)/")
# Ninja compiles with paths relative to the build folder, so a frame can read "../../modules/x.cpp" or
# "TREE/build/local-gui-tsan/../../modules/x.cpp": both are put as TREE/modules/x.cpp before the reports are sorted.
relative = re.compile(r"(?:" + re.escape(tree) + r"/build/[^/\s]+/|(?<![\w./-]))(?:\.\./)+(?=(?:app|modules|tools|tests)/)")
def own_paths(text):
    return relative.sub(lambda m: tree + "/", text)
for run in sorted(os.listdir(root)):
    logdir = os.path.join(root, run, "LOG")
    if not os.path.isdir(logdir):
        continue
    ours, third = [], []
    for f in sorted(os.listdir(logdir)):
        text = open(os.path.join(logdir, f), errors="replace").read()
        text = own_paths(text)
        # one report per "==N==ERROR"/"WARNING: ThreadSanitizer"/"runtime error" block
        blocks = re.split(r"(?m)^(?===\d+==ERROR|WARNING: ThreadSanitizer|SUMMARY: |.*runtime error: )", text)
        for b in blocks:
            head = b.strip().splitlines()[0] if b.strip() else ""
            if not (head.startswith("==") and "ERROR" in head or head.startswith("WARNING: ThreadSanitizer") or "runtime error:" in head):
                continue
            kind = head[:160]
            (ours if own.search(b) else third).append((f, kind, b))
    print(f"== {run}: {len(ours)} report(s) with our frames, {len(third)} third-party only")
    for f, kind, b in ours:
        frames = [l.strip() for l in b.splitlines() if own.search(l)][:4]
        print(f"   OURS  {f}: {kind}")
        for l in frames:
            print(f"         {l[:200]}")
    kinds = {}
    for f, kind, b in third:
        lib = next((m.group(1) for m in re.finditer(r"\((/[^)]+?\.so[^)]*|[^)]*JUCE[^)]*)\+", b)), "?")
        key = re.sub(r"0x[0-9a-f]+|\d+", "#", kind)[:90]
        kinds.setdefault(key, set()).add(os.path.basename(lib.split("+")[0]))
    for k, libs in sorted(kinds.items()):
        print(f"   third-party: {k}  [{', '.join(sorted(libs))[:120]}]")
