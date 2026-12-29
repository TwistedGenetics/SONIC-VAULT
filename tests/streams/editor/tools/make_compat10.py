#!/usr/bin/env python3
"""The recipe reader of schema 1.0, kept for the tests (ADR-0041): modules/sv_recipe exactly as of commit 6b1e3487, which is
byte for byte that of the fallback builds 3e40c8d6 and 44b401ff. Only the namespace (sv::recipe -> sv::recipe10) and the include
paths are changed, so that it can be linked beside the present one.
  make_compat10.py          writes tests/streams/editor/compat10
  make_compat10.py --check  exits 1 when the files there are not what the three commits give
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
OUT = ROOT / "tests" / "streams" / "editor" / "compat10"
COMMITS = ["6b1e3487", "3e40c8d6", "44b401ff"]
FILES = ["include/sv/recipe/Recipe.h", "include/sv/recipe/RecipeIO.h", "include/sv/recipe/NumberText.h", "src/EnumNames.h", "src/StrictJson.h",
         "src/Recipe.cpp", "src/RecipeRead.cpp", "src/RecipeWrite.cpp", "src/Validate.cpp", "src/NumberText.cpp", "src/StrictJson.cpp"]


def converted(commit: str, name: str) -> str:
    text = subprocess.run(["git", "show", f"{commit}:modules/sv_recipe/{name}"], cwd=ROOT, capture_output=True, check=True).stdout.decode("utf-8")
    text = text.replace("sv::recipe", "sv::recipe10").replace('"sv/recipe/', '"compat10/')
    for local in ("EnumNames.h", "StrictJson.h"):
        text = text.replace(f'"{local}"', f'"compat10/{local}"')
    return f"// KEPT COPY, do not edit: modules/sv_recipe/{name} of commit 6b1e3487 (recipe schema 1.0), made by tools/make_compat10.py.\n" + text


bad = 0
for name in FILES:
    versions = {converted(c, name) for c in COMMITS}
    if len(versions) != 1:
        print("the commits differ in", name)
        bad = 1
    target = OUT / Path(name).name
    if "--check" in sys.argv:
        if target.read_text(encoding="utf-8") not in versions:
            print("changed:", target)
            bad = 1
    else:
        OUT.mkdir(exist_ok=True)
        target.write_text(versions.pop(), encoding="utf-8")
print("compat10:", "NOT the 1.0 reader" if bad else f"{len(FILES)} files, equal to {', '.join(COMMITS)}")
sys.exit(bad)
