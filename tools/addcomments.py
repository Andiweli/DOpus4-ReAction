#!/usr/bin/env python3
"""Insert explanatory comment blocks into C sources from a simple spec file.

Spec format (one spec file can cover several sources):

    @file src/Program/main1.c
    @header
    Text of the file overview.  Blank lines start new paragraphs.
    - lines starting with "- " are kept as list items
    @func readsetup
    What the function does ...
    @at if ((a = ReadConfig(file, &cstuff)) != 1)
    Inline note placed on the line(s) above the line containing that text (must be unique,
    or add " ##N" to the anchor to pick the N-th line that contains it).

Rules:
  * @header goes after the licence comment at the top of the file (or at the very top if there is none).
  * @func NAME goes above the definition of NAME: a line starting in column 0 that contains "NAME(" and
    is not a prototype (the definition's line does not end with ';').  For K&R definitions the block
    goes above the return-type line too.
  * @at TEXT: TEXT must occur in exactly one line of the file; the comment gets that line's indentation.
  * Comments may not contain "*/" or "/*"; the tool stops with an error instead of producing broken code.
  * Latin-1 is used for reading/writing so that the file's bytes stay exactly as they were.
"""
import re
import sys
import textwrap

WIDTH = 112


def block(text, indent=""):
    paras = []
    cur = []
    for line in text.rstrip().split("\n"):
        s = line.rstrip()
        if not s.strip():
            if cur:
                paras.append(cur)
                cur = []
            paras.append(None)
            continue
        cur.append(s)
    if cur:
        paras.append(cur)
    out = []
    width = WIDTH - len(indent) - 3
    for p in paras:
        if p is None:
            if out and out[-1] != "":
                out.append("")
            continue
        # keep pre-formatted lines (lists, code, tables) as they are; wrap ordinary prose
        if any(l.lstrip().startswith(("- ", "* ", "|")) or l.startswith("    ") for l in p):
            out.extend(p)
        else:
            out.extend(textwrap.wrap(" ".join(l.strip() for l in p), width) or [""])
    while out and out[-1] == "":
        out.pop()
    for l in out:
        if "*/" in l or "/*" in l:
            raise SystemExit("comment text contains a comment delimiter: %r" % l)
    if len(out) == 1 and len(out[0]) + len(indent) + 6 <= WIDTH:
        return [indent + "/* " + out[0] + " */"]
    res = [indent + "/*"]
    res += [(indent + " * " + l).rstrip() for l in out]
    res.append(indent + " */")
    return res


def parse(spec):
    files = []
    cur = None
    item = None
    for raw in open(spec, encoding="utf-8").read().split("\n"):
        if raw.startswith("@file "):
            cur = {"path": raw[6:].strip(), "items": []}
            files.append(cur)
            item = None
        elif raw.startswith("@header"):
            item = ["header", None, []]
            cur["items"].append(item)
        elif raw.startswith("@func "):
            item = ["func", raw[6:].strip(), []]
            cur["items"].append(item)
        elif raw.startswith("@at "):
            item = ["at", raw[4:].rstrip(), []]
            cur["items"].append(item)
        elif raw.startswith("#") and item is None:
            continue
        else:
            if item is not None:
                item[2].append(raw)
    return files


def in_comment_mask(lines):
    """mask[i] = True if line i starts inside a /* ... */ comment (strings and // comments are respected)."""
    mask = []
    inside = False
    for l in lines:
        mask.append(inside)
        i = 0
        instr = None
        while i < len(l):
            c = l[i]
            if inside:
                if l.startswith("*/", i):
                    inside = False
                    i += 2
                    continue
            elif instr:
                if c == "\\":
                    i += 2
                    continue
                if c == instr:
                    instr = None
            else:
                if c in "\"'":
                    instr = c
                elif l.startswith("//", i):
                    break
                elif l.startswith("/*", i):
                    inside = True
                    i += 2
                    continue
            i += 1
    return mask


def find_func(lines, name):
    mask = in_comment_mask(lines)
    pat = re.compile(r"^(?:[A-Za-z_].*?\b)?" + re.escape(name) + r"\s*\(")
    for i, l in enumerate(lines):
        if mask[i] or not pat.match(l) or l.startswith(("#", "extern", "typedef")):
            continue
        # walk to the line that closes the parameter list
        j = i
        depth = l.count("(") - l.count(")")
        while depth > 0 and j + 1 < len(lines):
            j += 1
            depth += lines[j].count("(") - lines[j].count(")")
        if lines[j].rstrip().endswith(";") or "=" in lines[i].split(name)[0]:
            continue  # prototype (or a variable initialised with a call)
        k = i
        # return type alone on the line above (e.g. "static int" / "name(...)")
        prev = lines[k - 1].strip() if k > 0 else ""
        if prev and re.match(r"^[A-Za-z_][\w\s\*]*$", prev) and not prev.endswith((";", "}")):
            k -= 1
        return k
    return None


def header_pos(lines):
    if lines and lines[0].startswith("/*"):
        for i, l in enumerate(lines):
            if "*/" in l:
                return i + 1
    return 0


def apply(entry):
    path = entry["path"]
    lines = open(path, encoding="latin-1").read().split("\n")
    inserts = []  # (index, [lines])
    for kind, arg, text in entry["items"]:
        body = "\n".join(text).strip("\n")
        if not body.strip():
            continue
        if kind == "header":
            pos = header_pos(lines)
            blk = block(body)
            inserts.append((pos, [""] + blk if pos else blk + [""]))
        elif kind == "func":
            pos = find_func(lines, arg)
            if pos is None:
                raise SystemExit("%s: function %s not found" % (path, arg))
            inserts.append((pos, block(body)))
        else:
            nth = None
            if " ##" in arg:                      # "@at TEXT ##2" = the 2nd line containing TEXT
                arg, nth = arg.rsplit(" ##", 1)
                nth = int(nth)
            mask = in_comment_mask(lines)
            hits = [i for i, l in enumerate(lines) if arg in l and not mask[i]]
            if nth is not None:
                if len(hits) < nth:
                    raise SystemExit("%s: anchor %r has only %d hits" % (path, arg, len(hits)))
                hits = [hits[nth - 1]]
            if len(hits) != 1:
                raise SystemExit("%s: anchor %r found %d times" % (path, arg, len(hits)))
            i = hits[0]
            indent = re.match(r"\s*", lines[i]).group(0)
            inserts.append((i, block(body, indent)))
    for pos, blk in sorted(inserts, key=lambda x: x[0], reverse=True):
        lines[pos:pos] = blk
    return path, "\n".join(lines), len(inserts)


def main():
    # all or nothing: every file is prepared first, files are written only if no entry failed
    total = 0
    results = []
    for spec in sys.argv[1:]:
        for entry in parse(spec):
            results.append(apply(entry))
    for path, text, n in results:
        open(path, "w", encoding="latin-1").write(text)
        total += n
        print("%-40s %d comment blocks" % (path, n))
    print("total", total)


if __name__ == "__main__":
    main()
