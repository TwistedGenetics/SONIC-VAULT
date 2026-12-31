#!/bin/bash
# Review 14, ruling 3: the library's own Classic Akai recordings, on the machine this runs on. The Test step runs them too, but it fails for other
# known reasons, so its colour says nothing about them. usage: check_akai_hashes.sh BUILD_DIR RESULTS [CTEST]
# Expected: "39 of 39 identical to the recording", "near ties: 12 of 12 equal ...", and both tests passed. A missing line fails.
set -u
[ $# -ge 2 ] || { sed -n '2,5p' "$0"; exit 2; }
mkdir -p "$2" || exit 2
"${3:-ctest}" --test-dir "$1" -V --timeout 600 -R '^editor: akai (A7: the same input|L3: the near-tie sounds)' > "$2/hashes.txt" 2>&1; code=$?
grep -E 'identical to the recording|equal to the recording|DIFFERS|NO RECORDING|tests passed|tests failed' "$2/hashes.txt" | cut -c1-300
bad=0
need() { [ "$(grep -cE "$1" "$2")" = 1 ] || { echo "FAIL: not found once: $1"; bad=1; }; }
need '(^|[^0-9])39 of 39 identical to the recording$' "$2/hashes.txt"
need 'near ties: 12 of 12 equal to the recording made on Linux$' "$2/hashes.txt"
[ "$code" = 0 ] || { echo "FAIL: ctest gave $code"; bad=1; }
[ "$bad" = 0 ] && echo "PASS: 39 hashes and 12 near-ties equal to the recording made on Linux ($(uname -sm))"
exit $bad
