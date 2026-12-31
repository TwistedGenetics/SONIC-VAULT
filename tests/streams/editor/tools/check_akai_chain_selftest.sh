#!/bin/sh
# tools/ci/check_akai_chain.sh must pass the right answer and fail every other one (it runs on a paid Mac, once). usage: PROGRAM DATA WORK
set -eu
PROGRAM=$1; DATA=$2; W=$3
CHECK=$(cd "$(dirname "$0")/../../../.." && pwd)/tools/ci/check_akai_chain.sh
rm -rf "$W"; mkdir -p "$W"; export DISASSEMBLE=no
"$PROGRAM" "$DATA" > "$W/good.txt"
fake() { printf '#!/bin/sh\n[ "$1" = --akai-chain ] || { echo "fake"; exit 0; }\ncat "%s"\nexit %s\n' "$2" "$3" > "$W/$1"; chmod +x "$W/$1"; }
second() { printf '#!/bin/sh\ncat "%s"\n' "$2" > "$W/$1"; chmod +x "$W/$1"; }
sed '1s/: \([^ ]*\) | EQUAL to Linux$/: other | DIFFERS from Linux: \1/; $s/72 of 72/71 of 72/' "$W/good.txt" > "$W/differs.txt"
sed '1d' "$W/good.txt" > "$W/short.txt"
sed '$d' "$W/good.txt" > "$W/cut.txt"
: > "$W/empty.txt"
fake good "$W/good.txt" 0; fake differs "$W/differs.txt" 1; fake short "$W/short.txt" 0; fake cut "$W/cut.txt" 0; fake crashed "$W/good.txt" 134; fake empty "$W/empty.txt" 0
second second-good "$W/good.txt"; second second-differs "$W/differs.txt"
n=0
expect() { # CODE TEXT APP [SECOND]
  want=$1; text=$2; shift 2; got=0
  "$CHECK" "$1" "$DATA" "$W/out" ${2:+"$2"} > "$W/log.txt" 2>&1 || got=$?
  if [ "$got" != "$want" ] || ! grep -q "$text" "$W/out/verdict.txt"; then echo "WRONG: $* gave $got, wanted $want with \"$text\""; cat "$W/out/verdict.txt"; exit 1; fi
  n=$((n + 1)); echo "ok: $(basename "$1")${2:+, $(basename "$2")}: $(cat "$W/out/verdict.txt")"
}
expect 0 '^PASS' "$W/good"
expect 0 '^PASS' "$W/good" "$W/second-differs"
expect 1 'no second program' "$W/differs"
expect 1 'SYSTEM: 1 of 72 values differ from Linux, joins in 0 of 24' "$W/differs" "$W/second-differs"
expect 1 'UNEQUAL' "$W/differs" "$W/second-good"
expect 1 'gave 71 values' "$W/short"
expect 1 'no closing line' "$W/cut"
expect 1 'exit code 134' "$W/crashed"
expect 1 'gave 0 values' "$W/empty"
expect 1 'no program' "$W/nothing"
# The reading of the machine code, with made-up listings.
export DISASSEMBLE=yes OBJDUMP="$W/objdump"
listing() { printf '#!/bin/sh\ncat <<X\n%s\nX\n' "$1" > "$W/objdump"; chmod +x "$W/objdump"; }
listing '0000 <__ZN3r8b1f>:
  10: 	fmadd	d0, d1, d2, d3
0020 <_other>:'
expect 1 'FUSED' "$W/good"
listing '0000 <__ZN3r8b1f>:
  10: 	fmul	d0, d1, d2
0020 <_other>:
  24: 	fmla.2d	v0, v1, v2'
expect 0 '^PASS' "$W/good"
listing '0020 <_other>:'
expect 1 'no r8brain function' "$W/good"
echo "$n of 13 answers judged as they must be"; [ "$n" = 13 ]
