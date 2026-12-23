set -e
R=/tmp/eng/roll
bash $R/build.sh 2>/dev/null
sha256sum $R/old $R/new /home/claude/sv-wt/int3/build/local-gui/modules/libsv_virtual.a
git -C /home/claude/sv-wt/int3 diff --quiet 3e40c8d6 HEAD -- modules schema tools third_party && echo "int3's modules are 3e40c8d6's"; git -C /home/claude/sv-wt/int3 status --short; git -C /home/claude/sv-wt/int-B rev-parse HEAD; git -C /home/claude/sv-wt/int-B status --short
D=$R/lib; rm -rf $D; mkdir -p $D
set +e
for s in "old make" "new use" "old back" "new again"; do echo "==== $s"; set -- $s; $R/$1 $2 $D $R/fix; echo "exit $?"; done
echo "==== icons"; mkdir -p $R/out; $R/icon $R/fix/big-3000x1500.png $R/out/a.png; $R/icon $R/fix/big-interlaced.png $R/out/b.png; for h in 8192 8192i; do $R/icon $R/fix/$h.png $R/out/$h.png; done
python3 -I $R/exact.py
echo "==== tree"; $R/treetime
