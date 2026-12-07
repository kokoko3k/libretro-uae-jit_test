#!/bin/bash
# runone.sh platform(l64|l32|w64|w32|a64) variant(nj|jt) game frames
p=$1; v=$2; g=$3; n=${4:-10000}
H=/tmp/h3; out=/tmp/h3/res/${p}_${v}_$g; rm -rf $out; mkdir -p $out
cp /home/claude/test/sys/kick40068.A1200 $out/; cp -r /home/claude/test/whd/WHDLoad $out/
fs=600
case $p in
 l64) core=/tmp/b_l64_$v/puae2021_libretro.so; cmd="$H/host3_x64";;
 l32) core=/tmp/b_l32_$v/puae2021_libretro.so; cmd="$H/host3_x32";;
 w64) core=/tmp/b_w64_$v/puae2021_libretro.dll; cmd="/usr/lib/wine/wine64 $H/host3_w64.exe";;
 w32) core=/tmp/b_w32_$v/puae2021_libretro.dll; cmd="wine $H/host3_w32.exe";;
 a64) A=/usr/aarch64-linux-gnu; core=/tmp/b_a64_$v/puae2021_libretro.so; cmd="qemu-aarch64 -L $A -E LD_PRELOAD=$A/lib/libm.so.6 $H/host3_a64";;
esac
opt=$H/opts_$v.opt; lha=/tmp/h/$g.lha
case $p in w*) core="Z:$core"; opt="$opt"; lha="Z:$lha"; outw="Z:$out"; pre="env -i HOME=/root PATH=$PATH WINEDEBUG=-all";; l32) outw=$out; pre="env LD_PRELOAD=/lib/i386-linux-gnu/libm.so.6 FIREHOLD=10 FIRE=10 FIRESTART=$fs";; *) outw=$out; pre="env LD_PRELOAD=/lib/x86_64-linux-gnu/libm.so.6 FIREHOLD=10 FIRE=10 FIRESTART=$fs";; esac
case $p in w*) pre="$pre FIREHOLD=10 FIRE=10 FIRESTART=$fs";; esac
cd $H
$pre $cmd $core $opt $lha $n $outw > $out.log 2>&1
echo "$p $v $g: $(grep -a '^OK' $out.log || echo FAIL)" >> $H/results.txt
