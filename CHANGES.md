# Functional changes (beyond the porting fixes), newest last


## ReAction edition, step 1 (based on 4.22)

- Messages and questions, the progress window and six dialogs (Rename, Select, Protect, MakeLink, Search, list of parent
  directories) are ReAction windows: they can be moved and closed with the close gadget, and follow the screen font.
- Files: src/ra (helper layer), src/Library/ra_lib.c, src/Program/ra_prog.c, radialogs.c, raprogress.c.
- ReAction (V44, AmigaOS 3.5 and newer) is opened at run time. Without it, with too little stack or after
  "SetEnv DOpusNoReAction 1" the former windows are used, so AmigaOS 3.0 and 3.1 still work.
- Not changed: listers, buttons, viewer.
- Build: common.sh looks for the compiler in /opt/m68k-amigaos (or $TOOLCHAIN), modules are compiled in parallel.

## ReAction edition, step 2

- Format, DiskCopy, Install (DOpus_Disk), Icon information (DOpus_Icon), Print and Print directory (DOpus_Print) are ReAction
  windows. Files: radisk.c, raicon.c, raprint.c and ra_mod.c in the module directories. The work itself is done by the same code.
- Return does not start Format, DiskCopy or Install; the disk name counts as typed (before: only after Return).
- **ConfigOpus could seem impossible to leave** (Config/main.c): in the menu layout Okay reopened the same page, Cancel was hidden
  and the window had no close gadget, so the Configure menu was the only way out. Now the window has a close gadget (asks Use / Discard /
  Stay if something was changed; classic layout: = Cancel) and a page's Okay = Use. New ConfigOpus string 696.
- After Save, Okay / Use tells DirectoryOpus "changed" also when nothing else was edited (the Okay overwrote lchanged = 2).
- ConfigOpus ended silently if its own screen was too low for the window (higher title bar): the screen is made higher now.
- A ReAction window that opened on another screen would be invisible: it is closed and the classic window is used (ra/ra.c ra_open).

## ReAction edition, step 3

- **ConfigOpus opens on its main screen again** (Config/main.c, main9.c, gadgets.c), as in 4.16: one button per page plus
  Save / Use / Cancel. The pages that are new since 4.16 (Options, Keys, File colours) have buttons in a second column.
  The menu layout of 4.22 is still there: `SetEnv SAVE DirectoryOpus_ConfigUI menu`.
- **Column headings in the listers** (Program/columns.c (new), main.c, main2.c, doidcmp.c). Left click = sort by the
  column, again = reverse order; drag a border = width; drag a heading = move the column; right button = menu to show and
  hide columns, or back to the default columns. Buffer and device lists have an empty heading.
- The columns are remembered at once in `ENVARC:DirectoryOpus_Columns`; they win over the columns in the configuration
  file at start-up. A change made with ConfigOpus / List format is taken over there too. A damaged variable is ignored.
  The sort order is part of the configuration (ConfigOpus: Save).
- Size, protection and date are now clipped when their column is narrow. A size changes to 378K form, then to `*`: a
  number with missing digits would mislead.
- `lister.header = no` (DirectoryOpus.opts, section [options]) switches the headings off. On a very low screen they are
  left out before the number of button rows is reduced.

## Rename never destroys a non-empty directory  (Program/main22.c, FUNC_RENAME)
Renaming onto an existing *non-empty directory* used to delete that directory recursively (Bugs.txt: "needs fixing ASAP"; fixed in
the OS4 line, 4.17.36 / 4.18.18). Now: error "object exists" through the normal Retry/Skip/Abort requester; nothing is deleted.
Replacing an existing *file* (after the usual question) and removing an empty directory behave as before.

## Copy: read errors are no longer ignored  (Program/main5.c, copyfile)
A failed Read() returned -1 and was ignored: the copy reported success and left a truncated file. Now the copy fails with the DOS error
and the incomplete destination is deleted (as for write errors).

## Copy: bigger buffer, fewer seeks  (Program/main5.c, copyfile; Program/dopus.h COPY_BUF_MAX)
Buffer = the whole file if it fits, otherwise a chunk, limited to **75% of the largest free memory block and 4 MB** (min 16 KB).
Previously: half the file, max 128 KB, per file. A file that fits is read and written in one piece, with plain Read/Write; the
asynchronous read-ahead (which keeps reading the source while writing, i.e. moves the head on a single disk) is only used for files
that need several chunks. If the allocation fails the buffer is halved as before.

## Sizes were shown as literal "%qd"  (Program/main2.c, main12.c, main13.c, main17.c, main22.c)
libnix's printf supports `ll` but not the BSD `q` modifier. All sites now use `%lld` / `%llu` (the arguments are long long).

## Copy progress with big buffers  (Program/main5.c)
Large buffers are filled and written in 64 KB slices (COPY_PROG_SLICE), updating the progress bar and checking for abort between
slices. Disk behaviour is unchanged (read whole buffer, then write it). A short Write (disk full) is now treated as an error.

## Items of the official 4.17 final (26.05.2003, library 22.22) that the pre19 trunk lacks
1. Copy does not try to set the source's archive bit on write-protected volumes (Program/main5.c volume_write_protected, main22.c, main18.c).
2. ARexx All / None / Toggle: optional window parameter, 0 = left, 1 = right, other = current lister (Program/main15.c).
3. Adding icons on OS3.5+ uses DefIcons for files without a configured filetype icon (Program/main4.c iconwrite).
4. Iconify to buttons opens its window on the Workbench screen (Program/main11.c).
5. ConfigOpus opens on DOpus's own private screen when possible (Config/main.c open_screen).
6. dopus.library 22.22: LStrnCmpI (and LStrnCmp) compared one character too many and used a signed char difference
   (Library/functions.c). Visible effect: prefix tests such as filename completion.
Also fixed: the remaining "%4qd" / "%9qd" / "%8qd" formats (K/M/G size mode, print module).

## Lister: sizes no longer cut off at the default layout  (Library/dopus_stuff.c, Program/main2.c)
Name column 32 characters + size column 8 characters (7 digits + margin) = 40 characters, but a lister of a 640 pixel wide window shows
about 36: the last digits of the size were hidden behind the lister's right edge. Default name column is now 29 characters (232 px).
This only affects NEW / default configs; an existing config keeps its own lengths: ConfigOpus -> "Displayed Lengths" -> Name (pixels, 232).
`setsizedisplen()` also kept pixel widths in `char` variables (overflow with wide fonts); now `int`.

## Comment is never recursive; new function CommentRec is  (Program/main22.c main15.c dopusfunctions.[ch]; Config/*)
Bugs.txt: the comment of a directory was written to every file and directory inside it. Now:
- **Comment** (button, menu, hotkey): original Okay / All / Cancel requester; a directory gets only its own comment. "All" = same comment for
  all selected entries without asking again.
- **CommentRec**: new internal function, same code with recursion = the original Comment behaviour (a directory's comment is written to
  everything inside). Put it e.g. on the RIGHT mouse button of the Comment button (ConfigOpus -> edit the button -> RMB function -> pick
  "CommentRec" from the command list). Also available as an ARexx command.
- ARexx **Comment** is now non-recursive too (same as the button); **CommentRec** is the recursive ARexx command. Scripts that relied on the
  old recursive Comment must use CommentRec. The AmigaGuide manual and the English on-line help (s/DirectoryOpus.HLP) are updated.
ConfigOpus: the command list shows CommentRec; its hard-coded length (94 of 95 entries, "Version" was never listed) now covers all entries.

