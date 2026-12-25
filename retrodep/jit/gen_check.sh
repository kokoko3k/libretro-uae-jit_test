#!/bin/sh
# Checks that the generated JIT sources are what the generator produces:
# compemu.c, compstbl.c, comptbl.h (gencomp.c) and compemu_x86_extra.c,
# compemu_a64_extra.c (gen_x86_extra.sh, gen_a64_extra.sh).
# usage: gen_check.sh [repo root]     exit status 0 = nothing to regenerate
R=${1:-$(cd "$(dirname "$0")/../.." && pwd)}; S=$R/sources/src; J=$S/jit; X=$R/retrodep/jit
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
INC="-I$R/libretro-common/include -I$R/retrodep -I$S -I$S/include -I$X -I$J -I$R"
echo 'void write_log(const char *f, ...) { }' > $W/wl.c
mkdir -p $W/plain && cp $S/table68k $W/plain/
gcc -O1 -w -DJIT -DWANT_JIT -D__LIBRETRO__ -DINLINE=inline $INC -include $X/jit_conf_libretro.h \
    $X/gencomp.c $W/wl.c $S/readcpu.c $S/missing.c $S/cpudefs.c -o $W/plain/gencomp || exit 2
(cd $W/plain && ./gencomp >/dev/null 2>&1)
bad=0
cmp -s $W/plain/compemu.c $X/compemu.c || { echo "OUT OF DATE: compemu.c"; bad=1; }
for f in compstbl.c comptbl.h; do   # these two are identical to the originals in sources/src/jit
  cmp -s $W/plain/$f $J/$f || { echo "OUT OF DATE: $f"; bad=1; }
done
# the extra scripts write into the tree: do it on a copy of the two files
for x in x86 a64; do
  cp $X/compemu_${x}_extra.c $W/${x}_saved.c
  sh $X/gen_${x}_extra.sh $R $W/$x >/dev/null 2>&1 || bad=2
  cmp -s $W/${x}_saved.c $X/compemu_${x}_extra.c || { echo "OUT OF DATE: compemu_${x}_extra.c"; bad=1; }
  cp $W/${x}_saved.c $X/compemu_${x}_extra.c
done
[ $bad = 0 ] && echo "generated JIT sources are up to date"
exit $bad
