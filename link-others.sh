#!/bin/bash
. "$(dirname "$0")/common.sh"
mkdir -p $B/obj; $CC -noixemul -m68020 -fbaserel -Os -w -c $B/support/chipmark.c -o $B/obj/chipmark.o || exit 1
L() { # name moduledir extra-flags...
  n=$1; m=$2; shift 2; EXTRAOBJ=""; [ $n = ConfigOpus ] && EXTRAOBJ=$B/obj/chipmark.o
  ( cd $B/obj/$m && $CC -o $B/out/$n $EXTRAOBJ *.o -noixemul -m68020 -fbaserel "$@" 2>&1 | grep -v "^$" | cut -c1-200 | head -12 )
  [ -f $B/out/$n ] && ls -la $B/out/$n | awk '{print "OK  ",$5,$9}' || echo "FAIL $n"
}
L ConfigOpus  Config      -fbaserel32 -ldebug -lm -lgcc
L CfgTxt CfgTxt -lm -lgcc
L Hilite Hilite -lm -lgcc
L Snow Snow -lm -lgcc
L Split Split -lm -lgcc
L Combine Combine -lm -lgcc
L Checksum Checksum -lm -lgcc
L DOpus_Print DOpus_Print -ldebug -lm -lgcc
L DOpus_Disk  DOpus_Disk  -ldebug -lm -lgcc
L DOpus_Icon  DOpus_Icon -ldebug -lm -lgcc
L DOpusRT     DOpusRT    -resident
