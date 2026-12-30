#!/bin/bash
# Proves that a source change (reformatting, comments) did NOT change the generated code.
#   ./verify-same-code.sh baseline   build everything with a fixed build id and keep a copy of all objects + binaries
#   ./verify-same-code.sh check      build again the same way and compare every object/binary byte by byte with the baseline
# Objects are compiled without -g, so whitespace and comments leave them identical; any difference means real code changed.
set -e
B=$(cd "$(dirname "$0")" && pwd)
KEEP=$B/../verify-baseline
export DOPUS_BUILDID_FIX=VERIF
export SOURCE_DATE_EPOCH=1764115200   # fixed __DATE__/__TIME__ (about.c shows the compile time)
cd "$B"
./build-all.sh > "$B/../verify-build.log" 2>&1 || { echo "BUILD FAILED, see ../verify-build.log"; tail -20 "$B/../verify-build.log"; exit 2; }
snap() { mkdir -p "$1"; (cd "$B" && find obj out -type f \( -name '*.o' -o -perm -u+x \) ! -name '*.log' | sort | while read f; do mkdir -p "$1/$(dirname "$f")"; cp "$f" "$1/$f"; done); }
case "$1" in
  baseline) rm -rf "$KEEP"; snap "$KEEP"; echo "baseline: $(find "$KEEP" -type f | wc -l) files";;
  check)
    T=$(mktemp -d); snap "$T"; bad=0; n=0
    for f in $(cd "$KEEP" && find . -type f | sort); do
      n=$((n+1)); if ! cmp -s "$KEEP/$f" "$T/$f"; then echo "DIFFERS: $f"; bad=$((bad+1)); fi
    done
    for f in $(cd "$T" && find . -type f | sort); do [ -f "$KEEP/$f" ] || echo "NEW: $f"; done
    rm -rf "$T"; echo "compared $n files, $bad differ"; [ $bad -eq 0 ];;
  *) echo "usage: $0 baseline|check"; exit 1;;
esac
