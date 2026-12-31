# The Directory Opus 4 modules

Some functions are not in the `DirectoryOpus` program itself but in separate programs, the **modules**, in the
`Modules` drawer. DOpus starts them when they are needed. With `loadexternal` in the text form of the configuration they
are loaded at the start and stay in memory, which only helps on a system with floppy disks: the sum of 1 (`DOpus_Disk`),
2 (`DOpus_Print`), 4 (`DOpus_Icon`) and 65536 (`ConfigOpus`), 0 = none.

| Module | Started by | What it does |
|---|---|---|
| `ConfigOpus` | Configure (menu, button, ARexx `Configure`) | the configuration editor |
| `DOpus_Disk` | Format, Diskcopy, Install (and the `...BG` background versions) | disk operations |
| `DOpus_Print` | Print, PrintDir, Print in the text viewer | printing files and directory listings |
| `DOpus_Icon` | IconInfo | showing and editing an icon's information |

If a module is missing, its functions say "Unable to load module" in the status line; everything else keeps
working.

## Where DOpus looks for them

In this order (the first one found is used):

1. `PROGDIR:Modules/` - the `Modules` drawer next to the DirectoryOpus program
2. `C:`
3. `DOpus:Modules/` - if a `DOpus:` assign exists

The same scheme is used for other files: `PROGDIR:Libs/`, `LIBS:`, `DOpus:Libs/` for libraries,
`PROGDIR:S/`, `S:`, `DOpus:S/` for the help file, and so on (`FindSystemFile()` in `Library/dopus_stuff.c`).
`dopus.library` itself is looked for in `PROGDIR:Libs/` first, and an older version than the program needs is
refused, so an old copy in `LIBS:` cannot get in the way.

## How DOpus talks to a module

A module is an ordinary executable. DOpus starts it **as if from Workbench**: it loads it (`LoadSeg()`, or finds
it resident), starts it as a new process and sends it a `WBStartup` message whose argument list carries the
parameters. When the module ends, the message comes back, and that is how DOpus knows it has finished.

The arguments (the `wa_Name` strings of the argument list):

| Module | Arguments |
|---|---|
| `DOpus_Disk` | 1: `f` format, `d` diskcopy, `i` install; 2: `&` + the name of a private message port; then the ARexx arguments (drive, name, options) |
| `DOpus_Print` | 1: `&` + port name; 2: `!` + address of the file list, or `@` + lister number for PrintDir; then ARexx arguments |
| `DOpus_Icon` | 1: `&` + DOpus's ARexx port name; 2: the file |
| `ConfigOpus` | 1: the run number `<n>` of this DOpus (1 for DOPUS.1). ConfigOpus opens the port `dopus4_config_port<n>`; DOpus finds it and the two hand the whole configuration over and back with `dopusconfigmsg`s (`CONFIG_GET_CONFIG`, `CONFIG_HERES_CONFIG`, `CONFIG_ALL_DONE`; see `include/dopus/dopusmessage.h`) |

While it runs, a module asks DOpus for things with private `DOpusMessage`s sent to the port it was given:

| Message | Meaning |
|---|---|
| `DOPUSMSG_GETVIS` | "how should I look": screen, font and pens (`struct VisInfo`), so the module opens on the DOpus screen in its colours |
| `DOPUSMSG_GETNEXTFILE` / `DOPUSMSG_UNSELECTFILE` | DOpus_Print walks the selected files one by one and deselects each when done |
| `DOPUSMSG_GETPRINTDIR` | DOpus_Print gets the lister contents for PrintDir |
| `DOPUSMSG_UPDATEDRIVE` | DOpus_Disk reports a disk that changed, so DOpus re-reads a lister showing it |

## Writing or replacing a module

A replacement module has to accept the same `WBStartup` arguments and answer to the same messages; the
structures are in `include/dopus/dopusmessage.h` and the starting code is in `Program/launchexternal.c`. For
most extensions a module is not needed: a button, a menu entry, a file type action, a key (`run` line in
DirectoryOpus.opts) or an ARexx script can run any AmigaDOS program or script with the selected files
(`{f}`, `{F}`, `{d}` ... see RECIPES.md and AREXX.md).
