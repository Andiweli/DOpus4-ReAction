# Idea bag (not scheduled)

- ~~Rename conflict: merge~~ DONE in 4.22; open: replace only older / newer files as a button. Was: merge instead of refusing (the OS4 line moves the old destination's contents into the renamed folder).
- **Copy: batch many small files** (read several into the buffer, then write) to cut head movement on a single disk.
- ~~Keyboard: cursor line~~ DONE (see CHANGES.md). Next keyboard ideas: cursor entry info in the status line, Delete on the cursor line (keep the requester), find-as-you-type, range selection.
- ~~Lister redraw: less flicker~~ DONE in 4.22 (the rows were already overwritten; the list was drawn 3-4 times).
- **Self-contained build**: NO_AHI / NO_MULTIUSER / NO_SYSINFO compile switches, built-in replacement for popupmenu.library.
- Port the few remaining pre19 -> pre21 differences if the source for pre20/pre21 turns up.


- **Real 64 bit file sizes** (> 4 GB): the directory reader uses the classic 32 bit FileInfoBlock/ExAll size; a 13 GB file cannot be shown correctly. Needs
  NSD / ACTION_EXAMINE_OBJECT64 (or ExamineFH64-style packets) where the file system supports them.
- **Names longer than 107 characters** are now cut at 107; a long-name aware path (ExAll with longer buffers) would need a larger Directory.name.

- Refactor: split `dofilefunction` cases into one static function per command (one commit each); split `doidcmp` RAWKEY/MOUSE blocks into `handle_rawkey()` / `handle_mouse()`; continue splitting `main()` init.
- UTF-8: 16 px unicode.font (Unscii-16 / Unifont; check licence) for CJK and high resolutions, TTF later; auto-start/commodity for unicodefont;
  DirectoryOpus: viewer, string gadget editing, sorting, typed accented letters; SFS/PFS case folding; UTF-8 keymap; codesets.library / AROS compatibility.
  (CED and Workbench icon labels did not show Unicode with the patch: they use their own text drawing.)
  Shell / console.device (tested 2026-11-30, WinUAE, OS 3.1.4): with unicode.font as the console window font, UTF-8 letters
  whose bytes are all >= 0xA0 show correctly (Latin-1, most Cyrillic). Letters with a byte 0x80-0x9F are broken in any font:
  console.device takes it as a C1 control (C4 8D = c-caron -> 0x8D reverse index = cursor up, C4 9B = e-caron -> 0x9B CSI).
  The Shell takes its font from Font prefs, so this would need a system-wide font change anyway. Not supported; say so.
- File type colours: DONE ([colours] in DirectoryOpus.opts; 4.22: #RRGGBB and @groups); 4.22: ConfigOpus page File colours. Syntax highlighting (done in the viewer):
  (b) viewer: a highlighter that turns source text (C, ASM, scripts, Python, MD, HTML, JS ...) into ANSI colour codes and feeds the existing ANSIRead path
  (can start as an external filter used by a filetype action, later built in). Recognition by extension, shebang, first line.
- Unicode font on older Kickstarts: Text()/TextLength() patch + memory font work down to KS 1.x (TextFit only from V36); DirectoryOpus 4.17 itself needs KS 3.0.

## 4.21: Keys page as the one place for all keys (user wish, 2026-11-29)
- **Functions on keys**: let a [keys] entry run a DOpus function, e.g. `func.quit = f10` or `run "Quit" = f10` / `run "AmigaDOS ..." = ctrl+e`
  (same command syntax as a button: internal command, AmigaDOS, ARexx, Workbench). Today F10 -> Quit needs a menu/button with a shortcut key.
- **Show button / menu / drive shortcuts on the Keys page**: list them (source "Button bank 2: Quit", "Menu: Parent") next to the bindings,
  editable there (writes back the shortcut of that button/menu, so the config stays the single store), and warn about clashes
  (a button shortcut wins over a Keys binding; global Hotkeys swallow the key system-wide).

## Build for older systems (later, after 4.20)
- Variant build `-m68000` (common.sh uses -m68020 for gcc and vasm); check assembly.asm and other asm for 68020-only instructions.
- Test on the emulator with KS 2.04 / 3.1 on a plain A500 config.
- OpenLibrary versions in use: graphics/dos/utility(39)/layers 39, intuition 36/39, workbench 37 -> add fallbacks for KS 2.0x.
- KS 1.3 is out of scope (GadTools viewer, SystemTags, ConfigOpus assume 2.0+).
- Related: replace the T: script + DOpusRT launcher by SystemTags() as an option (keep the script path as fallback).

## Build for newer systems: 68080 (Apollo / Vampire) variant (later)
- The normal -m68020 build already runs on a 68080; this is about using what is extra there, as an OPTIONAL separate build (AMMX/SAGA code crashes on a plain 68k).
- AMMX: hashing loops (Checksum, Split/Combine CRC32), image decoding, copy/fill loops.  Needs vasm with AMMX support and runtime detection (AttnFlags / Apollo core check) or separate binaries.
- SAGA: truecolour picture viewer mode (no palette remap) for PNG/JPEG datatypes; check which screenmodes the Vampire OS exposes through RTG.
- More RAM: raise the copy buffer cap (now 4 MB) and the Split/Combine/Checksum buffers when plenty of fast RAM is free.
- User has example material for the 68080 to try ideas on (ask for the path before starting).

## Found while commenting the sources (branch `pretty`, not fixed there - comments only)

- FIXED after the merge: `Program/arbiter.c` arbiter_process() freed a failed launch entry with the wrong size
  (ProcessStart instead of LaunchList) while it was still linked in the list, and a failed CreateNewProc() left a
  dead entry that made quit wait forever. Entries are now linked only once the process has started.
- DONE 2026-11-26: dead code removed - `getusage.asm`, `Library/functions.asm`, `Library/graphics.asm`,
  `DOpusRT/DOpusRTAsm.asm`, `src/printstr.c`, and ~690 blocks of commented-out code (~3400 lines). Verified
  byte-identical. `Program/assembly.c` was KEPT: it is not dead, the MorphOS makefile builds it instead of the 68k
  assembly.asm. Old code is still in git history (commit before the removal: a6327fa).
- `Library/wildcard.c`: the CAS argument of DoMatchPattern/DoParsePattern means case-INsensitive (confusing name).

- **Snow, next winter**: wind that drives the flakes sideways now and then, a blizzard; a snowman peeking in from the edge and waving;
  a snowman on skis chasing the plow. He could build himself up somewhere (snow piling into a snowman), and when the plow
  rides past he starts the chase; throw (harmless) snowballs at it that burst on the plow, or shake a stick at it.
  Snow as a screen saver: stays resident as a commodity (like the Workbench blankers), snows after N minutes without input,
  any input ends that round. Off: start Snow again (the second start ends the first, the usual commodity way), Exchange,
  or a hotkey (tooltype HOTKEY, e.g. ctrl+alt+s; check it does not clash with DOpus keys). Tooltypes: TIMEOUT, HOTKEY, PLOW.
- **Seasons in one click**: today Christmas means three places (Screen/Palette theme, Iconified.info, Snow + a key). A "Season"
  switch (ConfigOpus page or menu, maybe also a DOpus menu entry) that turns theme, iconify icon and snow on together, and
  everything back exactly as it was (keep the user's own palette/icon). Seasons as small drawers (theme colours, icon, optional
  program), so Easter/autumn can be added without code. Off by default; never changes anything until chosen.
- **4.23 (agreed)**: copy progress (current-file bar every 64 KB, third bar for the whole job in bytes), check long names on OS 3.2,
  directory Sync.
