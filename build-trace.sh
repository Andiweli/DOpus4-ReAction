#!/bin/bash
# Instrumented DirectoryOpus (logs function entries to RAM:dopus_trace.log)
. "$(dirname "$0")/common.sh"
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/chipmark.c -o $B/obj/chipmark.o || exit 1
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/mydetach.c -o $B/obj/mydetach.o || exit 1
T=$B/obj/ProgramTrace; rm -rf $T; mkdir -p $T
$CC -noixemul -m68020 -Os -w -DTRACE_PATH=\"OUT:dopus_trace_detach.log\" -c $B/support/trace.c -o $T/zz_trace_asm.o || exit 1
cd $B/src/Program
for f in *.c; do case "$f" in assembly.c|chipimage.c) continue;; esac
  $CC "${CF[@]}" -I. -include $B/shim/dopus_prefix.h -D__NOLIBBASE__ -DWITHPCHG -fbaserel -O1 -finstrument-functions -c $f -o $T/${f%.c}.o 2>>$T/err.log || echo "FAIL $f"
done
cp $B/obj/Program/zz_dosname.o $B/obj/Program/zz_arith.o $B/obj/Program/assembly_asm.o $B/obj/Program/chipimage_asm.o $T/
cd $T
$CC -noixemul -m68020 -fbaserel -o $B/out/DirectoryOpus.trace $(ls *.o | grep -v '_asm') $B/obj/chipmark.o assembly_asm.o chipimage_asm.o zz_trace_asm.o $B/obj/mydetach.o -L$B/lib -L$B/src/Program -lpchg -lasync -ldebug -lm -lgcc 2>&1 | grep -v "^$" | cut -c1-200
ls -la $B/out/DirectoryOpus.trace
