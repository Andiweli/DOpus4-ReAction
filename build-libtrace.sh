#!/bin/bash
# dopus.library with start-up markers -> out/dopus.library.trace (log: OUT:dopus_lib_init.log)
. "$(dirname "$0")/common.sh"
cd $B/src/Library
$CC "${CF[@]}" -include $B/shim/lib_prefix.h -fbaserel -D__NOLIBBASE__ -DLIBTRACE -msmall-code -Os -c dopuslib.c -o $B/obj/lib/zz_dopuslib_trace.o || exit 1
cd $B/obj/lib && $CC -o $B/out/dopus.library.trace -nostartfiles -noixemul -m68020 -fbaserel zz_dopuslib_trace.o $B/obj/chipmark.o $(ls *.o | grep -v '^dopuslib.o$' | grep -v '^zz_dopuslib_trace.o$') -ldebug -lm -lgcc 2>&1 | head -5
ls -la $B/out/dopus.library.trace
