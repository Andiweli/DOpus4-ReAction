Directory Opus 4.31  -  the classic DOpus 4 for AmigaOS 3.x with ReAction                (build .@BUILD@, @DATE@)
For AmigaOS 3.0+, 68020+.  Free software, GNU GPL (see GPL-README.txt).

THIS IS THE UNOFFICIAL REACTION EDITION, a modified version based on DOpus4NG 4.22: dialogs and settings are ReAction windows
(AmigaOS 3.5+, also 3.2; classic windows on 3.0 and 3.1), the listers have column headings. Changes: CHANGES.md, at the end.
Source: https://github.com/Andiweli/DOpus4-ReAction   (German notes: LIESMICH.txt)

This is the GPL-released Directory Opus 4, originally written by Jonathan Potter (GPSoftware) and continued by
Jacek Rzeuski (4.13 - 4.17), cross-compiled with m68k-amigaos-gcc, fixed and extended.
4.2x continues the 68k/OS3 line (4.18 is the separate AmigaOS 4 line).
"Directory Opus" is a GPSoftware trademark; this is an unofficial derived version.

INSTALL  (try it in a separate drawer first; existing configurations keep working - keep a copy of your DirectoryOpus.CFG):
    <drawer>/DirectoryOpus
    <drawer>/Libs/dopus.library      (the program looks in its own Libs drawer first, then LIBS:;
                                      it needs THIS dopus.library, 22.23 or newer - older ones are refused)
    <drawer>/Modules/*   <drawer>/S/DirectoryOpus.HLP   <drawer>/Docs/DirectoryOpus.guide
    C/DOpusRT, C/Split, C/Combine, C/Checksum  ->  C: (or anywhere in the path)
    (Combine puts Split's pieces together again; it is NOT the AmigaOS C:Join, which stays untouched)
Start it from a Shell as usual (it detaches), or from its icon.
Updating from 4.20, 4.21 or 4.22: replace DirectoryOpus, Libs/dopus.library, Modules/* and the C tools; your configuration stays.

NEW IN 4.31  (details in CHANGES.md, "ReAction edition", step 15; both taken over from DOpus4NG 4.23)
  - DATA LOSS FIXED: Move deleted the original although the copy could not be finished when it was closed (disk full, network
    or removed medium). Now the incomplete copy is deleted, the original stays and the error is shown
  - copying and moving: a bar for the whole job in KB or MB. Drawers need known sizes: GetSizes, or the option "Check
    destination's free space before starting" of Copy

NEW IN 4.30  (details in CHANGES.md, "ReAction edition", steps 1 to 14)
  - dialogs, messages and all settings are ReAction windows; ReAction scroll bars in the main window
  - column headings and a grid in the listers, headings between the buttons, bold fonts, additional date formats
  - ConfigOpus, Drives, "Drive buttons below the file lists": the drives side by side below each lister, a click opens the
    drive in the lister above. Too long names are replaced by the device (DH0:). Right mouse button or wheel: more drives
  - footer (memory, CPU, date, time) centered or "Modern" with date and time at the right: ConfigOpus, System, "Footer"
  - every button of the ReAction windows has an underlined letter as its shortcut
  - ConfigOpus: settings that do nothing (or nothing with ReAction) are gone, "Options" is called "Keyboard"
  - separators between the thousands in sizes and other numbers: 1,234,567 (German catalog: 1.234.567)
  - the number 4.30 sets this edition apart from DOpus4NG (4.2x). Your configuration stays.

NEW IN 4.22, DOpus4NG  (details in CHANGES.md, section 4.22)
  IMPORTANT FIX - DATA LOSS: when a directory was MOVED onto an existing one, "Skip" and "Skip all" deleted the skipped files
  from the source although they had not been copied. 4.20 and 4.21 do this, and 4.17 before them: please update, and until
  then do not use Skip in such a Move.
  Other fixes:
  - quitting hung for ever when screennotify.library was installed (for example after starting a second copy and cancelling it)
  - "Skip all" inside a directory also left out files the destination did not have
  - no more wild memory access when there is no memory for a new process; a wait that could use all processor time
  File operations:
  - new command Compare: selects in both listers what the other one does not have or has in an older version; Copy then brings
    it up to date. Give it a button or a key, for example run "*Compare" = f9 in the [keys] section of DirectoryOpus.opts
  - new command CompareFiles: the same, but reads the files: equal contents count as equal whatever the dates say
  - new command Diff: shows the differences between two text files in the viewer, removed and added lines in colour. Select one file
    in each lister (or just one, if both have the same name)
  - new command DiffPatch: the same, saved as NAME.diff in the other lister, for the "patch" program
  - new command CRC: the CRC32 checksum of the selected files, in the status line (one file) or as a list in the viewer
  - every opened viewer lost 112 bytes of memory (a bug of all versions since the original): fixed
  - typing in a path field is no longer interrupted when another program changes the directory; the lister is read again when you
    have finished (before, it tried to read the half-typed path)
  - "already exists" question: Replace older / Replace newer, for the rest of the operation
  - Rename onto an existing directory offers Merge
  - Move inside one volume renames: fast, needs no free space, and date, comment and protection bits stay
  - listers are drawn once instead of three or four times when a directory is read (less flicker)
  Colours:
  - themes "Dark neon" and "Christmas": ConfigOpus -> Screen -> Palette, at the end of the presets list ("Reset" goes back)
  - file names in colours of their own (#RRGGBB, more than 16 colours on graphics cards and screens with 32 or more) and
    ready-made groups (@archives, @pictures, @sounds ...): ConfigOpus -> Pages -> File colours, or extras/FileColours
  - title bars and selected lines in lists can be read with dark palettes
  - an icon of its own for the iconified program (Iconified.info); a treasure chest is in extras/Christmas
  - extras/Christmas/Snow: snow on the screen, and a plow that clears it away

WHAT 4.21 BROUGHT
  - fixed: crash at quit with popupmenu.library, Workbench start without icon or with a small stack, black ConfigOpus screen on
    graphics cards, Options/Keys pages using the wrong DirectoryOpus.opts
  - keyboard cursor frame only once the keyboard is used (cursor.show), lister pop-up menu with sub-menus
  - keys can run functions (see KEYS.txt), one list of all keys on the ConfigOpus Keys page
  - missing programs of file types / buttons are reported; xadmaster.library is loaded when needed
  - docs: Docs/AREXX.md (scripting guide with examples), Docs/MODULES.md (what the modules do)

WHAT 4.20 BROUGHT compared to 4.17 (details CHANGES.md, keys KEYS.txt, button/filetype examples RECIPES.md):
  - keyboard cursor line in the listers (arrows, Enter, Space, Backspace, numeric keypad), find-as-you-type, range select
  - safer file operations: rename never deletes a non-empty directory, copy checks read errors, bigger copy buffer,
    files of 2 GB and more copied correctly (4.17 wrote them as EMPTY files), sizes above 4 GB shown
  - lister: long names shown as "Begin...end", UTF-8 names option, colour by file name pattern ([colours] in DirectoryOpus.opts)
  - ConfigOpus: optional menu layout, Options and Keys pages, whole configuration as editable text (Configure -> Save/Open text)
  - viewer: colours for source files, scripts, Markdown  (switch: viewer.highlight = no)
  - double-click on a picture without its own filetype shows it through datatypes
  - CLI tools Split / Combine / Checksum (see RECIPES.md; "Split HELP" etc. describes all options)
  - extras/UTF8: optional real Unicode text (unicodefont + 8x8 Unscii font, Unscii by Viznut, public domain)
  - extras/Tools: Hilite (syntax colouring), CfgTxt (configuration <-> text converter)

TESTED in WinUAE (68020) on AmigaOS 3.0, 3.1, 3.1.4, 3.2, 3.5 and 3.9, with and without popupmenu.library: start from Shell and
Workbench, ARexx, copy (checksums compared), viewer, ConfigOpus, pop-up menu, move / merge / skip, quit (memory returned); also on an emulated graphics
card with 68020 and 68040.  The new features of 4.22 have not been tried on real machines yet.  Keep a copy of your configuration.
The binaries are not stripped (the m68k strip tool cannot handle these baserel files); this is harmless.
If something crashes: report the build id (Version requester / About), your OS version and what you did.
