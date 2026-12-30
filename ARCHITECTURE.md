# Directory Opus 4 (4.17pre19 + our changes) - source map

New to Amiga programming? Read `docs/AMIGA-PRIMER.md` first. Every source file now starts with a comment that says
what it is for, and (almost) every function has a comment above it.

Where things live (src/Program unless noted). Names are historical: `mainNN.c` files are grab-bags.

| Area | File(s) | Key functions |
|---|---|---|
| Startup, main loop setup | main.c | `main()` (now calls `startup_check_os/stack/open_dopuslib/open_libraries`), `quit()` |
| Event loop (IDCMP: keys, mouse, menus, gadgets) | doidcmp.c | `doidcmp()` giant switch; RAWKEY block = keyboard, MOUSEBUTTONS = clicks |
| Keyboard cursor line (ours) | **cursor.c** | `cursor_key/goto/activate/toggle/fix`, `cursor_frame` (see its header comment) |
| Mouse selection / double-click | select.c | `doselection`, `select`, `toggleselect`, `activate_entry`, `makeactive` |
| Lister drawing | main2.c | `displaydir` (page redraw, blit scroll), `display_entry` (one row), `builddisplaystring` (columns), `entry_text`/`drawentry` (TextCode stream), `verticalscroll`, `findfirstchar` |
| Reading directories | main2.c (`getdir`), main3.c (`addfile`, `removefile`, `free_file_memory`) | |
| Functions (Copy, Delete, Rename, Comment...) | main22.c `dofilefunction` (huge `switch(function)`), main15.c `internal_function` (dispatch, ARexx args), main5.c `copyfile` | add a new command: enum in dopusfunctions.h (APPEND at end), name in `commandlist[]` (dopusfunctions.c), case in main15.c + main22.c |
| Buffers (directory cache) | buffers.c | `findbuffer`, `advancebuf`, `incrementbuf` |
| Archives (xadmaster) | archive.c | |
| dopus.library | src/Library | shared helpers: gadgets, requesters, borders, string utils |
| ConfigOpus | src/Config | colours: screen_colors.c + data.c `coloursel[]` (click areas); strings: strings.c + configstrings.h + catalogs/DOpus4_Config.cd |
| Config struct | include/dopus/config.h | spare bytes are named `padN`; claim one by renaming (we did: `cursorcol`) |

## Conventions we follow
- K&R function style and gnu89 (the build uses `-std=gnu89 -w`); keep new code in the same style.
- New strings/functions are APPENDED (ids follow order, saved configs store function names as text).
- Every change = one commit; build id `.bXXXXX` is the git hash (commit first, then build).
- Data from disk is untrusted: bound every copy into FIB/Directory fields (names 107 chars, comments 79).

## Known big-function hot spots (candidates for future splitting)
`dofilefunction` (main22.c, ~thousands of lines, one case per command), `doidcmp` (doidcmp.c),
`builddisplaystring` (main2.c), `main` (main.c, rest of init after the startup helpers).
Splitting these safely needs a regression checklist per command; do it one case at a time.
