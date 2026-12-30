#!/bin/bash
# Debug variant: DirectoryOpus.pictrace logs the picture loader's steps (datatypes path) to OUT:dopus_pic.log
. "$(dirname "$0")/common.sh"
cd $B/src/Program
n=pictrace; T=$B/obj/ProgramBisect_$n; rm -rf $T; mkdir -p $T; cp $B/obj/Program/*.o $T/
$CC "${CF[@]}" -I. -include $B/shim/dopus_prefix.h -D__NOLIBBASE__ -DWITHPCHG -DPICTRACE -fbaserel -O1 -c iffload.c -o $T/iffload.o || exit 1
cd $T && $CC -noixemul -m68020 -fbaserel -o $B/out/DirectoryOpus.$n $(ls *.o | grep -v '_asm') $B/obj/chipmark.o assembly_asm.o chipimage_asm.o $B/obj/mydetach.o -L$B/lib -L$B/src/Program -lpchg -lasync -ldebug -lm -lgcc 2>&1 | head -5
ls -la $B/out/DirectoryOpus.$n | awk '{print $5,$9}'
