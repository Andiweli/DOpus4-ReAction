# Amiga programming primer - read this before the source code

This is a beginner's guide to the ideas the Directory Opus 4 sources rely on. The comments in the
code say things like "see AMIGA-PRIMER: message ports" - this is where those topics are explained.
You need to know some C; you do not need to know anything about the Amiga.

Contents

1. The machine in one page
2. Libraries: how a program calls the operating system
3. Exec: tasks, signals and message ports
4. Memory: Chip RAM, Fast RAM and "remember" lists
5. DOS: files, locks, BPTRs and FileInfoBlocks
6. Intuition: screens, windows, gadgets, menus
7. The event loop (IDCMP)
8. Graphics: RastPorts, pens, fonts and blitting
9. Processes and the DOpus "tasks"
10. ARexx, the scripting port
11. Commodities, AppWindows, Workbench icons
12. Compiler specifics in this code (registers, `__saveds`, `__chip`, K&R C)
13. Map of the code base

---

## 1. The machine in one page

* **CPU**: Motorola 68000 family (this build needs a 68020 or better). 32-bit registers `d0-d7`
  (data) and `a0-a7` (addresses, `a7` = stack pointer). Big-endian: the most significant byte
  of a number is stored first.
* **Custom chips** (Agnus/Alice, Denise/Lisa, Paula) do graphics, sound and disk DMA. They can only
  see **Chip RAM** (the first 512 KB - 2 MB). Everything a chip must read - bitmaps, sprites,
  images for gadgets, sound samples - has to live there. See section 4.
* **AmigaOS** is a small, pre-emptive multitasking OS with *no memory protection*: every program
  can read and write every byte. A bad pointer does not end "your" program, it can crash the whole
  machine (the famous **Guru Meditation** / "Software Failure" with a number like `#8000000A`
  - the number is the 68k exception: `...0003` address error, `...0004` illegal instruction,
  `...000A`/`...000B` line-A/line-F = jumped into garbage).
* There is no "kernel call" instruction. The OS is a set of **libraries**: tables of function
  pointers in memory that every program calls directly.

## 2. Libraries: how a program calls the operating system

Everything starts at address 4, which holds a pointer to `exec.library` (`SysBase`). From there:

```c
struct Library *DOSBase = OpenLibrary("dos.library", 37);   /* 37 = minimum version (OS 2.04) */
if (!DOSBase) { /* not available: fail gracefully */ }
...
CloseLibrary(DOSBase);                                     /* every Open needs a Close */
```

A library base points to a block of memory; *below* it is a jump table. `Open()` in dos.library
is "jump to base - 30": each function has a fixed negative offset (the **LVO**, Library Vector
Offset). The C header (`proto/dos.h`) hides this: it turns `Open(name, mode)` into "load `name`
into `d1`, `mode` into `d2`, `DOSBase` into `a6`, jump to `a6-30`". Arguments travel in
**registers**, not on the stack.

Consequences you see in this code:

* Global variables named `XxxBase` (`IntuitionBase`, `GfxBase`, `DOSBase`, `DOpusBase`...) must be
  open before any function of that library is used. `main.c` opens them at start-up and
  `quit()` closes them.
* Version numbers matter: 36 = OS 2.0, 37 = 2.04, 39 = 3.0, 40 = 3.1, 44+ = 3.5/3.9/3.2.
  Code often checks `SysBase->LibNode.lib_Version` to choose between old and new calls.
* **Optional libraries** (xadmaster for archives, ahi for sound, popupmenu, multiuser...) are
  opened if present; the program must keep working when their base is `NULL`.
* `dopus.library` (src/Library) is DOpus's own library: shared helpers for gadgets, requesters,
  string functions and the config file, used by the main program and by ConfigOpus and the
  modules. Its functions are declared with register arguments (section 12).
* A program can even *replace* a library function at run time with `SetFunction()` - the UTF-8
  spike (`spike/unicodefont`) does this to graphics.library's `Text()`.

## 3. Exec: tasks, signals and message ports

`exec.library` is the kernel: it schedules tasks, allocates memory and passes messages.

* **Task / Process**: a running thread. A *Process* is a Task that may use DOS (files). Each has
  a priority; the highest ready task runs.
* **Signals**: each task owns 32 signal bits. `Wait(mask)` puts the task to sleep until one of the
  bits in `mask` is set by someone calling `Signal(task, bits)`. *Nothing on the Amiga polls*:
  a well-behaved program sleeps in `Wait()` until the OS wakes it.
