# Directory Opus 4.17 (SVN dopus4-os3/trunk, 04.01.2003) -> AmigaOS 3 (68020+), m68k-amigaos-gcc 16.2

Build: `./build-all.sh` (bash) -> `out/`. `src/` is a COPY of `../diropus4-code-632/dopus4-os3/trunk` (original untouched).
Pipeline, shims and lessons are shared with ../build416 (see its BUILD-NOTES.md for the generic fixes: detach, chip RAM, math base, ...).

## Files the SVN checkout lacks (svn-ignored `*.a`) -> taken from the 4.16 JR package
`Library/data.a` (chip images), `pchg/BuildFreqTable.a`, `pchg/FastDecomp.a`, prebuilt `Program/libasync.a`.

## Source changes in the build copy
- all asm: chip sections `.data_chip` -> `.datachip` (+ `support/chipmark.c` linked first, see build416 notes).
- `Library/dopuslib.c`: math base variable renamed `__MathIeeeSingBasBase` -> `MathIeeeSingBasBase` (libnix soft-float helpers read that name).
- `Library/listview.c`: `nullstring` made non-const (baserel access to a const object in the text hunk does not link).
- `Program/arbiter.c`, `Program/tasks.c`: removed `static` from objects the headers declare `extern` (GCC 16 refuses the mismatch).
- `Config/gadgets.c`: `glass_data[2][]` -> `[2][18]`.  `DOpus_Icon/{iconinfo.h,data.c}`: `LayersBase` typed `struct Library *`.
- `Program/data.c`: detach stack `__stack` 16384 -> 32768; `Program/main.c`: stack check uses real stack bounds in the NODETACH build.
- Not built here (C/asm duplicates): `Program/assembly.c` (the C twin of assembly.asm - kept, the MorphOS makefile
  and the old gcc makefile build it), `Program/chipimage.c`.
- Removed 2026-11-26 as dead (no build path used them): `Program/getusage.asm`, `Library/functions.asm`,
  `Library/graphics.asm`, `DOpusRT/DOpusRTAsm.asm`, `src/printstr.c`. Their C versions are what every makefile builds.

## SDK headers (Aminet, in `sdkdl/`, merged into `sdk/include/`)
Same as 4.16 plus: AHI (`m68k-amigaos-ahidev`), MultiUser API (`MultiUser18api`, vector headers via fd2sfd/sfdc), `devices/newmouse.h`.
`proto/sysinfo.h` is still a stub (sysinfo.library support disabled). `shim/debug.h` = D() macro stand-in for libdebug's `<debug.h>`.
Optional libraries (AHI, MultiUser, popupmenu, xad/xfd, screennotify, cybergraphics, sysinfo) are looked up at run time only.
- `Program/main.c` (library open): the SVN trunk ends the OpenLibrary chain with an unconditional `DOpusBase = NULL;` (debug leftover) -> the program
  could never start ("You need dopus.library v22.20"). Removed. The lookup now tries `PROGDIR:libs/dopus.library`, `PROGDIR:dopus.library`,
  `dopus.library`, `DOpus:libs/dopus.library` in that order and skips candidates whose revision is below DOPUSLIB_REVISION (20), so a stale
  library in LIBS: / memory cannot shadow the shipped one.
- `$VER:` tag added to `dopus.library` (idstring) and `DOpusRT` so the AmigaDOS `version` command can read them from disk.
  (Note: none of the original libraries, including the official 4.17 release 22.22, carried one.) The trunk identifies itself as
  "Directory Opus 4.17pre19" with dopus.library 22.21; the official 4.17 release is library 22.22 (2003-05-20).
- `Library/dopuslib.c`: `static const struct Resident romtag` was discarded by GCC 16 (no reference by name) -> NO romtag in the file -> exec/ramlib cannot
  initialise the library at all (OpenLibrary returns NULL, Lib_Init is never called). Now `__attribute__((used))`. Check a library file with
  `strings`/a hex search for the word 0x4AFC followed by its own address (the official 4.17 library has it at file offset 0xBA94).
  (The 4.16 library was assembler-built, so it was not affected.)