## Build id in the version  (Program/about.c, common.sh)
The version text now carries a build id: "v4.17pre19.b9fa4c" = ".b" + the short git commit hash of the sources the binary was built from
(a "+" is appended if the sources had uncommitted changes). Visible in the Version requester, the About requester, the $VER tag
(`version DirectoryOpus full`) and the status line. The build scripts pass it as -DDOPUS_BUILDID. Workflow: commit first, then build.

## Lister display batch  (Program/main2.c, builddisplaystring)
- **Long names as "Begin...end"**: a name that does not fit its column shows its start, "...", and its end (the extension and a few characters
  before it are kept) instead of being cut at the right. Falls back to the old cut when the column is far too narrow (< ~9 characters).
  Display only: names, sorting and selection are unchanged.
- **Hybrid sizes**: exact bytes up to 9,999,999 (7 digits); above that the compact K/M/G form of the existing "KMG" display mode is used
  (e.g. 13.0M), so the number never overflows the size column. The unit convention (1024-based, plain K/M/G letters) is the program's existing
  one; the final choice (KB vs KiB, 1000 vs 1024) is still open and is a one-place change.

## Crash fixes for "data" (Guru #8000000A scrolling a lister with big / long-named files)  (Program/main2.c, main4.c, archive.c, main12.c)
Found with the user's test folders (very long names with high-ASCII characters, files of 20 MB, and a 13 GB file). Three data-dependent overruns:
- **Size buffer**: `sizebuf[20]`; since the %qd -> %llu change a NEGATIVE 64 bit size (see next point) printed as a 20-digit unsigned number = 21 bytes.
  Now `sizebuf[32]`, and negative sizes are interpreted as unsigned 32 bit.
- **fib_Size is a signed LONG**: files of 2 GB or more came back negative. The directory reader now stores `(ULONG)fib_Size` (2-4 GB files show correctly;
  above 4 GB the classic 32 bit field cannot hold the size - real 64 bit sizes would need NSD/64 bit packets, see IDEAS.md).
- **Unbounded strcpy of names and comments**: ExAll's name/comment were copied into the 108 / 80 byte FileInfoBlock fields without a length check (a long name overruns the
  stack); same for archive entries (xad names). Now bounded copies (names longer than 107 characters are cut).
Also `char buf1[20]` (disk size text) -> 32.

## Keyboard navigation: cursor line  (Program/cursor.c (new), select.c, doidcmp.c, main2.c)
A cursor line (thin frame around one row, active lister only; colour configurable, see below) with the usual keys:
Up/Down move it (Shift = page, Ctrl = first/last; the mouse wheel still only scrolls); **Ctrl+Enter / Shift+Enter** enter a directory,
open a device or launch a file (the double-click action; Shift+Enter used to be "buffer list"); Enter = path gadget as before; **Space** toggles the
selection of the cursor entry and moves down, **Shift+Space** moves up; Backspace = Parent; Alt+Enter = device list (unchanged); Tab = other lister.
The mouse code was split first (`toggleselect()`, `activate_entry()` in select.c) so mouse and keyboard share one implementation.
- **Cursor memory**: each buffer remembers its cursor entry; after **Parent** the cursor lands on the directory just left.
- **Esc** leaves the device list / other special lists and returns to the previous directory; **Esc in the path gadget** cancels the edit
  (a StringExtend edit hook ends the gadget with code 0x45; doidcmp restores the real directory).
- **Letter jump**: a typed letter moves the cursor to the next entry (after the cursor, wrapping) starting with it - files AND folders; the same
  letter again goes on. Lister popup menu: "Letter jump: files only" restores the old rule (lower case = files, Shift = everything).
- **Commands act on the cursor line when nothing is selected** (Read, Show, Copy, Rename, Comment, ... and any function string using {f} {F} {o} {O}):
  dofunctionstring() puts the cursor entry through the existing "single file" mechanism (select, run, deselect). Delete is excluded on purpose
  (single-file mode skips its confirmation requester).
- **Cursor frame colour**: ConfigOpus -> Colours -> last item "Cursor frame" (uses the former config byte pad3 = `cursorcol`; pen 0 = inverted frame, the default).
- The frame is part of each row's pixels (drawn by entry_text()), so every repaint includes it; scrolling by blitting would drag it along, therefore
  cursor_goto() repaints the old row without the frame before the offset changes (see the header of cursor.c).

## UTF-8 file names (display)  (Program/utf8.c (new), main2.c, popupmenu.c, configflags.h)
Lister popup menu "UTF-8 file names" (per lister, saved with the config): names that are valid UTF-8 with multi-byte characters are shown as ISO-8859-1
(the rest as look-alikes or '?'). Display only - the entry keeps its real bytes, so every operation works on the true name.
For real Unicode glyphs (Greek, Cyrillic, symbols...) see the optional extras/UTF8 package: a memory font "unicode.font" plus patches of
graphics.library Text()/TextLength()/TextFit() active only for that font; with it selected as the lister font DirectoryOpus needs no change.

## Source tidy-up  (main.c, cursor.c, ARCHITECTURE.md)
`main()` startup split into startup_check_os/stack/open_dopuslib/open_libraries; ARCHITECTURE.md is a source map; new code is commented.

## DATA-LOSS FIX: files of 2 GB or more were "copied" as EMPTY files  (Program/main5.c copyfile)
copyfile() kept the size in a signed `int` (`size=cfinfo.fib_Size`) and looped `while (size>0)`: for a file of 2 GB or more the value is negative, the
loop never ran, and the function returned SUCCESS with an empty destination file. Move then deleted the source. (Pre-existing in the 4.17 trunk and
in every earlier test build of this project, including release pimp1.) Now: 64 bit sizes, the loop runs to end of file, progress values are scaled to
fit the int-based progress messages, and a source that delivers fewer bytes than its directory entry announced is an error (destination deleted, source kept).

## Real sizes above 4 GB  (Program/bigsize.c (new), main2.c getdir, main18.c getdircontentsinfo, main5.c)
The classic 32 bit size cannot hold them; WinUAE's directory file system reports 0xFFFFFFFF ("4 GB or more"). For exactly that value the real size is now
asked from the handler with the MorphOS/WinUAE packet ACTION_EXAMINE_OBJECT64 (26408; the 64 bit size comes back in the FileInfoBlock reserved area).
Handlers that do not know the packet answer "action not known" and the old value stays. Used by the lister, GetSizes and Copy (progress; unknown size = copy to EOF).

## ConfigOpus navigation  (Config/main.c, main9.c, data.c, config.h, main1.c)
- **No main screen**: ConfigOpus opens on the page used last (ENV/ENVARC DirectoryOpus_ConfigPage), first time on Buttons.
- **Pages menu** (last menu of every strip), two levels: Buttons, Drives, Filetypes, Hotkeys, Menus, Operation >, Screen >, System > (sub-pages = the side buttons).
  Pages are blocking functions with their own event loops: getintuimsg() turns a pick into a click on the current level's Okay gadget, keeps injecting
  fake Okay clicks (message without reply port) until the main loop is reached, which opens the target and clicks the sub-page button (cfg_goto/cfg_subclick).
- **Configure menu**: Use and Cancel added (Save keeps ConfigOpus open; a later Use still reports "changed"). A page's own Okay = Use, Cancel = Cancel.
- **System page**: Show pattern merged into Modules (one page: module list + pattern block); side gadget IDs after Modules are translated (SYSSIDE/SYSTAB).

