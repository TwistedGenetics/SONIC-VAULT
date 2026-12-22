#!/usr/bin/env bash
# Stream D, D-51 cost item: the suggestion pass before (svault built from 35b4055b's code, kept at dwork/before) and after
# (the current local gui build), same machine, same method, inside one svrun job. Also the before/after identity of every
# stored suggestion (all columns except timestamps). Not part of the repository.
set -u
B=/home/claude/sv-wt/int-D/build/local-gui
BEFORE=/home/claude/dwork/before/svault; AFTER="$B/tools/svault/svault"
W=/home/claude/dwork/cost; rm -rf "$W"; mkdir -p "$W"
echo "after = $(cd /home/claude/sv-wt/int-D && git rev-parse --short HEAD), working tree changes: $(cd /home/claude/sv-wt/int-D && git status --porcelain | grep -v '^??' | wc -l)"
"$AFTER" gen-showcase "$W/src/showcase" ; "$AFTER" gen-library "$W/src/gen300" --count 300 --seed 7 > /dev/null
python3 -I /home/claude/dwork/scripts/gen_loops48k.py "$W/src/loops48k"
for rep in 1 2; do
  for set in gen300 showcase loops48k; do
    for which in before after; do
      bin=$BEFORE; [ $which = after ] && bin=$AFTER
      d="$W/$rep-$set-$which"; mkdir -p "$d"
      "$bin" --db "$d/library.sqlite" add-library "$W/src/$set" > /dev/null
      "$bin" --db "$d/library.sqlite" scan --threads 2 > /dev/null 2>&1
      line=$("$bin" --db "$d/library.sqlite" scan --threads 2 --suggestions 2>&1 | grep '^suggestions:')
      echo "rep $rep  $set  $which  $line"
      python3 -I /home/claude/dwork/scripts/dump_suggestions.py "$d/library.sqlite" > "$d/dump.txt"
    done
    if cmp -s "$W/$rep-$set-before/dump.txt" "$W/$rep-$set-after/dump.txt"; then echo "rep $rep  $set  identical: $(wc -l < "$W/$rep-$set-after/dump.txt") rows"
    else echo "rep $rep  $set  DIFFERENT: $(diff "$W/$rep-$set-before/dump.txt" "$W/$rep-$set-after/dump.txt" | grep -c '^[<>]') lines differ"; fi
  done
done
