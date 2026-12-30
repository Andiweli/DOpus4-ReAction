# Scripting Directory Opus 4 with ARexx

The full command reference is in the manual: `Docs/DirectoryOpus.guide`, node **Tech Guide / Commands**
(every internal command, its arguments and its result). This page covers how to use the commands from a script,
what changed in 4.2x, and the traps that are easy to fall into.

## The basics

- Every running Directory Opus has its own ARexx port: `DOPUS.1`, a second copy `DOPUS.2` and so on. The
  name is in the title bar and in the Version requester ("Port/screen name").
- Scripts are started with `rx script.rexx` (`rx` lives in `SYS:Rexxc`; `RexxMast` must be running).
- **The first line of an ARexx script must be a comment** (`/* ... */`). Without it `rx` says
  "Program not found", even though the file is there.
- Put `options results` at the top to get the values that commands return. They come back in `RESULT`; `rc` is
  0 on success (GetString sets `rc` = 1 when the user cancels).
- Commands are the internal command names without the `*`: `'Copy'`, `'ScanDir Work:'`, `'Quit'`.
  Arguments are separated by spaces; put a name with spaces in double quotes inside the single-quoted command:
  `'SelectFile "My File.txt" 1 1'`.

```rexx
/* Show how many entries the active lister has */
options results
address 'DOPUS.1'
'GetAll'                       /* all names, separated by spaces */
n = words(RESULT)
'TopText' n 'entries in this lister'
```

## Commands that are most useful in scripts

| Command | Arguments | Result / effect |
|---|---|---|
| `ScanDir path [win]` | path, lister 0/1 (default: active) | reads the directory into the lister |
| `GetAll [sep] [win]`, `GetFiles`, `GetDirs` | separator (default space, max 7 characters), lister | the names in the lister |
| `GetSelectedAll [sep] [win]`, `GetSelectedFiles`, `GetSelectedDirs` | as above | only the selected names |
| `GetEntry n [win]` | 1-based position | the name of that entry |
| `SelectFile name [state] [redraw]` | state 1 = select, 0 = deselect, -1 = toggle (default) | old state, -1 if not found |
| `GetFiletype file [1]` | `1` = return the type's ID instead of its name | the file type DOpus recognises, "" if none |
| `TopText text` | | shows the text in the status line |
| `Request text` | | 1 = Okay, 0 = Cancel |
| `GetString [text] [default]` | | the text typed (`rc` = 1 on Cancel) |
| `Busy on` / `Busy off` | | pointer busy, input blocked while a script works |
| `OtherWindow` | | makes the other lister active; result: its number |
| `CheckAbort` | | 1 if the user pressed the abort combination since the last call |
| `LoadConfig file` | `Work:My.CFG` or `Work:My` | loads another configuration |
| `Configure`, `Version`, `Quit` | | as the menu items (Quit asks first if set so in the configuration) |

**SelectFile does not redraw by itself.** Without the third argument the lister still shows the old
selection although DOpus already counts the file as (de)selected. Select many files with `0` and send the last
one with `1`, or use `1` every time:

```rexx
/* Select every .lha archive in the active lister */
options results
address 'DOPUS.1'
'GetFiles "|"'
names = RESULT
do while names ~= ''
    parse var names name '|' names
    if upper(right(name, 4)) = '.LHA' then 'SelectFile "'name'" 1 1'
end
```

## Starting a script from DOpus

- A button or menu entry of type **ARexx** runs its text as a script; `{f}` etc. are replaced as for AmigaDOS
  commands. The script talks to the DOpus that started it through `address 'DOPUS.1'` (or read the port name
  from the command line if you start more than one DOpus).
- A key can start a script too (DirectoryOpus.opts, `[keys]`, see KEYS.txt). `&` in front of the function
  makes it an ARexx command, as for the ARexx type of a button: `run "&REXX:Tidy.rexx {f}" = ctrl+t`
- Configure -> System -> Startup, "ARexx scripts to execute on..." names a script that runs once DOpus is up.

## Changes in 4.2x that scripts may notice

- `Compare [win]` (4.22) selects in both listers what is missing or older on the other side; read the result with `GetSelectedAll`.
  `CompareFiles [win]` also compares the contents of files of the same size.
- `Diff [file1 file2]` (4.22) shows the differences between two text files in the viewer; RESULT is 0 (identical), 1 or -1 (nothing compared).
  `DiffPatch [file1 file2 [patchfile]]` saves them instead (default: NAME.diff in the other lister), same RESULT.
- `CRC [file ...]` (4.22) gives the CRC32 of files: RESULT is 8 hex digits, for several files separated by spaces.
- `All`, `None`, `Toggle` accept a lister number (0/1) like the other commands (from the official 4.17).
- `LoadConfig` accepts the name with or without `.CFG`; a name that does not exist is reported in the status
  line ("Configuration X not found - using Y") instead of silently loading another file.
- Buttons, menus and keys act on the lister's **cursor entry** when nothing is selected. Commands sent by an
  ARexx script do not: they still work on the selection (or on a name given as argument), so scripts behave as
  before.
