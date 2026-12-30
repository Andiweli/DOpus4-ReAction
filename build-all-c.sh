#!/bin/bash
. "$(dirname "$0")/common.sh"
# OPT=-Os ./build-all.sh  builds the C modules with another optimisation level (default -O1)
for m in Program Config CfgTxt Hilite Snow Split Combine Checksum DOpus_Print DOpus_Disk DOpus_Icon DOpusRT pchg i64; do
  cd $B/src/$m; mkdir -p $B/obj/$m; ok=0; bad=0; : > $B/obj/$m/all.err
  for f in *.c; do case "$m/$f" in Program/assembly.c|Program/chipimage.c) continue;; esac;
    [ -f "$f" ] || continue
    if $CC "${CF[@]}" -I. $( { [ $m = Program ] || [ $f = data.c ]; } && echo -D__NOLIBBASE__) $( [ $m = Program ] && echo "-include $B/shim/dopus_prefix.h") -DWITHPCHG $( [ $m = Config ] && echo -fbaserel32 || echo -fbaserel) ${OPT:--O1} -c $f -o $B/obj/$m/${f%.c}.o 2>>$B/obj/$m/all.err; then ok=$((ok+1)); else bad=$((bad+1)); echo "  FAIL $m/$f"; fi
  done
  echo "$m: ok=$ok fail=$bad"
done