## Text configuration inside ConfigOpus  (CfgTxt/cfgcore.c (shared core), Config/textcfg.c, Config/cfgcore_cfg.c)
The converter is now a core library (cfgcore: dump / build with error returns instead of exit) used by the CfgTxt tool *and* by ConfigOpus.
Configure menu: **Save text...** writes the configuration as it is right now (unapplied edits included) as a .cfgtxt file; **Open text...** builds a binary
configuration from a text file and loads it like Open (menu layout only; the text is never the file Save writes - Save keeps using the real .CFG).
Errors in the text are reported with their line number and nothing is loaded. The temporary binary lives in T:.

## Lister colours by file name  (Program/keys.c kb_name_colour(), main2.c)
DirectoryOpus.opts section `[colours]`: `*.c = 6` (pattern with * and ?, no case, pen 1..15; first match wins, up to 48 rules). Unselected files only;
selected files and directories keep their configured colours.

## Hilite - syntax colouring to ANSI  (src/Hilite/hilite.c, new tool)
`Hilite FROM [TO] [LANG C|ASM|SCRIPT|PYTHON|MD|HTML|JS]`: comments green, strings yellow, keywords cyan, numbers magenta, preprocessor blue. Language from the
extension. Use it as a filetype action: `Hilite {f} T:hl.ans` then ANSIRead/MultiView on T:hl.ans. Line based, not a parser.

## ConfigOpus Keys page  (Config/keyspage.c)
Pages menu -> Keys: list of the keyboard actions; select one, then Set key / Add key and press the key (Ctrl/Shift/Alt included; Esc cancels),
No key = unbind, Default = back to the built-in key. Writes only the action lines of [keys] in DirectoryOpus.opts, everything else in the file is kept.
A key taken for one action is removed from the others. The list shows what the FILE says ("(default)" = no line).

## Re-read listers after un-iconify  (Program/main11.c; backport of 4.18.41)
DOS change notification is switched off while iconified, so the listers could show stale contents afterwards. Both listers are now re-read (selection kept)
when the program is brought back from an icon or from buttons.

## Viewer: colour for source, scripts and Markdown  (Hilite/hilitecore.h shared with the Hilite tool; Program/hilite_prog.c, view.c)
Read / SmartRead on a file whose name says what it is (.c .h .asm .s .i .rexx .script .sh .py .js .html .xml .md and S:Startup-Sequence, files starting with `;`,
`#!`, `.key`, a ARexx comment) shows it through the viewer's ANSI mode with colours; files that already contain ESC codes, Hex Read and files over 1 MB are untouched.
Markdown is rendered: headings (H1 underlined), bullets and numbered lists, quotes, code blocks, tables (bars), rules, **bold**, *italic*, `code`, [links](url).
Assembler: labels, mnemonics, registers (red), directives, #$hex; AmigaDOS scripts: .key/.bra/.ket header, $variables, <args>, commands; ARexx: /* */ comments, keywords.
Switch off with `viewer.highlight = no` in the [options] section of DirectoryOpus.opts. Hilite (the tool) got the same languages.

## Numeric keypad keys  (Program/keys.c, Config/keyspage.c; backport idea of 4.17.35)
New key names kp0..kp9 in DirectoryOpus.opts and the Keys page. Defaults added: kp8/kp2 up/down, kp7/kp1 first/last, kp9/kp3 page up/down (those keys no longer type digits for find-as-you-type).

## "Directory not empty" requester  (Program/main22.c; backport of 4.18.40)
Shown as Delete | All | Abort | Leave. Leave - here and in the file delete requester - keeps the entry selected and goes on with the next one.
(An earlier "order fix" in the 4.20 test builds was itself wrong and made Abort delete everything - see "Fixes from the 4.20 test round" below.)

## Split and Combine  (src/Split, src/Combine; shared core src/Split/splitcore.h, host-tested with tests/split_host.c)
`Split FROM [TO dir] SIZE=1440K | PARTS=n [FORCE] [NOCHECK] [QUIET]` cuts a file (normally an archive: lha, lzx, 7z, tar.gz ...) into pieces of an exact size
(all pieces exactly SIZE bytes, only the last is shorter; SIZE accepts 880K, 1.44M, 700000, 2G; K/M/G = 1024 based; max 2047M).
Pieces are NAME.001, NAME.002 ... (same as 7-Zip volumes and HJSplit, so a plain `cat`/`copy` on any system, or 7-Zip, puts them together too) plus NAME.split,
a small text manifest (original name, total size, piece size, count, CRC32).  Free space on the destination is checked first; on any error everything made is removed.
`Combine FROM [TO file|dir] [DELETE] [FORCE] [QUIET]`: FROM = any piece, NAME.split, or NAME without .001.  Before writing it checks that no piece is missing, that sizes
agree with the manifest, writes NAME.combine and renames it only after the CRC32 matched (a damaged or mixed-up set writes nothing).  DELETE removes the pieces
after a verified join.  Works without NAME.split (e.g. pieces made elsewhere): then it can not verify and returns WARN.
Return codes: 0 ok, 5 warning (nothing to do / unverified), 10 error.

