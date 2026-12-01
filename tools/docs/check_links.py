#!/usr/bin/env python3
"""Checks every internal link in the repository's Markdown files (round 6, reviewer §1).

A link is internal when it has no URL scheme. The target file must exist, and a #fragment must match
a heading in the target, using GitHub's slug rules (lower case; punctuation other than hyphens and
underscores removed; spaces to hyphens; repeated headings get -1, -2...). External links are not
fetched. Exit status 1 when any link is broken.

usage: check_links.py [REPO_ROOT]
"""
import os
import re
import sys

ROOT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", ".."))
SKIP_DIRS = {".git", "build", "node_modules", "third_party", "_deps"}
LINK = re.compile(r"(?<!!)\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
HEADING = re.compile(r"^(#{1,6})\s+(.*?)\s*#*\s*$")
FENCE = re.compile(r"^\s*(```|~~~)")


def slugs(path):
    out, seen, fenced = set(), {}, False
    with open(path, encoding="utf-8") as f:
        for line in f:
            if FENCE.match(line):
                fenced = not fenced
                continue
            if fenced:
                continue
            m = HEADING.match(line)
            if not m:
                continue
            text = re.sub(r"`([^`]*)`", r"\1", m.group(2))
            text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
            s = re.sub(r"[^\w\- ]", "", text.strip().lower()).replace(" ", "-")
            n = seen.get(s, 0)
            seen[s] = n + 1
            out.add(s if n == 0 else f"{s}-{n}")
    return out


def main():
    broken, checked = [], 0
    cache = {}
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for name in filenames:
            if not name.endswith(".md"):
                continue
            src = os.path.join(dirpath, name)
            fenced = False
            with open(src, encoding="utf-8") as f:
                for lineno, line in enumerate(f, 1):
                    if FENCE.match(line):
                        fenced = not fenced
                        continue
                    if fenced:
                        continue
                    for target in LINK.findall(re.sub(r"`[^`]*`", "", line)):
                        if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target):
                            continue                       # http:, https:, mailto:, computer: ...
                        checked += 1
                        path, _, frag = target.partition("#")
                        dest = src if path == "" else os.path.normpath(os.path.join(dirpath, path))
                        rel = os.path.relpath(src, ROOT)
                        if not os.path.exists(dest):
                            broken.append(f"{rel}:{lineno}: missing file {target}")
                            continue
                        if frag and dest.endswith(".md"):
                            if dest not in cache:
                                cache[dest] = slugs(dest)
                            if frag.lower() not in cache[dest]:
                                broken.append(f"{rel}:{lineno}: no heading #{frag} in {os.path.relpath(dest, ROOT)}")
    for b in broken:
        print(b)
    print(f"{checked} internal links checked, {len(broken)} broken")
    return 1 if broken else 0


if __name__ == "__main__":
    sys.exit(main())
