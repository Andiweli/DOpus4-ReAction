#!/bin/bash
# Detach build + startup stage markers (OUT:dopus_stage.log). Needs ./build-all-c.sh output in obj/Program.
. "$(dirname "$0")/common.sh"
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/chipmark.c -o $B/obj/chipmark.o || exit 1
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/mydetach.c -o $B/obj/mydetach.o || exit 1
T=$B/obj/ProgramStage; rm -rf $T; mkdir -p $T
$CC -noixemul -m68020 -Os -w -c $B/support/stages.c -o $T/zz_stages_asm.o || exit 1
cd $B/obj/Program
cp $(ls *.o | grep -v _asm) $B/obj/chipmark.o assembly_asm.o chipimage_asm.o zz_dosname.o zz_arith.o $T/ 2>/dev/null
cd $T
$CC -noixemul -m68020 -fbaserel -o $B/out/DirectoryOpus.stage $(ls *.o | grep -v '_asm') assembly_asm.o chipimage_asm.o zz_stages_asm.o $B/obj/mydetach.o -L$B/lib -L$B/src/Program -lpchg -lasync -ldebug -lm -lgcc 2>&1 | grep -v "^$" | cut -c1-200
ls -la $B/out/DirectoryOpus.stage
