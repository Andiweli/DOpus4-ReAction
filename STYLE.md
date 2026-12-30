# Source code style

The C sources are formatted with **clang-format** using `.clang-format` in this directory
(4 spaces, no tabs, K&R braces with the function brace on its own line, `else` on its own line,
spaces around operators, 120 columns, `#include` order never changed).

    clang-format -i --style=file src/Program/foo.c
    python3 tools/fix-knr-headers.py src/Program/foo.c   # clang-format joins 'void f(a) int a;' - split it again

Not run through the formatter (hand-laid-out tables would be exploded to one value per line):
`*/data.c`, `Config/gadgets.c`, `Program/chipimage.c`, `Library/imagery.c`.

## Proving that a style/comment change changed nothing

    ./verify-same-code.sh baseline     # before the change
    ./verify-same-code.sh check        # after: every object and binary must be byte-identical

The objects are built without debug info, with a fixed build id and fixed `__DATE__`/`__TIME__`,
so only a real code change can make them differ.

## Comments

New comments follow the "explain it to a beginner" rule: every file starts with a block that says what the
file is for and which Amiga concepts it uses; functions get a short block above them. See `docs/AMIGA-PRIMER.md`
for the Amiga programming basics the comments refer to.

## Tools for commenting

- `tools/outline.sh FILE...` - function definitions with line numbers.
- `tools/skim.py FILE [N]` - every function with its first N lines (quick reading of big files).
- `tools/addcomments.py SPEC...` - inserts comment blocks from a spec (`@file`, `@header`, `@func NAME`,
  `@at TEXT [##N]`). It never places a comment inside commented-out code, refuses text containing comment
  delimiters, and writes nothing unless every entry of the spec applied. Run `./verify-same-code.sh check` after it.