## Pictures by double-click  (Program/main15.c, main7.c check_is_picture)
Double-click on a file that has no specific filetype (the "Default" action or none) now asks datatypes.library: if the file is a picture (GIF, PNG, JPEG, BMP ...
whatever picture.datatype classes are installed) it is shown by the existing picture viewer (LoadPic's datatypes path). IFF stays on its own fast path.
Animated GIF: only the first frame (needs animation.datatype, not done).  Archives (tar, tgz, 7z, zip ...) were already entered on double-click through
xadmaster.library whenever an installed XAD client recognises them - nothing to change, it only needs the clients.

## Checksum  (src/Checksum; core checkcore.h host-tested against md5sum/sha1sum/sha256sum/zlib on 17 files incl. all padding edge cases)
`Checksum FILE/M [ALGO CRC|MD5|SHA1|SHA256|ALL] [TO list] [CHECK list] [QUIET]`: prints `HEX  name` per file (md5sum/sha*sum format; default SHA256, ALL = all four).
TO writes the list to a file; CHECK verifies a list made by md5sum/sha1sum/sha256sum or by this tool (algorithm from the length of each value; names as written,
then beside the list) with OK / FAILED per file.  Return 0 ok, 5 directory skipped, 10 mismatch / unreadable.  Button: `Checksum {F} ALGO=MD5` (output window);
verify: select the list and `Checksum CHECK "{f}"`.  Pairs with Split/Combine: the CRC32 in NAME.split is the same CRC32 this tool prints.

## Fixes from the 4.20 test round  (tested in WinUAE, OS 3.1.4, 68040)
- **Quit with viewers open crashed (#80000004)** when the last viewer closed: the arbiter replied a message twice, the second reply went
  into a dead stack frame (Program/arbiter.c, ARBITER_REMOVE).
- **ConfigOpus asked "exit without saving?" / "changes not applied"** after mere browsing or on the Screen mode page: change tracking now
  compares the configuration contents (a hash that follows strings) instead of "a page was left with Okay" (Config/main.c, main7.c, screen.c).
- **Viewer froze ("Counting lines...")** on coloured text: the asm line counter wrote its tab size into the code hunk; replaced by C
  (Program/ansicount.c).
- **Viewer showed every text file as hex in SmartRead** (double-click on text, "output to file" results): the asm line counters
  `_countlines`/`_smartcountlines` read their argument from register a0 (SAS/C convention), gcc passes it on the stack
  (Program/assembly.asm).
- **Pictures: "File is not ILBM" for JPEG/PNG** hid the real datatypes error; the status line now shows it (Program/iffload.c).
- **"Directory not empty" requester**: simplerequest() puts its 2nd button rightmost with result 0; the test builds passed the buttons in
  an order that made **Abort delete all directories without asking**, Leave abort and All leave. Back to the 4.16 order (Program/main22.c).
- **CfgTxt froze the Amiga**: a 10 KB struct copy on the 4 KB default Shell stack (CfgTxt/cfgcore.c write_cfg, also used by ConfigOpus
  Open text). Combine (5.3 KB), Split and Checksum moved their path buffers off the stack too.
- **Checksum**: FILE accepts AmigaDOS patterns (`#?.lha`); a pattern no longer sums its own TO list (full path compare).
- **Split / Combine / Checksum**: `HELP`, `?` `?` and a bare call print a description of all options with examples.
- **Join renamed to Combine**: AmigaOS has its own `C:Join` (concatenates files, `Join a b AS c`) with a different template; copying ours
  to C: would have replaced it and broken scripts, and with both in the path a button could run the wrong one. Split keeps its name.

# 4.21  (branch v421)

## Missing programs are reported  (Program/custom.c program_exists, main15.c ftype_doubleclick)
A file type, button or menu entry whose program is given with a path (`SYS:Utilities/Visage {f}`) and does not exist used to fail
silently (the script's output goes to NIL:, DOpus said "OK"). Now: a button / menu says "Program not found: ..." in the status line;
a double-click asks 'File type "X" wants to start ... but that program was not found. Show the file with Directory Opus instead?'
- Show = DOpus's own handling (archive, picture, text). The check suppresses "please insert volume" requesters. Bare command names
(`LHA`) are not checked: only the Shell knows its path.

## Which configuration is in use  (Program/main1.c, main.c get_config_file, about.c; Config/main.c)
The Version requester shows the full path of the configuration file (or that the built-in defaults are in use); ConfigOpus shows it
in its title bar. A name given with `-c` / CONFIGFILE / ARexx LoadConfig that does not exist used to load S:DirectoryOpus.CFG silently;
now the status line says "Configuration X not found - using Y". The name may be given with or without `.CFG`.

## Keys that run functions  (Program/keys.c; Config/keyspage.c)
`run "FUNCTION" [quiet|async|reload|rescan] = keys` in the [keys] section of DirectoryOpus.opts: the key runs FUNCTION like a button
(`*Quit`, `&REXX:x.rexx {f}`, `ed {f}` ...). Keys may now also be letters and digits with ctrl / alt / shift, matched through the
keymap (ctrl+z is the key labelled Z on any layout). See KEYS.txt.

## Keys page: everything in one list  (Config/keyspage.c)
Besides the actions, the ConfigOpus Keys page lists the run lines ("New function" adds one) and every button, menu entry, drive
button and global hotkey that has a shortcut key; Set key / No key change them. A key also used by a button / menu / drive / hotkey
(those win) is reported in the title bar. Cancel restores everything. Saving changes each line where it stands (unchanged lines,
comments included, stay word for word); new lines go to the end of [keys]. Long functions are listed as "begin...end".

## Delete requester names the entry  (Program/main22.c)
Deleting the cursor entry (or one selected entry) asks 'Do you really wish to delete "name"?' instead of "selected entries".

## Default configuration only with installed archivers  (Library/dopus_stuff.c DoDefaultConfig)
Without a configuration file the LHA / Arc / Zoo file types are only created if the command is resident, in C: or in the Shell
path; otherwise DOpus's own handling takes over. (Configure -> Default in ConfigOpus, which has no Shell path, keeps them.)

## ConfigOpus fixes  (Config/options.c find_opts_file, main.c clear_content)
- The Options and Keys pages read and wrote DirectoryOpus.opts one drawer too high when DirectoryOpus had started ConfigOpus
  (ConfigOpus inherits DirectoryOpus's PROGDIR:): they showed none of the file's settings, and saving created a second file there.
  This was already wrong in 4.20.
- Menu layout: no stray white line under Okay after Configure -> Open text.

## xadmaster.library on demand  (Program/main.c LoadXADlib, main2.c, main15.c)
XAD was only used when another program had loaded it. Now it is loaded (once, then kept) when a path points into a file or archive,
or on a double-click on a file with an archive extension. Also fixes a NULL dereference if OpenLibrary() failed.

## Viewer colours readable on any palette  (Program/hilite_prog.c hilite_fit_pens, view.c)
The colouring's ANSI colours are pens, not colours: "blue" was pen 4, orange on grey with the usual palette. Colours whose pen is too
close to the background are moved to the nearest readable pen (preferring unused ones); readable ones stay.

## Documentation
docs/AREXX.md (scripting guide: ports, results, useful commands, pitfalls, 4.2x changes), docs/MODULES.md (what the modules do,
search order, how DOpus starts them and talks to them).

## Lister pop-up menu built from garbage, crash at quit  (sdk/include/inline/popupmenu.h)
Reported on OS 3.2.3 with 4.20: quitting DOpus gave "Software Failure 0100000F Memory header not located" inside
popupmenu.library. Cause: the hand-written varargs wrappers (PM_MakeItem, PM_MakeMenu, PM_ExLst, PM_SetItemAttrs ...) were
`static inline`; gcc inlined them, so only the FIRST tag was stored and popupmenu.library read stack garbage as the rest of the
tag list. The menu was built from random tags (one item got a garbage sub-menu pointer) and PM_FreePopupMenu() at quit freed a
non-existent address. OS 3.2's exec stops on that; older systems silently corrupted memory. The wrappers are now real calls
(noipa/noinline, like AMIGA_VA_WRAPPER_ATTR in the NDK). Only seen with popupmenu.library installed (it is optional).

## Lister pop-up menu with sub-menus  (Program/popupmenu.c)
The menu was one flat list of about 26 rows (~250 pixels) and its bottom was cut off on 256-line screens. Now: Sort by ▸,
Reverse order, Directories ▸ (mix / dirs first / files first), Name sorting ▸, then Size as K/M/G, UTF-8 names and
Letter jump: files only. Same item IDs, so the handling code is unchanged. New string STR_DIRS_MENU (422, "Directories").

## Cursor frame only after the keyboard was used  (Program/cursor.c, keys.c, select.c, main2.c; Config/options.c)
User feedback on 4.20: the orange cursor frame appeared "at random places" whenever the lister was changed, although nothing
was selected. New option `cursor.show` (DirectoryOpus.opts, ConfigOpus Options page "Cursor frame: Auto / On / Off"):
- auto (default): hidden until a cursor key, Space, Enter or a letter is used. The first key only shows the frame (a typed
  letter shows it and jumps); a mouse click into a lister hides it again.
- always: the 4.20 behaviour.  never: no frame; the cursor keys scroll the list like in 4.16; Space/Enter do nothing.
A hidden cursor is never the implicit target of a command (buttons with nothing selected do nothing, as in 4.16).
New ConfigOpus strings 674-677.

## Workbench start with too little stack  (Program/main.c main(), main20.c quit())
Started from Workbench without an icon (or with a small stack in it) DOpus ran on 4096 bytes and refused to start ("You need at
least 16384 bytes of stack"). main() now allocates `__stack` (32 KB, data.c) itself and runs the program on it (exec StackSwap);
quit() returns there through longjmp so the original stack is restored before exit. Shell starts are unchanged (the detach code
already gives 32 KB). Reported on OS 3.9 / A4000T.

## ConfigOpus black screen on RTG systems  (Config/main.c open_screen)
While configuring, DOpus's screen is private, so ConfigOpus could not lock it and opened its own screen with BestModeID() and no
monitor: a native mode, invisible on a graphics-card-only display (black screen; OS 3.9 / A4000T). The new screen now follows DOpus's
screen (or the default public screen): same monitor for a native mode, the very same mode ID for an RTG mode.

## ConfigOpus: Options and Keys pages read past a table  (Config/main.c showconfigscreen)
The help/title name of a page was taken from mainmenugads[page]; the Options (20) and Keys (22) pages are past its 14 entries, so a
random pointer was copied (MuForce: byte read from address 0 on every opening, also after the page's own Okay). Existing since 4.20.

## ConfigOpus: page change read freed memory  (Config/main.c cleanconfigscreen)
The side gadgets were freed and then clear_content() read the Okay button's position from them (MuGuardianAngel; on every page
change and page Okay in the menu layout). The pointer is now cleared with the memory. Existing since 4.20.

## Viewer: busy pointer stayed on after an ARexx Read  (Program/main22.c dofilefunction)
After `Read` from ARexx the mouse pointer stayed busy: the pointer was set again unconditionally after the viewer closed, but ARexx
calls skip the busy/unbusy pair. Existing since the original code, also in 4.20.

## Viewer: status bar on OS 3.0  (Program/view.c view_setupdisplay)
On OS 3.0 the status bar showed neither the top line number nor the percentage: GadTools V39 draws nothing in a number gadget that is
right-justified with GTNM_Justification. On GadTools older than V40 the tag is dropped and the numbers are right-aligned by their
format (`%3ld%%`, `%6ld`). Existing since the original code, also in 4.20.

# 4.22

## Quitting hung for ever with screennotify.library installed  (Program/main20.c quit, main.c, doidcmp.c, main11.c)
`quit()` waited in a loop until screennotify.library released us, but the library does not while one of its messages is unanswered, and
nobody read that port any more. Seen as: start a second copy, answer "already resident ... run another copy?" with Cancel -> the second
copy never ends. Now waiting messages are replied before every try (at most 10 seconds), DOpus registers with the library only after
that question, and the "Workbench is closing" message is also replied when the user refuses to close DOpus's screen. Existing since
the original code. Reproduced with 4.21 and a stand-in library (tools/scrgrab/fakesnm.c).

## Waiting for a helper task could spin  (Program/main20.c dotaskmsg)
If another message arrived at the port first, the main program looped without waiting; at a higher priority than the helper task (clock)
that never ended.

## Failed process starts were not noticed  (Program/arbiter.c, launchexternal.c)
The result of CreateNewProcTags() was tested after adding the offset of pr_MsgPort, so it was never NULL: without memory for a new
process DOpus sent a message to a wild address. Now the process pointer is tested.

## Lister: less flicker, drawn once instead of three or four times  (Program/main2.c getdir, buffers.c rereadlister)
Entering a directory drew the list empty, then full, then full again; re-reading one (Rescan, change notification, un-iconify, old
buffer) also drew it from the top before it jumped back to the old position and selection. Now the old contents stay visible while the
directory is read, and the new list is drawn once with position and selection restored. If reading takes longer than 0.3 seconds the
empty list is shown as before. Rows drawn with a 14-row lister: enter 42 -> 14, Rescan 56 -> 14.

## DATA LOSS fixed: Move of a directory onto an existing one, "Skip"  (Program/main18.c recursedir)
If the directory already existed in the destination, answering "Skip" to "already exists" deleted the source file without having copied
it; after "Skip all" every file handled from then on was deleted from the source, whether or not the destination had it. The check
compared with 2 (Skip of the error requester) but this requester returns 4 and 5. The settings "never replace" and "replace older"
took the same way. Now a source file is deleted only after it has really arrived. Old bug: already in 4.17pre19, so also in 4.20/4.21.

## Copy/Move of a directory: "Skip all" left out new files too  (Program/main18.c)
"Skip all" inside a directory skipped all remaining files, also those the destination did not have. Now only existing ones.

## Rename onto an existing directory: Merge  (Program/main22.c, main8.c can_merge_dirs, main18.c)
Renaming a directory to the name of an existing, non-empty one gave an error. Now DOpus offers Merge / Skip / Abort. Merge moves the
contents over; files that exist in both are asked about as in Copy (Replace, Replace all, Rename, Skip, Skip all). The source
directory is removed only if nothing is left in it. Its icon goes along if the other one has none; otherwise both icons stay.
Not offered for links and if one directory is inside the other. Inside one volume Move and Merge now rename the objects instead of
copying them: faster, needs no free space, and date, comment and protection bits stay.

## Themes: Dark neon and Christmas  (Config/theme.c; ConfigOpus, Screen / Palette, at the end of the presets list)
A theme sets the palette, the interface colours and the colours of the buttons (not what they do); the former background colour of a
button becomes its text colour, so groups stay recognizable. Only colours 0-7 are used: works on 8 colour screens, and the viewer's
syntax colouring follows. "Reset" brings back the colours from before; another preset leaves the theme too. The page's Discard
also restores the button colours.
With light text on a dark background the title bars now use the easiest to read of colours 0-2 (Program/main.c setup_draw_info);
other palettes are unchanged.

## More than 16 colours: file names in colours of their own  (Program/keys.c, main9.c get_rule_pens)
[colours] in DirectoryOpus.opts takes #RRGGBB besides the palette numbers 1-15, and groups of file types (@archives, @pictures, @sounds,
@videos, @sources, @texts, @icons) besides patterns. On a screen with free colours (32 or more, graphics card) the colours are exact,
otherwise the closest one is used; a colour that cannot be read on the list's background is replaced by the normal text colour.
Example: extras/FileColours.

## Copy / Move / Merge: "Replace older" and "Replace newer"  (Program/main8.c checkexistreplace)
Two more buttons in the "already exists" question. The choice holds for the rest of the operation: existing files that are older (newer)
than the source are replaced, the others skipped; files with the same date are skipped. New files are always copied.

## Iconified.info: an icon of its own for the iconified program  (Program/main.c)
If there is an Iconified.info next to DirectoryOpus, it is used as the AppIcon instead of DirectoryOpus's own icon. A treasure chest
that opens when selected is in extras/Christmas (drawn by tools/make-chest.py; 4 colours, and real colours for OS 3.5+).

## ConfigOpus: File colours page  (Config/fcolpage.c, main.c, main9.c)
Pages -> File colours edits the [colours] section of DirectoryOpus.opts: new, change pattern or colour, remove, move up, add the ready-made
groups (colours for a dark or a light lister background). New patterns go above the groups, or they would never count. Comments, broken
lines and all other sections of the file are kept; nothing is written if nothing changed.

## Lists: the selected line is readable with every palette  (dopus.library 22.24, Library/listview.c fix_hilite)
The highlight inverts all pen bits; with the dark themes, and on 256 colour screens in general, text and background could end up nearly the
same colour. Such lists swap the two item colours instead; where the old highlight is readable nothing changes.

## extras/Christmas/Snow  (src/Snow/Snow.c)
A small program of its own: snow falls on the screen in front, piles up, and about every 40 seconds a plow clears it away. It works in a window
over a copy of the screen, so nothing below is changed; a click, a key, Ctrl+C or SECONDS ends it.
On a screen with few colours (the 4-colour Workbench) the plow took the background grey and could not be seen; colours that
come out as the background, or as the part next to them, now take the nearest other pen (blue plow, white light).

## Compare: select what is different between the listers  (Program/compare.c; command Compare [0|1])
Selects in both listers the entries the other one does not have, files that are newer than the same file there, and files with the same date
but another size (on both sides). The status line counts them. Then Copy, or Copy in both directions, makes the two sides equal. It uses the
directories as they are in the listers and reads nothing from disk. Differences of less than 2 seconds are ignored (FAT disks and
archives cannot store the time more exactly). Directories on both sides: only if GetSizes was used on both and the sizes differ.

## CompareFiles: the same by contents  (Program/compare.c; command CompareFiles [0|1])
Files with the same size on both sides are read and compared byte by byte, with a progress window and Abort. Equal contents count as equal even
if the dates differ; if they are different the newer file is selected, or both if the dates are the same. Files that cannot be read are
counted in the status line and never reported as equal. The two files are read in turns in pieces of up to 512 KB, so two floppies in one
drive need few disk changes. Not for archives shown as directories.

## Diff: the differences between two text files  (Program/diff.c, Hilite/hilitecore.h; command Diff [file1 file2])
One file selected in each lister, or one and its namesake on the other side, or two in the active lister. Writes a unified diff to T: and
shows it in the viewer (language DIFF in the Hilite core: removed lines bold red, added ones green), which deletes the file when closed.
"Patience" method with an exact table for small ranges; memory grows with the number of lines only. The algorithm was tested on the host
with 3000 random pairs of files: "patch" rebuilt the second file every time. Binary files: only the position of the first difference.

## DiffPatch: the differences saved as a patch file  (Program/diff.c; command DiffPatch [file1 file2 [patchfile]])
The same files as Diff; the unified diff is written to NAME.diff (NAME = the second file, at most 25 characters of it so that it fits on
every file system) in the other lister's directory, which is then read again. An existing file is only replaced after asking (ARexx with a
name: replaced). Identical or binary files: nothing is written, the status line says why.

## CRC: CRC32 of files  (Program/crc.c; command CRC [file ...])
Selected files (or the cursor entry) of the active lister, or ARexx names. One file: "name: CRC32 xxxxxxxx" in the status line; several: a
list in md5sum format ("xxxxxxxx  name", "Checksum CHECK" reads it) in the viewer. Progress window for several files or one over 1 MB, Abort
works. RESULT is text now: the value(s); for this rexx.c got rexx_return_text, used instead of the number when a function fills it. Same
table and polynomial as Split and the Checksum tool (checked against zlib in the test suite).

## 112 bytes lost with every viewer  (Program/arbiter.c)
dos opens NIL: as input and output of every new process; the arbiter asked it not to close them. It does now. (The external modules,
launchexternal.c, still do this: 112 bytes per start of ConfigOpus.)

## Automatic re-reading waits while a path is typed  (Program/doidcmp.c, notify_reread())
With "DOS notify" on, a change by another program re-read the lister at once: the path field lost its cursor, the next letters went to the
list, and the half-typed path was read instead of the directory shown (so the change did not appear). The notification now only marks the
lister; it is read again when no path field is active and all input has been handled. Return, Esc and clicking away work as before.

## File colours page: colours instead of numbers  (Config/fcolpage.c)
Every line shows its colour in a box, and the palette below the list is clicked to give the selected line a colour; "New..." no longer asks
for a number. The boxes are drawn over the list view (draw_boxes(), after everything that may have scrolled it); on ConfigOpus's own
screen with 32 or more colours they use the free pens from 21 on. "Add groups" uses readable colours of the palette on screens with up to
16 colours: the closest ones to its own colours were mostly that of the normal text.

## ReAction edition, step 3b

- Both listers share their columns (order, width, visibility); only the sort order belongs to one lister (Program/columns.c).
- A column heading that is cut off at the lister's right side keeps its right edge line.
- The disk name bar is 6 pixels higher than its font needs (`scrdata_diskname_pad`); on very low screens the extra height is dropped.

## ReAction edition, step 3b

- Both listers share their columns (order, width, visibility); the sort order stays separate.
- A cut column heading keeps its right edge; the disk name bar is higher.

## ReAction edition, step 4

- **All settings pages are ReAction windows**: main window, Buttons, Menus, Drives, Filetypes, Hotkeys, Keys, Operation,
  System, Options, Screen and File colours, with the editors for functions, file classes and hotkeys and the file viewer.
  Files: Config/racfg.c (frame), rapages.c, rabuttons.c, rafunc.c, rascreen.c, keyspage.c, fcolpage.c, ra_cfg.c.
- The classic pages are still in the program: AmigaOS 3.0/3.1, low stack, `SetEnv DOpusNoReAction 1`.
- The pages fit on a screen of 640x256. If there is only just enough room, the window has no size gadget (ra/ra.c ra_open).
- Few nested layouts on purpose: clicks are handled on the small stack of input.device, deep nesting crashed there.

## ReAction edition, step 4b

- German catalogs for all modules (src/catalogs/deutsch, based on the translation by Christoph Gutjahr, 2001; about 190
  new texts, some old ones corrected). `tools/catalogs/ct2catalog.py OUTDIR` builds the .catalog files and checks them.
- Catalogs are read from Catalogs/<language> next to DirectoryOpus, also by dopus.library and by a module that was started
  alone. Only version 4 is accepted: two texts of the 4.16 catalogs have %-formats that do not fit any more.
- German help file from 4.16, four functions added. The icons are those of 4.16, with the tool types of 4.22.

## ReAction edition, step 4c and 4d

- Settings, Buttons and Drives: the buttons have the font that DirectoryOpus uses for them (Screen > Fonts > Buttons), and
  the page is only as wide as the longest name needs. On screens of 320 lines and more the other gadgets have more lines, so the window
  gets narrower. Files: Config/rabuttons.c, racfg.c.
- Function editor with 16 colours was wider than a screen of 640 pixels (Config/rafunc.c).
- Messages have a symbol: information, question, warning (delete, replace, not empty disk) or error (Try again), on all ReAction
  versions. New flags SRF_WARNING and SRF_ERROR. The symbols are drawn by us (tools/symbols/mksymbols.py -> Library/ra_symbols.h).
  AROS shows no symbol: its label.image hangs with an ordinary image.
  The first 4c used requester.class V47 of AmigaOS 3.2 for this: that ended in alert 0100000F (bad FreeMem) and is gone.

## ReAction edition, step 4e

- Messages: lines longer than 38 characters are broken at a blank (Library/ra_lib.c, RASR_LINELEN); not for texts with four or more
  lines of their own, and a long name stays in one piece.
- The column headings are exactly as wide as the frame of the lister below them. New button above each vertical slider: reads that lister
  again (or the device list), without making it the active one. File: Program/columns.c.

## ReAction edition, step 4f

- Version: a ReAction window with two tables (program, system) and the configuration file (Program/radialogs.c, ra_versioninfo()). The date
  of the compilation follows the date format of the configuration. The classic text is still there as fallback.
- Messages: text flush left. ra_textlines() (ra/ra.c) uses one label for all lines; the label.image of AROS shows "\n" as a
  character, so there each line is a label of its own.
- ra_button(): a blank before and after the text. If the window gets wider than the screen, ra_open() takes the blanks away again
  (FlushLayoutDomainCache(), otherwise the layout keeps the old widths). A window higher than the screen is not opened: classic one.
- Settings: titles on the two groups of buttons. The window with the file classes fits on a screen of 640 pixels in German too.
- Check Fit showed "%11qd" instead of the numbers: sprintf() of this compiler does not know %qd. New string STR_CHECKFIT_TEXT, and no
  overflow of the needed bytes above 2 GB (Program/main22.c).
- Fixed (broken since step 4b): DOpus could hang after Icon Info, whose texts were English. The module does not set all fields of its struct
  StringData, and DoReadStringFile() took what was there for an open locale.library (Library/language.c).

## ReAction edition, step 5

- **Text viewer with a ReAction window** (Program/raview.c, view.c): scroller, status line and seven buttons with words. The text is
  still drawn straight into the window (a space.gadget keeps the place free), so it is as fast as before. view_getmsg() gives view.c the
  same messages from both kinds of window. Two numbers in the status line are buttons: go to line, go to percent.
  Go to percent took the number for a line. In the ReAction window go to line counts from 1, as the status line does.
- The viewer waited for one more message before it closed. Normally the release of the key was that message; now it does not wait.
- The viewer's own screen is a public one (Program/arbiter.c, open_subprocess_screen()): window.class of ClassAct and AROS opens windows
  only there. The name is the port name DOPUS_VIEWn. New processes have a stack of 16 KB.
- Disk information (main12.c, ra_diskinfo()), print picture (iffload.c, gfxprint_ra(), gfxdump()) and the choice of columns (columns.c,
  col_window()) are ReAction windows; the classic ones are the fallback. A printer that cannot be opened is reported now.
- ra/ra.c: windows with a fixed place (g->box), without a border, and a hook for messages (g->msghook). Functions called by window.class
  must not use global data: register a4 is not ours there.
- Main window: one blank stays free on both sides of the names on buttons and drives (main21.c buttontext()); the column of the drives gets
  as wide as the longest name needs (main.c). The blanks of step 4f in the ReAction buttons are gone again.
- Symbols of the messages: new drawing with 13 tones that are mixed with the background colour of the window (Library/ra_lib.c
  ra_symbol(), tools/symbols/mksymbols.py). Without similar free pens the edge is hard.
- Not changed on purpose: the file requester has always been that of asl.library; the picture and font displays have no controls.

## ReAction edition, step 6

- **Message symbols are transparent** (Library/ra_lib.c, ra/ra.c ra_picture()): bitmap.image with a mask plane instead of
  label.image with a filled square, so the background pattern of the ReAction preferences is seen around the symbol. The
  colours of its smooth edge are mixed with the background that is really there after the window has opened.
- **Icon Info** (DOpus_Icon/raicon.c): the icon is at the left with its texts below, twice as large if it is small and there
  is room, and without its background colour. The window title of a disk icon is the name of the volume.
- **Grid in the listers** (Program/columns.c grid_...): none, dotted, dashed or thin lines, between the columns and/or the
  rows. ConfigOpus / Operation / "List grid". Config byte `listgrid` (was pad4, always 0; old text files are understood).
- **Headings** (FLAG_HEADING = 65536 in the `which` field of buttons and drives): the button shows its name, but it cannot be
  pressed and does nothing, neither with the right button nor with its key. Set in the editor of the button or drive.
- **A drive button without a path does nothing** (Program/main6.c isvaliddrive()). It used to open the directory of
  DirectoryOpus.
- **ConfigOpus: 9 buttons instead of 11.** Options is a page of System, File colours is a page of File types (ReAction
  windows only). DirectoryOpus.opts is written only if something was changed.
- **The scroll bars of the listers are gadgets of ReAction** (Program/scrollers.c): one scroller.gadget with arrows for each
  slider and its two arrow buttons. The main window stays an ordinary Intuition window, the new position comes with
  IDCMP_IDCMPUPDATE. ConfigOpus / Screen / General "Classic scroll bars in the lists" (bit 64 of generalscreenflags) brings
  the former ones back; they are also used without ReAction and with the classes of AROS.

## ReAction edition, step 7

- **Changes made with the ReAction preferences editor are seen at once** (Program/scrollers.c, doidcmp.c, ra/ra.c
  ra_prefssum()). The classes read the preferences only when a gadget is made. DirectoryOpus asks for a signal when
  ENV:Sys/reaction.prefs is written and also compares a checksum of the preferences (public semaphore "REACTION-PREFS")
  whenever it gets input. After a change the main window makes its gadgets anew. All other windows are made when they open.
- **The arrows next to the path fields are gadgets of ReAction** (button.gadget with an arrow), with the same rule as the
  scroll bars: classic with "Classic scroll bars in the lists", without ReAction and with the classes of AROS.
- **The horizontal scroll bars are as thick as the vertical ones** (scrdata_sliderheight; 10 lines on screens lower than 300
  lines). With the 9 lines they had before, the bevels and arrows of the classes were too low to be recognised.
- **Text of the memory display** (Program/tasks.c memoryformat()): "Available memory - ChipRAM: ..., FastRAM: ... - Total
  memory: ..." or, with "C: and F:", "Available memory - C: ..., F: ... - Total: ...". The shorter forms are used if the line is
  too narrow. The window and the title bar in the iconified state keep the short form.
- The two status lines have 2 pixels, the buttons and drives 1 pixel more room above and below the text (not on screens lower
  than 300 lines).
- **Date format "DD. MMM YY"** ("30. Dez 26"), DATE_GER = 64 in config->dateformat. Dates typed in this form are understood in
  Datestamp and in the selection by date (main10.c germandate(), plaindates()).
- A new date format is used at once for the directories that are already in memory (launchexternal.c redate_lists()).
- **Datestamp set the time to 0:00** when the 12 hour clock was on and the time shown was accepted: StrToDate() knows no
  "4:05:00P" (main10.c plaintime()). This was so in 4.22, too.
- ConfigOpus: new order of the nine buttons; "Funktion" is called "Funktionen" in German.
- About: new lines with the name of this edition. The right mouse button on the small "?" button opens it, too.

## ReAction edition, step 8

- **All arrows of the horizontal scroll bars and of the path fields have the same size** (Program/scrollers.c). The horizontal
  scroller.gadgets have no arrows of their own any more: their size differs between the versions of the class and cannot be
  asked for. There are button.gadgets instead, as next to the path fields; holding one down keeps scrolling (scrollers_hold()).
- The row with the path fields is as high as the row with the scroll bars (scrdata_path_height), the text is in the middle.
  The lines around the text get the colour of the field that is being edited (main8.c path_margins()).
- **Date formats "DD.MM.YY" and "DD.MM.YYYY"**: DATE_GER + DATE_AUS (72) and DATE_GER + DATE_AUS + DATE_USA (76) in
  config->dateformat. So the radio buttons of ConfigOpus can now stand for several bits (racfg.c, main.c).
- Dates can be typed as "30.12.26" or "30.12.2026" with every date format (main10.c plaindates()).

## ReAction edition, step 9

- **Arrows can be hidden**: ConfigOpus, Screen, Arrows has the entry "No arrows" for left/right and for buffer
  back/forward (config->arrowpos[1], [2] = 3). The scroll bar or the path field gets their room (main8.c layoutcenter(),
  main21.c arrow_hidden()).
- **"Hide the lower scroll bars"** (ConfigOpus, Screen, General; LOOK_NOHBARS in config->lookflags, the former padding byte
  pad8): there are no horizontal scroll bars and the lists go down to the path fields. The vertical scroll bars and the four
  small buttons stay where they are (scrdata_vert_height). The cursor keys left and right still scroll sideways.
- **Every font can be used in bold** (check box "Bold" on the page Fonts; config->fontbold, two of the unused bytes at the
  end). src/ra/boldfont.c makes a bold copy of the font in memory and adds it to the system as "NAME-DOpusBold.font". So it
  works for screens, menus and ReAction gadgets, too. It is removed when nobody uses it any more. Colour fonts stay as
  they are.
- **The column headings have a font of their own** (FONT_HEADING). Until another one is chosen they follow the font of the
  listers (LOOK_HEADFONT).
- **The font for the screen was ignored** because the screen was opened with SA_SysFont, which wins over the font in
  NewScreen. The tag is only used for topaz 8 now, which is what the default configuration contains.
- The screen and the window are called "DOpus4", a second copy "DOpus4 (2)". Before, the name of the ARexx port was shown
  there. The port and the public screen are still called DOPUS.1, scripts work as before.
- About: heading "About the program" and the icon of the program (src/ra/iconpic.h, shared with DOpus_Icon).
- The size of struct Config has not changed; old configurations can be loaded, and these settings are off then.

## ReAction edition, step 10

- **Every second row of the listers can have a darker background** (ConfigOpus, Operation, "List grid", "Every second row
  darker"; LISTGRID_STRIPES = 16 in config->listgrid), with or without lines. It belongs to the entry, not to the place on
  the screen, because the rows are moved when a list scrolls (Program/columns.c stripe_row()). The colour is a tenth darker
  than the background of files or directories, or lighter if that is nearly black (main9.c get_stripe_pens()). If the screen
  has no free pen for it, which is usual with 8 or 16 colours, there are dots between the texts of the row instead.

## ReAction edition, step 11 (version 4.30)

- **The version number is 4.30** (Program/about.c, Config/data.c, catalogs), so that this edition cannot be mixed up with
  DOpus4NG, whose versions are called 4.2x. It is still based on DOpus4NG 4.22; About says so, too. The version of
  dopus.library (22.x) and the format of the configuration have not changed.
- **Drive buttons below the file lists** (ConfigOpus, Drives, "Drive buttons below the file lists"; LOOK_DRIVESBELOW = 4 in
  config->lookflags; Program/drivebar.c). There is no column of drives next to the button bank then. All drives that have a
  name are shown side by side below the path field of each lister, over its whole width, and a click opens the drive in the
  lister above. If the names are too long, all buttons of that side show the device of their path ("DH0:"); for the name of
  a volume the device is looked up. If even these do not fit, there are up to three rows (two below 320 lines), and the
  right mouse button or the wheel shows the rest. The page has no such check box in the classic look (without ReAction).

## ReAction edition, step 12 (version 4.30)

- **Drive buttons below the file lists**: drives that are marked as a heading are left out there. The normal buttons were a
  few pixels narrower than the lists when the column of drives was switched off (the rest of the width divided by seven);
  now some columns are one pixel wider, and the bank is exactly as wide as the rows above it (scrdata_gadget_extra,
  gadget_x(), gadget_w() in Program/main21.c).
- **Footer: placement** (ConfigOpus, System, "Footer"; SCRCLOCK_MODERN = 16 in config->scrclktype). "Centered" shows
  everything as one text, now with date and time behind the memory, all parts separated by " - ". "Modern" shows memory and
  CPU at the left end and date and time at the right end. If the text does not fit, shorter forms are used, the last one
  without the total (Program/tasks.c).
- **ConfigOpus: new order of the pages** in "Operation", "System" and "Screen", and of the elements in "Fonts": from the top
  to the bottom of the screen, the footer at the end. The page "Clocks" is called "Footer". The list of the fonts shows all
  13 elements without scrolling.
- **Keyboard shortcuts for all buttons** of the ReAction windows, in every language. If the text of a button has no
  underlined letter, or another button has the same one, the window finds a free letter itself: the first one if possible,
  "Okay", "Cancel", "Use" and "Save" before the others (ra_autokeys() in ra/ra.c). Buttons on a page that is not visible do
  not react. The English texts of the program, DiskCopy, Format, Install and Print got the underlined letters that the
  German ones already had.
- The icon information shows "Yes" and "No" without the underscore of the button text.

## ReAction edition, step 13 (version 4.30)

ConfigOpus: settings without a use are gone, some names are clearer. The format of the configuration file is unchanged; what
a setting that is not shown any more contains is kept.

- **Removed**: "Redraw more than a quarter of a page" (nothing in the program used it); the widths in "List format" (the
  borders of the column headings are dragged with the mouse, the right mouse button on a heading brings back the default);
  the page "Modules" (it loaded the modules at the start and kept them in memory, which only helps with floppy disks). A
  module that is ticked in an older configuration is still loaded: "Default" on the page "System" switches that off,
  `loadexternal` in the text form of the configuration sets it.
- **Not shown in the ReAction windows**, but still in the classic ones: "Draggable requesters", and the font and the colours
  of the requesters.
- **Only shown with "Classic scroll bars in the lists"**: "New-look sliders", place and size of the arrows of the scroll
  bars. With the scroll bars of ReAction the page "Arrows" shows what they use: width of the vertical and height of the
  horizontal bars, "No arrows", and the row with the path field (Config/rascreen.c, own_bars()).
- **Renamed**: "Options" is "Keyboard", "Icons" in "System" is "Default icons" (only in the ReAction window, the classic
  button is too narrow). The German text for the free space of the drives on the page "Directories" no longer says "memory".
- Classic windows: "Show pattern" is a page of its own in both layouts; no overlapping texts on the page "Directories".

## ReAction edition, step 14 (version 4.30)

- **Separators between the thousands**: "1,234,567", with the German catalog "1.234.567" and "11,8M" instead of "11.8M".
  File sizes, free space, the line with the selected files, "Check Fit", footer and iconified window, disk information,
  the question before a file is replaced, icon information, the line numbers of the ReAction text viewer, progress
  ("1,204 of 5,310 items"), results of a search or comparison, format and disk copy, and the printed directory.
- The two characters are one text of each catalog: STR_NUMBER_CHARS, ",." in the program itself. num_printf() in
  ra/numbers.c works like lsprintf() and puts them into every decimal number.
- The column "Size" is a little wider. A width that was set with the mouse stays; if an exact number does not fit, the short
  form ("1.2M") is shown, as before.
- ARexx, scripts and external programs get plain digits. Without separators are also input fields, the size of pictures and
  screens, and the line numbers of the classic text viewer (GadTools formats them).
- The free space in bytes of large drives no longer hides the name of the disk when it has more than eleven digits.

## ReAction edition, step 15 (version 4.31)

Two changes of DOpus4NG 4.23 (spiidy), merged into this edition. Its up to six listers are not taken over.

- **Move could lose a file** (Program/main5.c copyfile()): the result of Close() was ignored. Close() writes what the file
  system still holds and can fail (disk full, network, removed medium). The copy counted as good and Move deleted the original.
  Now the incomplete copy is deleted and the error is reported; the original stays. The same for empty files.
- **Progress of the whole job in bytes** (main5.c copyjob_start() and copyjob_show(), main22.c, main18.c, tasks.c,
  raprogress.c): a bar with "440 / 1,172 KB" or "4.3 / 22.8 MB". In the ReAction window, too, with the separators of the catalog.
  It appears when two or more entries are copied or moved to another volume and all sizes are known: drawers need GetSizes or the
  option "Check destination's free space before starting". Different from 4.23 it does not need the option "Current file
  progress indicator".
- The bar of the present file also moves while a large file is read ahead. Skipped files inside drawers are counted in
  "3 of 12 items", and that bar is full at the end.