* **Message ports** (`struct MsgPort`): a queue plus a signal bit. Someone `PutMsg()`s a message
  to the port, which sets the signal; the owner wakes up, `GetMsg()`s the messages one by one and
  answers each with `ReplyMsg()` (the sender is usually waiting for the reply, and the message
  memory belongs to the sender - you must not use it after replying).
* Windows, ARexx, timers, devices, AppIcons, Workbench start-up and DOpus's own helper processes
  all talk through message ports. A typical loop:

```c
ULONG sigs = Wait(winsig | rexxsig | SIGBREAKF_CTRL_C);
if (sigs & winsig)  while ((msg = GetMsg(window->UserPort))) { handle(msg); ReplyMsg(msg); }
if (sigs & rexxsig) ...
```

* **Forbid()/Permit()** stop/restart task switching (used around reading shared system lists).
  **Disable()/Enable()** also stop interrupts - only for a few instructions.
* **Semaphores** (`ObtainSemaphore`) protect data shared between tasks.
* **Devices** (`timer.device`, `console.device`, `input.device`, `trackdisk.device`) are libraries
  with an I/O-request interface: `OpenDevice()`, then `DoIO()` (wait) or `SendIO()` (asynchronous,
  reply arrives at a port).

## 4. Memory: Chip RAM, Fast RAM and "remember" lists

```c
APTR p = AllocMem(size, MEMF_CLEAR);            /* any RAM, zero-filled */
APTR img = AllocMem(size, MEMF_CHIP);           /* Chip RAM: for bitmaps, images, sound */
FreeMem(p, size);                                /* you must give the size back */
```

* No memory protection and no automatic clean-up in old OS versions: whatever a program
  allocates and forgets is lost until reboot. DOpus therefore uses **remember lists**: a chain that
  records every allocation (`LAllocRemember(&key, size, flags)`), freed in one go with
  `LFreeRemember(&key)`. Each window/page/requester has its own key.
* **Memory pools** (`CreatePool`/`AllocPooled`) are the OS 3 version of the same idea - see
  `pools.h`.
* `MEMF_CHIP` data that is *static* (images compiled into the program) must be placed in a Chip RAM
  hunk. With SAS/C that was `__chip`; in this gcc build the asm files use a `.datachip` section and
  `support/chipmark.c` makes the linker flag the hunk (BUILD-NOTES explains the bug this fixed: the
  gadget images were in Fast RAM and the chips drew garbage).
* AvailMem(MEMF_LARGEST) tells how big a single block can be; the copy code uses it to choose its
  buffer size.

## 5. DOS: files, locks, BPTRs and FileInfoBlocks

* `Open(name, MODE_OLDFILE / MODE_NEWFILE / MODE_READWRITE)` returns a **file handle** (`BPTR`),
  `Read`, `Write`, `Seek`, `Close` work as you expect. `IoErr()` returns the error number of the
  last failed call (e.g. 205 = object not found, 221 = disk full, 222 = protected from deletion).
* **Locks**: `Lock(name, SHARED_LOCK)` gives a handle to a file or directory without opening it.
  You use locks to examine objects, to change the current directory (`CurrentDir`), to get a full
  path (`NameFromLock`). Every `Lock` needs an `UnLock`; a forgotten lock keeps a disk "in use".
* **BPTR / BSTR**: DOS was written in BCPL. A BPTR is a pointer divided by 4 (`BADDR(b)` converts
  back), a BSTR is a length byte followed by the characters. Old structures such as
  `struct DosList` still use them.
* **Examine / ExNext / ExAll**: reading a directory. `Examine(lock, fib)` fills a
  `struct FileInfoBlock` (name max 107 chars, comment max 79, size, protection bits, date);
  `ExNext` steps to the next entry; `ExAll` (OS 2+) returns many entries per call (faster).
  `fib_Size` is a *signed 32-bit* number: files of 2 GB and more need the 64-bit packets
  (`ACTION_EXAMINE_OBJECT64`, see `bigsize.c`).
* **Protection bits** `hsparwed`: the lower four (`rwed`) are *inverted* (bit set = NOT allowed).
* **Paths**: `Volume:dir/file`. `:` is the root of the current volume, `/` alone means parent.
  `PathPart`, `FilePart`, `AddPart` handle them.
* **Packets**: under the DOS calls, file systems are processes that receive `DosPacket`
  messages (`ACTION_READ`, `ACTION_EXAMINE_OBJECT`...). `DoPkt()` sends one directly.
* **Notification**: `StartNotify()` asks the file system to send a message when a directory
  changes - DOpus uses it to refresh listers.

## 6. Intuition: screens, windows, gadgets, menus

