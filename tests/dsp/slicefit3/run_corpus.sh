#!/bin/sh
# The frozen development and stress corpus of RULES.md section 4: every set that is known already.   run_corpus.sh PYTHON TOOL WORK_DIR OUT_DIR
# May run again at any time: these sounds are no evidence of generalisation. Every part is run whatever the one before it says.
here=$(cd "$(dirname "$0")" && pwd); two="$here/../slicefit2"; py=$1; tool=$2; work=$3; out=$4
mkdir -p "$out" "$work"
part() { name=$1; shift; [ -e "$out/corpus-$name.txt" ] || { "$py" "$here/judge3.py" "$tool" "$work" "$out/corpus-$name" "$@" > "$work/$name.log" 2>&1; echo "$name: exit $?"; }; grep -E "^/[23],|Error|ERROR" "$work/$name.log"; }
"$py" "$here/laws.py" "$tool" "$work" > "$out/laws-development.txt" 2>&1; echo "laws: exit $?"
part dev-natural natural 960000 960100 development
part dev-stress  stress  910000 920000 0.0
part d70-natural natural 812344001 812344101 "$two/heldout.json"
part d70-stress  stress  812355001 812355101 0.4
part d71-natural natural 826100001 826100101 "$two/heldout-d71.json"
part d71-stress  stress  826200001 826200101 0.65
part d73-natural natural 831100001 831100101 "$two/heldout-d73.json"
part d73-stress  stress  831200001 831200101 0.55
