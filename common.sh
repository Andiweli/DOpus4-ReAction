# source me from bash
ROOT=/run/media/riva/Ventoy/Projects/DO4
export PATH="$ROOT/toolchain/bin:$PATH"
B=$ROOT/build417
CC=m68k-amigaos-gcc
# build id = short git hash of the sources, "+" if they have uncommitted changes (shown in the Version requester)
BUILDID=$(git -C "$B" rev-parse --short=5 HEAD 2>/dev/null || echo "xxxxx")
git -C "$B" diff --quiet HEAD -- src 2>/dev/null || BUILDID="${BUILDID}+"
# DOPUS_BUILDID_FIX=xxxxx forces the id: used by verify-same-code.sh so that two builds of different commits can be compared byte by byte
[ -n "$DOPUS_BUILDID_FIX" ] && BUILDID="$DOPUS_BUILDID_FIX"
CF=("-DDOPUS_BUILDID=\"$BUILDID\"" -noixemul -m68020 -std=gnu89 -w -I$B/shim -I$B/src/include -I$B/sdk/include "-D__aligned=__attribute__((aligned(4)))" -DSCR_GENERAL_NEWLOOKMENU=0)
NDKI=$ROOT/toolchain/m68k-amigaos/ndk-include
asm() { # asm src.a out.o
  vasmm68k_mot -quiet -Fhunk -m68020 -phxass -I$NDKI -I$B/src/include -I$B/sdk/include -I. -o "$2" "$1"
}