* **Screen**: a full display with its own resolution and palette. DOpus can open its own screen or
  use a public screen such as Workbench (`LockPubScreen`).
* **Window**: `OpenWindow`/`OpenWindowTags` on a screen. It has a `RastPort` to draw into
  (section 8) and a `UserPort` that receives input events (section 7).
* **Gadgets**: buttons, string fields, sliders. In this old code they are plain `struct Gadget`
  records (not GadTools or BOOPSI) - the fields are, in order:

```
NextGadget, LeftEdge, TopEdge, Width, Height, Flags, Activation, GadgetType,
GadgetRender, SelectRender, GadgetText, MutualExclude, SpecialInfo, GadgetID, UserData
```

  `Flags` says how it is highlighted (`GFLG_GADGHCOMP` = invert, `GFLG_GADGHIMAGE` = alternate
  image), `Activation` when it reports (`GACT_RELVERIFY` = on release inside), `GadgetType` the
  kind (`GTYP_BOOLGADGET`, `GTYP_STRGADGET`, `GTYP_PROPGADGET`). DOpus reuses the unused
  `MutualExclude` field to tell its own drawing code what decoration to draw (`GAD_CYCLE`,
  `GAD_CHECK`, `GAD_RADIO`, `GAD_GLASS`, 0 = plain 3D button, `GAD_NONE` = nothing).
  `AddGList` attaches gadgets to a window, `RefreshGList` draws them, `RemoveGList` detaches them.
* **Borders and Images**: `struct Border` = a polyline (the 3D bevel of a button is two of them,
  light top-left and dark bottom-right); `struct Image` = a small bitmap (must be in Chip RAM).
* **Menus**: `struct Menu`/`struct MenuItem` chains, attached with `SetMenuStrip`.
* **Requesters**: `EasyRequest` (system), or DOpus's own (`dopus.library: DoSimpleRequest`).

## 7. The event loop (IDCMP)

IDCMP = *Intuition Direct Communication Message Port*. When you open a window you say which events
you want (`IDCMP_GADGETUP | IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MENUPICK | ...`). Intuition
then sends an `IntuiMessage` to `window->UserPort` for each event:

```c
struct IntuiMessage *im;
while ((im = (struct IntuiMessage *)GetMsg(win->UserPort))) {
    ULONG class = im->Class;     /* which event */
    UWORD code  = im->Code;      /* key code / menu number / button */
    UWORD qual  = im->Qualifier; /* Shift, Alt, Ctrl, Amiga... */
    APTR  addr  = im->IAddress;  /* e.g. the gadget that was clicked */
    ReplyMsg((struct Message *)im);     /* reply quickly, then work with the copies */
    switch (class) { ... }
}
```

In DOpus the main loop is `doidcmp()` (Program/doidcmp.c), ConfigOpus has one loop per page. The
"copy the fields, reply, then act" pattern appears everywhere: holding a message too long blocks
Intuition's input handling. `RAWKEY` codes are keyboard positions (0x4C = cursor up), not
characters; `MapRawKey`/`RawKeyConvert` turn them into text using the user's keymap.

## 8. Graphics: RastPorts, pens, fonts and blitting

* A **RastPort** is a drawing context: current pens, draw mode, font, position. All drawing
  functions take one: `SetAPen(rp, pen); Move(rp, x, y); Draw(rp, x2, y2); RectFill(...)`;
  `Text(rp, str, len)` draws at the current position (y = the font **baseline**, not the top).
* **Pens** are palette indices, not colours. The screen's palette maps pen -> RGB. On a shared
  screen you must ask for pens (`ObtainBestPen`); DOpus keeps a `screen_pens[]` table that maps
  its logical colours to real pens.
* **Draw modes**: `JAM1` (only foreground pixels), `JAM2` (foreground + background box - the
  background pen fills behind the letters), `COMPLEMENT` (XOR - draw twice to undo),
  `INVERSVID`.
* **Fonts**: `OpenFont`/`OpenDiskFont` return a `TextFont`; `SetFont(rp, f)`. `TextLength` gives
  the width in pixels, `TextFit` how many characters fit in a width. Classic Amiga fonts are 8-bit
  (Latin-1), one byte per character.
* **Blitter**: `ScrollRaster`, `ClipBlit`, `BltBitMapRastPort` copy rectangles quickly. The lister
  scrolls by blitting the existing lines and drawing only the new one.
* **Layers** clip drawing to the visible part of each window.

## 9. Processes and the DOpus "tasks"

