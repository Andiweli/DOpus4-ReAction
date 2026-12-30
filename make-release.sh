#!/bin/bash
# make-release.sh - pack the drawer DOpus4-ReAction from out/ (run ./build-all.sh first) into a ZIP.
#   ./make-release.sh [FILE.zip]       default: DOpus4-ReAction.zip in out/
. "$(dirname "$0")/common.sh"
Z=$(realpath -m "${1:-$B/out/DOpus4-ReAction.zip}")
[ -f "$B/out/DirectoryOpus" ] || { echo "run ./build-all.sh first"; exit 1; }
T=$(mktemp -d); P=$T/DOpus4-ReAction; X=$P/extras
mkdir -p $P/{C,Libs,Modules,S,Docs,Catalogs/deutsch} $X/{Tools,UTF8,ViewerTest,FileColours,Christmas}
cd $B || exit 1
cp out/DirectoryOpus CHANGES.md KEYS.txt RECIPES.md GPL-README.txt release/LIESMICH.txt $P/
sed -e "s/@BUILD@/b$BUILDID/" -e "s/@DATE@/$(date +%d.%m.%Y)/" release/README.txt > $P/README.txt
cp out/dopus.library $P/Libs/
cp out/{ConfigOpus,DOpus_Disk,DOpus_Icon,DOpus_Print} $P/Modules/
cp out/{DOpusRT,Split,Combine,Checksum} $P/C/
cp src/s/DirectoryOpus.HLP src/s/DO_Deutsch.HLP $P/S/
cp src/Docs/English/DirectoryOpus.guide docs/AREXX.md docs/MODULES.md $P/Docs/
python3 -I tools/catalogs/ct2catalog.py $P/Catalogs/deutsch || exit 1
cp out/{CfgTxt,Hilite} tools/{cfgtxt.py,gen-cfglayout.py,cfglayout.json} release/extras/Tools/* $X/Tools/
$CC "${CF[@]}" -O2 -Ispike spike/unicodefont.c spike/ufont.c -o $X/UTF8/unicodefont || exit 1
cp release/extras/UTF8/* $X/UTF8/
cp release/extras/ViewerTest/* $X/ViewerTest/
cp release/extras/FileColours/* $X/FileColours/
cp out/Snow release/extras/Christmas/* $X/Christmas/
cp release/icons/DOpus4-ReAction.info $T/
cp release/icons/{DirectoryOpus,Docs,Modules}.info $P/
cp release/icons/text.info $P/README.txt.info
cp release/icons/text.info $P/LIESMICH.txt.info
cp release/icons/DirectoryOpus.guide.info $P/Docs/
rm -f "$Z"; (cd $T && zip -qr "$Z" DOpus4-ReAction DOpus4-ReAction.info) || exit 1
rm -rf $T; ls -la "$Z"
