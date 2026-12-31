#!/bin/sh
# The one held-out run of PREREGISTRATION.md.   run_once.sh PYTHON TOOL WORK_DIR OUT_DIR
# Refuses when a result is there already. Every part is run whatever the one before it says.
here=$(cd "$(dirname "$0")" && pwd); py=$1; tool=$2; work=$3; out=$4
[ -e "$out/b5-natural-2.txt" ] && { echo "it was run already: $out"; exit 2; }
mkdir -p "$out"
part() { name=$1; shift; "$py" "$here/judge.py" "$tool" "$@" > "$out/$name.txt" 2>&1; echo "$name: exit $?"; grep -E "^B5|^The instrument|Error" "$out/$name.txt"; }
part b5-natural-2    2 "$work" natural 812344001 812344101 "$here/heldout.json"
part b5-natural-1    1 "$work" natural 812344001 812344101 "$here/heldout.json"
part b5-stress-new-2 2 "$work" stress 812355001 812355101 0.4
part b5-stress-new-1 1 "$work" stress 812355001 812355101 0.4
part b5-stress-old-2 2 "$work" stress 740227001 740227101 0.9
