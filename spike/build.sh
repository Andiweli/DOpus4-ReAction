#!/bin/bash
# Builds the UTF-8 spike: out/utf8test (step 1), out/unicodefont + out/utf8test2 (step 2), out/unscii8.uf8.
# needs ../../fontdl/unscii-8.hex (Unscii-8, public domain)
. "$(dirname "$0")/../common.sh"
S=$(cd "$(dirname "$0")" && pwd)
mkdir -p $S/out
python3 -I $S/tools/hex2uf8.py $ROOT/fontdl/unscii-8.hex $S/out/unscii8.uf8 || exit 1
for t in "utf8test utf8test.c ufont.c" "unicodefont unicodefont.c ufont.c" "utf8test2 utf8test2.c" "sizeprobe sizeprobe.c"; do
  set -- $t; o=$1; shift
  # NOTE: no -fbaserel: the Text() patch runs on foreign tasks and must not depend on A4
  $CC "${CF[@]}" -O2 -I$S $(for f in "$@"; do echo $S/$f; done) -o $S/out/$o 2>&1 | head -20
done
ls -l $S/out
