#!/bin/sh
# The held-out run of ATTRIBUTION-RULES.md section 5.   run_attribution_once.sh PYTHON TOOLS WORK_DIR OUT_DIR freeze|score
# freeze: makes the fresh sounds and writes their events; commit and push them. score: once; refuses a second time.
here=$(cd "$(dirname "$0")" && pwd); py=$1; tools=$2; work=$3; out=$4; mkdir -p "$out" "$work"
sets="natural:877100001:877100101:heldout-d77.json stress:877200001:877200101:1.15 clean:877200001:877200101:1.15"
if [ "$5" = freeze ]; then
  for s in $sets; do IFS=: read -r kind a b c <<EOF
$s
EOF
    "$py" "$here/attribution.py" freeze "$tools" "$work" "$here/events-d77-$kind.json" "$kind" "$a" "$b" "$c" || exit 1; done
elif [ "$5" = score ]; then
  ls "$out"/held-out-attribution-* > /dev/null 2>&1 && { echo "it was run already: $out"; exit 2; }
  for s in $sets; do kind=${s%%:*}; "$py" "$here/attribution.py" score "$tools" "$work" "$here/events-d77-$kind.json" "$out/held-out-attribution-$kind" > "$work/$kind.log" 2>&1; echo "$kind: exit $?"; tail -4 "$work/$kind.log"; done
  { "$py" "$here/g2.py" breaks "$tools/tool" "$work" natural 877100001 877100101 "$here/heldout-d77.json"; "$py" "$here/g2.py" breaks "$tools/tool" "$work" stress 877200001 877200101 1.15; } > "$out/held-out-g2.txt" 2>&1
  grep "^G2" "$out/held-out-g2.txt"
fi
