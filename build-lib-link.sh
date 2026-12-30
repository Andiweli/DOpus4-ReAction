#!/bin/bash
. "$(dirname "$0")/common.sh"
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/chipmark.c -o $B/obj/chipmark.o || exit 1
cd $B/obj/lib && $CC -o dopus.library -nostartfiles -noixemul -m68020 -fbaserel dopuslib.o $B/obj/chipmark.o $(ls *.o | grep -v '^dopuslib.o$') -ldebug -lm -lgcc 2>&1 | grep -v "^$" | cut -c1-200 | head -30; ls -la $B/obj/lib/dopus.library 2>&1
