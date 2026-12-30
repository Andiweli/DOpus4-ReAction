#!/bin/bash
# Debug variants of DirectoryOpus: one of the two lister-display changes switched off.
. "$(dirname "$0")/common.sh"
cd $B/src/Program
for v in "nohybrid:-DNO_HYBRID_SIZE" "nomiddle:-DNO_MIDDLE_NAME"; do
  n=${v%%:*}; d=${v#*:}
  T=$B/obj/ProgramBisect_$n; rm -rf $T; mkdir -p $T; cp $B/obj/Program/*.o $T/
  $CC "${CF[@]}" -I. -include $B/shim/dopus_prefix.h -D__NOLIBBASE__ -DWITHPCHG $d -fbaserel -O1 -c main2.c -o $T/main2.o || exit 1
  cd $T && $CC -noixemul -m68020 -fbaserel -o $B/out/DirectoryOpus.$n $(ls *.o | grep -v '_asm') $B/obj/chipmark.o assembly_asm.o chipimage_asm.o $B/obj/mydetach.o -L$B/lib -L$B/src/Program -lpchg -lasync -ldebug -lm -lgcc 2>&1 | head -5; cd $B/src/Program
  ls -la $B/out/DirectoryOpus.$n | awk '{print $5,$9}'
done
# display trace variant: logs every builddisplaystring / drawentry to OUT:dopus_disp.log
n=disptrace; T=$B/obj/ProgramBisect_$n; rm -rf $T; mkdir -p $T; cp $B/obj/Program/*.o $T/
cd $B/src/Program
$CC "${CF[@]}" -I. -include $B/shim/dopus_prefix.h -D__NOLIBBASE__ -DWITHPCHG -DDISPTRACE -fbaserel -O1 -c main2.c -o $T/main2.o || exit 1
cd $T && $CC -noixemul -m68020 -fbaserel -o $B/out/DirectoryOpus.$n $(ls *.o | grep -v '_asm') $B/obj/chipmark.o assembly_asm.o chipimage_asm.o $B/obj/mydetach.o -L$B/lib -L$B/src/Program -lpchg -lasync -ldebug -lm -lgcc 2>&1 | head -5
ls -la $B/out/DirectoryOpus.$n | awk '{print $5,$9}'
