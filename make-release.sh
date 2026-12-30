#!/bin/bash
# make-release.sh - build the two Aminet archives from out/ (run ./build-all.sh first) and the committed sources.
#   ./make-release.sh [DESTDIR]       default DESTDIR: ../release417/aminet422
# Binary archive: DOpus4NG.lha (drawer DOpus4NG/), source archive: DOpus4NG_src.lha (git archive HEAD, drawer DOpus4NG_src/),
# plus the two .readme files from release/. The sources must be committed (the build id must not end in "+").
. "$(dirname "$0")/common.sh"
D=${1:-$B/../release417/aminet422}
LHA=$B/../toolchain/bin/lha
case "$BUILDID" in *+) echo "uncommitted changes in src/ - commit first"; exit 1;; esac
V=$(strings $B/out/DirectoryOpus | sed -n 's/^\$VER: Directory Opus \([0-9.]*\)\.b\([0-9a-f+]*\) (\(.*\))$/\1 \2 \3/p' | head -1)
set -- $V; VER=$1; BID=$2; shift 2; BDATE="$*"
[ -n "$BID" ] || { echo "no version string in out/DirectoryOpus"; exit 1; }
[ "$BID" = "$BUILDID" ] || { echo "out/ is build .b$BID but HEAD is $BUILDID - run ./build-all.sh"; exit 1; }
DATE=$(date +%d.%m.%Y)
T=$(mktemp -d); P=$T/DOpus4NG; mkdir -p $P/C $P/Libs $P/Modules $P/S $P/Docs $P/extras/Tools $P/extras/UTF8 $P/extras/ViewerTest $P/extras/FileColours $P/extras/Christmas
cp $B/out/DirectoryOpus $P/
cp $B/out/dopus.library $P/Libs/
cp $B/out/ConfigOpus $B/out/DOpus_Disk $B/out/DOpus_Icon $B/out/DOpus_Print $P/Modules/
cp $B/out/DOpusRT $B/out/Split $B/out/Combine $B/out/Checksum $P/C/
cp $B/src/s/DirectoryOpus.HLP $P/S/
cp $B/src/Docs/English/DirectoryOpus.guide $P/Docs/
cp $B/docs/AREXX.md $B/docs/MODULES.md $P/Docs/
cp $B/CHANGES.md $B/KEYS.txt $B/RECIPES.md $B/GPL-README.txt $P/
sed -e "s/@BUILD@/b$BID/" -e "s/@DATE@/$DATE/" $B/release/README.txt > $P/README.txt
cp $B/out/CfgTxt $B/out/Hilite $B/tools/cfgtxt.py $B/tools/gen-cfglayout.py $B/tools/cfglayout.json $B/release/extras/Tools/* $P/extras/Tools/
cp $B/spike/out/unicodefont $B/spike/out/unscii8.uf8 $B/release/extras/UTF8/README.txt $P/extras/UTF8/
cp $B/release/extras/ViewerTest/* $P/extras/ViewerTest/
cp $B/release/extras/FileColours/* $P/extras/FileColours/
cp $B/out/Snow $B/release/extras/Christmas/* $P/extras/Christmas/
cp $B/release/icons/DOpus4NG.info $T/
cp $B/release/icons/DirectoryOpus.info $B/release/icons/Docs.info $B/release/icons/Modules.info $P/
cp $B/release/icons/DirectoryOpus.guide.info $P/Docs/
mkdir -p $D; rm -f $D/DOpus4NG.lha $D/DOpus4NG_src.lha
(cd $T && $LHA -aq $D/DOpus4NG.lha DOpus4NG DOpus4NG.info) || exit 1
# source: exactly the committed tree
S=$T/src; mkdir -p $S; git -C $B archive --prefix=DOpus4NG_src/ HEAD | tar -x -C $S
(cd $S && $LHA -aq --archive-kanji-code=latin1 $D/DOpus4NG_src.lha DOpus4NG_src) || exit 1
cp $B/release/DOpus4NG.readme $B/release/DOpus4NG_src.readme $D/
rm -rf $T
echo "Directory Opus $VER build .b$BID ($BDATE) -> $D"; ls -la $D
