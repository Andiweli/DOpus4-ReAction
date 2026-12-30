#!/bin/bash
. "$(dirname "$0")/common.sh"
for f in Program/assembly Program/chipimage Config/chipdata Config/lsprintf DOpus_Disk/lsprintf DOpus_Icon/lsprintf DOpus_Print/lsprintf; do
  m=$(dirname $f); n=$(basename $f); mkdir -p $B/obj/$m
  src=$B/src/$f.asm
  ( cd $B/src/$m && asm $n.asm $B/obj/$m/${n}_asm.o > $B/obj/$m/$n.asmlog 2>&1 ) && echo "asm ok   $f" || { echo "asm FAIL $f"; grep -E "error" -A1 $B/obj/$m/$n.asmlog | head -6; }
done
mkdir -p $B/obj/pchg
for f in BuildFreqTable FastDecomp; do ( cd $B/src/pchg && asm $f.a $B/obj/pchg/${f}_asm.o > $B/obj/pchg/$f.asmlog 2>&1 ) && echo "asm ok   pchg/$f" || { echo "asm FAIL pchg/$f"; grep -E error -A1 $B/obj/pchg/$f.asmlog | head -6; }; done
