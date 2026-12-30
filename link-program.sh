#!/bin/bash
. "$(dirname "$0")/common.sh"
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/chipmark.c -o $B/obj/chipmark.o || exit 1
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/mydetach.c -o $B/obj/mydetach.o || exit 1
$CC -noixemul -m68020 -fbaserel -Os -c $B/support/dosname.c -o $B/obj/Program/zz_dosname.o
$CC -noixemul -m68020 -fbaserel -Os -c $B/support/arith.c -o $B/obj/Program/zz_arith.o
cd $B/obj/Program
$CC -noixemul -m68020 -fbaserel -o $B/out/DirectoryOpus $(ls *.o | grep -v '_asm') $B/obj/chipmark.o assembly_asm.o chipimage_asm.o $B/obj/mydetach.o -L$B/lib -L$B/src/Program -lpchg -lasync -ldebug -lm -lgcc 2>&1 | grep -v "^$" | cut -c1-220
ls -la $B/out/DirectoryOpus 2>&1
