#!/bin/bash
# Full 4.16 -> AmigaOS 3 (68020) build with m68k-amigaos-gcc. Output in out/
cd "$(dirname "$0")"; . ./common.sh
rm -rf obj out; mkdir -p out lib
./build-lib.sh && cp obj/lib/dopus.library out/dopus.library
./build-asm.sh
./build-all-c.sh
rm -f lib/libpchg.a; m68k-amigaos-ar qc lib/libpchg.a obj/pchg/*.o && m68k-amigaos-ranlib lib/libpchg.a
./link-program.sh
./link-others.sh
# diagnostic builds: DIAG=1 ./build-all.sh
if [ -n "$DIAG" ]; then ./build-trace.sh & ./build-nodetach.sh & ./build-stage.sh & wait; fi
echo; ls -la out
