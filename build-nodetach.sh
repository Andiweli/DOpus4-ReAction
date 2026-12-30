#!/bin/bash
# DirectoryOpus WITHOUT libnix detach (start with: Run >NIL: DirectoryOpus), plus a traced twin.
. "$(dirname "$0")/common.sh"
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/chipmark.c -o $B/obj/chipmark.o || exit 1
for v in plain trace; do
  T=$B/obj/ProgramND_$v; rm -rf $T; mkdir -p $T
  EXTRA=""; [ $v = trace ] && EXTRA="-finstrument-functions"
  cd $B/src/Program
  for f in *.c; do case "$f" in assembly.c|chipimage.c) continue;; esac
    X=""; [ $f = main.c ] && X="-DNODETACH"
    $CC "${CF[@]}" -I. -include $B/shim/dopus_prefix.h -D__NOLIBBASE__ -DWITHPCHG $X -fbaserel -O1 $EXTRA -c $f -o $T/${f%.c}.o 2>>$T/err.log || echo "FAIL $f"
  done
  cp $B/obj/Program/assembly_asm.o $B/obj/Program/chipimage_asm.o $B/obj/Program/zz_arith.o $T/
  [ $v = trace ] && $CC -noixemul -m68020 -Os -w -DTRACE_PATH=\"OUT:dopus_trace_nodetach.log\" -c $B/support/trace.c -o $T/zz_trace_asm.o
  cd $T
  $CC -noixemul -m68020 -fbaserel -o $B/out/DirectoryOpus.nodetach$([ $v = trace ] && echo .trace) $(ls *.o | grep -v '_asm') $B/obj/chipmark.o assembly_asm.o chipimage_asm.o $([ $v = trace ] && echo zz_trace_asm.o) -L$B/lib -L$B/src/Program -lpchg -lasync -ldebug -lm -lgcc 2>&1 | grep -v "^$" | cut -c1-200
done
ls -la $B/out/DirectoryOpus.nodetach*
