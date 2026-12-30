# Directory Opus 4.20 - recipes (buttons and filetype actions)

DOpus is a dispatcher: it browses archives through xadmaster.library, and creates / tests / splits through external programs you call from buttons.
These recipes are ready to paste. **None of them has been run on a real Amiga yet** - the packer command lines are the usual ones for each tool,
but versions differ (check `lha ?`, `zip -h`, `7za` etc.), so treat the first use of each as a test and tell me what needs changing.

## How to enter one
ConfigOpus -> Buttons -> pick a button -> add a function line:
- Function type **AmigaDOS** (not Run/ARexx), tick **Output window** (so you see errors and results) and, for long jobs, **Run asynchronously**.
- Paste the command into the line.  Filetype actions: ConfigOpus -> Filetypes -> action (Double-click, Autofunction ...) uses the same syntax.

## Placeholders used here (from the DOpus guide, "Simple Argument Functions")
| | |
|---|---|
| `{f}` | first selected entry, with path (deselects it) |
| `{F}` | all selected entries, with paths |
| `{o}` / `{O}` | first / all selected entries, names only |
| `{d}` / `{s}` | path of the destination / source lister |
| `{Rs Title:Default}` | pops up a text requester, its answer is inserted |

Put quotes around anything that may contain spaces: `"{f}"`. `{O}` gives names only, so use it with commands that should store no path; this assumes the
command runs with the source directory as current directory. **Check that once** with a harmless `cd` or `list` button (`List {O}`) before trusting the pack recipes.

## Unpack and test
| Wanted | Line |
|---|---|
| LhA unpack to destination | `lha x "{f}" "{d}"` |
| LhA test | `lha t "{f}"` |
| LZX unpack | `lzx x "{f}" "{d}"` |
| LZX test | `lzx t "{f}"` |
| Zip unpack | `unzip "{f}" -d "{d}"` |
| Zip test | `unzip -t "{f}"` |
| 7z unpack | `7za x "{f}" -o"{d}"` |
| 7z test | `7za t "{f}"` |
| tar.gz / tgz unpack | `tar -xzf "{f}" -C "{d}"` |
| Zoo unpack | `zoo x "{f}"` (zoo extracts into the current directory: run it from the destination, or use the XAD double-click instead) |
| ARC unpack | `arc x "{f}"` (same remark) |

Browsing needs no recipe at all: **double-click** an archive and, if an installed XAD client recognises it (lha, lzx, zip, 7z, tar, zoo, arc ...), it opens as a
directory; copy files out of it like from any directory.

## Pack (selected files -> archive in the destination lister)
| Wanted | Line |
|---|---|
| LhA, with sub-directories | `lha -r a "{d}{Rs Archive name:files}.lha" {O}` |
| LZX, with sub-directories | `lzx -r a "{d}{Rs Archive name:files}.lzx" {O}` |
| Zip, with sub-directories | `zip -r "{d}{Rs Archive name:files}.zip" {O}` |
| 7z | `7za a "{d}{Rs Archive name:files}.7z" {O}` |
| tar + gzip | `tar -czf "{d}{Rs Archive name:files}.tgz" {O}` |

`{d}` normally ends in `:` or `/`, so `{d}name.ext` is a valid path; if yours does not, add a `/` yourself.
Names with spaces: `{O}` may need each name quoted - test with one such file first.

## Split archives for transfer (Split / Combine, see CHANGES.md)
| Wanted | Line |
|---|---|
| Split the selected file into pieces | `Split "{f}" "{d}" SIZE={Rs Piece size (K/M):1440K}` |
| Split into N equal pieces | `Split "{f}" "{d}" PARTS={Rs How many pieces:3}` |
| Combine (select NAME.001) | `Combine "{f}" "{d}"` |
| Combine and delete the pieces afterwards | `Combine "{f}" "{d}" DELETE` |
| 7z with built-in volumes (7-Zip's own splitting) | `7za a -v{Rs Volume size:1440k} "{d}{Rs Archive name:files}.7z" {O}` |

The pieces are plain NAME.001, NAME.002 ... (7-Zip volume style): put them on the other machine and `Combine`, or `cat`/`copy /b`, or open the .001 in 7-Zip.
Keep the NAME.split file with them if you want Combine to verify the result (it still joins without it, unverified).

Pack + split in one button (one function line after the other; the first must finish before the second starts, so leave "Run asynchronously" OFF):
```
lha -r a T:transfer.lha {O}
Split T:transfer.lha "{d}" SIZE=1440K
Delete T:transfer.lha QUIET
```
Unjoin + unpack:
```
Combine "{f}" T: FORCE
lha x T:transfer.lha "{d}"
Delete T:transfer.lha QUIET
```
(`T:` must have room for the whole archive. Use another assign if it does not.)

## Checksums (Checksum, see CHANGES.md)
| Wanted | Line |
|---|---|
| SHA-256 of the selected files | `Checksum {F}` |
| MD5 | `Checksum {F} ALGO=MD5` |
| All four | `Checksum {F} ALGO=ALL` |
| Write an md5sum-format list into the destination | `Checksum {F} ALGO=MD5 TO "{d}sums.md5"` |
| Verify a list (select the list file) | `Checksum CHECK "{f}"` |

Lists made here are readable by `md5sum -c` / `sha256sum -c` on a PC and the other way round.

## Pictures and viewers
- GIF / PNG / JPEG: just **double-click**. (Needs the matching datatypes; without any filetype for the file the picture viewer is tried before the Default action.)
- To force a different viewer for an extension, add a filetype for it (pattern `#?.png` etc.) with Double-click action `MultiView "{f}"` or your viewer; a specific filetype
  always beats the built-in picture check.
- Source / Markdown colouring in the viewer: see README (Hilite).

## First-use checklist (please report each result)
1. `List {O}` button: does it list just the names of the selected files (current directory = source lister)?
2. One pack line (LhA or Zip), then double-click the new archive: does it browse?
3. Pack + Split to 100K pieces, move them to another folder, Combine + unpack: same files back? (`Checksum` before and after.)
4. A file name with spaces in each of: pack, split, checksum.