DOpus starts helper processes (`CreateNewProc`) for jobs that must not block the main window:
the clock/memory bar, the hotkey handler, the progress indicator, ARexx... They talk to the
main program with messages (`dopustask` / `arbiter` code in Program/tasks.c, arbiter.c). A
process started this way gets its own stack size; too small a stack = random crashes (`main.c`
checks the stack on start-up).

*Detaching*: started from a Shell, DOpus starts a copy of itself as a new process and lets the
Shell continue (`support/mydetach.c` in our build).

## 10. ARexx, the scripting port

ARexx is the Amiga's system-wide scripting language. A program opens a **public message port**
with a name (DOpus: `DOPUS.1`), and scripts send it commands as messages (`RexxMsg`), with
arguments in `rm_Args[]`. The program executes the command, sets a result code, and replies.
`rexx.c` and `main15.c` (`internal_function`) handle this in DOpus: most button functions can be
called from ARexx with the same name.

## 11. Commodities, AppWindows, Workbench icons

* **Commodities** (`commodities.library`) let a program react to global hotkeys and be
  shown/hidden from the Exchange tool.
* **AppWindow / AppIcon** (`workbench.library`): Workbench sends a message when the user drops
  icons onto a window/icon. DOpus uses this for drag-and-drop from Workbench and for iconifying.
* **Icons** (`.info` files, `icon.library`): `GetDiskObject`, `PutDiskObject`; tool types are
  `KEY=value` lines stored in the icon.

## 12. Compiler specifics in this code

The sources were written for **SAS/C** in the 1990s and are compiled here with **gcc**
(m68k-amigaos-gcc). Things that look odd:

* **K&R function definitions** (pre-ANSI C):

```c
int readsetup(file)      /* parameter names only */
char *file;              /* their types follow, before the brace */
{
```

  The build uses `-std=gnu89` so this still compiles. Unlike ANSI prototypes, K&R calls do not
  check argument types - be careful when changing a parameter.
* **Register arguments**: `int f(register int x __asm("d0"))` - the parameter arrives in CPU
  register `d0`. Library functions (dopus.library) are called this way (section 2).
* **`__saveds`**: "set up the a4 register on entry". Programs compiled in the *small data*
  model reach global variables relative to register `a4`; a function that can be called from
  another task or from the OS (a hook, a library function, an interrupt) must load its own `a4`
  first.
* **`__chip`**: put this variable in Chip RAM (section 4).
* **`__aligned`**: align to 4 bytes (needed for `FileInfoBlock` and other DOS structures, which
  must be on a longword boundary).
* **`lsprintf`**: sprintf through exec's `RawDoFmt`. Note `%ld` for 32-bit values: in RawDoFmt
  `%d` means a 16-bit `WORD`.
* **Tags**: newer OS calls take a list of `{tag, value}` pairs ended by `TAG_DONE`, so new options
  can be added without changing the function.
* **Assembly** (`*.asm`, `*.a`): hot loops and data written in 68k assembler (vasm here).
  `assembly.asm` is legacy; at least one routine in it wrote into its own code and hung on
  emulators, so the C versions are preferred (`ansicount.c`).

## 13. Map of the code base

| Directory | What it is |
|---|---|
| `src/Program` | DirectoryOpus itself: listers, buttons, file functions, viewer, ARexx. Start at `main.c` (`main()`), then `doidcmp.c` (event loop). `ARCHITECTURE.md` lists the important functions. |
| `src/Library` | `dopus.library`: gadgets, list views, requesters, config file I/O, string helpers shared by all programs. |
| `src/Config` | ConfigOpus: the configuration editor (one `doXXXconfig()` loop per page). |
| `src/DOpus_Disk`, `DOpus_Icon`, `DOpus_Print` | Modules started by the main program for disk format/copy, icon info and printing. |
| `src/DOpusRT` | Small helper used by buttons to run programs and wait for a key. |
| `src/CfgTxt`, `src/Hilite`, `src/Split`, `src/Combine`, `src/Checksum` | Newer command-line tools (text config, syntax colouring, split/join files, checksums). They are plain ANSI C and a good place to start reading. |
| `src/include/dopus` | Shared headers: `config.h` (the configuration structure saved to disk), `dopusbase.h` (library interface). |
| `support/`, `shim/`, `sdk/` | Glue for building the 1990s source with a modern gcc (see BUILD-NOTES.md). |

Good first reads, in order: `src/Split/split.c` (a complete small Amiga CLI program),
`src/Program/cursor.c` (a self-contained feature inside the big program), `src/Program/main.c`
(start-up), `src/Program/doidcmp.c` (event loop), `src/Library/borders.c` (simple Intuition
drawing).
