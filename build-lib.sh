#!/bin/bash
. "$(dirname "$0")/common.sh"
cd $B/src/Library; mkdir -p $B/obj/lib; ok=0; bad=0
for f in *.c; do
  if $CC "${CF[@]}" -include $B/shim/lib_prefix.h -fbaserel -D__NOLIBBASE__ -msmall-code -Os -c $f -o $B/obj/lib/${f%.c}.o 2> $B/obj/lib/${f%.c}.err; then ok=$((ok+1)); else bad=$((bad+1)); echo "FAIL $f"; grep error $B/obj/lib/${f%.c}.err | head -4; fi
done
echo "C: ok=$ok fail=$bad"
asm data.a $B/obj/lib/data_asm.o || exit 1
vasmm68k_mot -quiet -Fhunk -m68020 -phxass -o $B/obj/lib/restore_a4.o $B/support/restore_a4.s
bash $B/build-lib-link.sh
