#!/usr/bin/env python3
"""Generate tools/cfglayout.json: field offsets/sizes of the config structures, as the m68k compiler lays them out
(2-byte alignment, so the offsets are NOT what a PC compiler would give).  usage: gen-cfglayout.py   (needs the toolchain; run from build417/)
It parses the struct declarations in src/include/dopus/config.h and asks m68k-amigaos-gcc for offsetof()/sizeof() of every field."""
import re, subprocess, json, os, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
hdr = open(os.path.join(ROOT, "src/include/dopus/config.h"), encoding="latin-1").read()
defs = dict((m.group(1), int(m.group(2))) for m in re.finditer(r"^#define\s+(\w+)\s+(\d+)\s*(?:/\*.*)?$", hdr, re.M))
WANT = ["Config", "newdopusfunction", "dopusfunction", "dopusdrive", "wr_dopusfiletype", "dopusfiletype", "dopushotkey", "dopusgadgetbanks"]
def strip_comments(s):
    s = re.sub(r"/\*.*?\*/", "", s, flags=re.S)
    return re.sub(r"//[^\n]*", "", s)
structs = {}
for name in WANT:
    m = re.search(r"struct\s+%s\s*\{(.*?)\n\};" % name, hdr, re.S)
    body = strip_comments(m.group(1))
    fields = []
    for decl in body.split(";"):
        decl = " ".join(decl.split())
        if not decl: continue
        m2 = re.match(r"(struct \w+|unsigned char|[A-Za-z_]\w*)\s+(.*)$", decl)
        base, rest = m2.group(1), m2.group(2)
        for d in rest.split(","):
            d = d.strip()
            ptr = d.startswith("*")
            d = d.lstrip("*")
            m3 = re.match(r"(\w+)((?:\[[^\]]+\])*)$", d)
            dims = [int(eval(x, {"__builtins__": {}}, defs)) for x in re.findall(r"\[([^\]]+)\]", m3.group(2))]
            fields.append({"name": m3.group(1), "base": base + (" *" if ptr else ""), "dims": dims})
    structs[name] = fields
# C file with offsetof for every field
c = ["#include <exec/types.h>", "#include <stddef.h>", "#include <graphics/gfx.h>", "#include <dos/dos.h>",
     "#include <intuition/intuition.h>", '#include "dopus/config.h"']
out = []
for sname, fields in structs.items():
    out.append(("S", sname, "sizeof(struct %s)" % sname))
    for f in fields:
        out.append(("O", sname + "." + f["name"], "offsetof(struct %s,%s)" % (sname, f["name"])))
        out.append(("Z", sname + "." + f["name"], "sizeof(((struct %s *)0)->%s)" % (sname, f["name"])))
for i, (k, n, e) in enumerate(out):
    c.append("const int v%d=%s;" % (i, e))
tmp = tempfile.mkdtemp(prefix="cfglayout")
cf = os.path.join(tmp, "layout.c"); sf = os.path.join(tmp, "layout.s")
open(cf, "w").write("\n".join(c) + "\n")
env = dict(os.environ)
cmd = [os.path.join(ROOT, "../toolchain/bin/m68k-amigaos-gcc"), "-noixemul", "-m68020", "-std=gnu89", "-w", "-I" + os.path.join(ROOT, "shim"),
       "-I" + os.path.join(ROOT, "src/include"), "-I" + os.path.join(ROOT, "sdk/include"), "-S", cf, "-o", sf]
r = subprocess.run(cmd, capture_output=True, text=True)
if r.returncode: print(r.stderr); sys.exit(1)
asm = open(sf).read()
vals = {}
for m in re.finditer(r"^_v(\d+):\n\s+\.long\s+(\d+)", asm, re.M): vals[int(m.group(1))] = int(m.group(2))
for m in re.finditer(r"^_v(\d+):\n\s+\.(?:zero|skip)\s+4", asm, re.M): vals[int(m.group(1))] = 0       # offset 0
layout = {}
for i, (k, n, e) in enumerate(out):
    s, _, f = n.partition(".")
    L = layout.setdefault(s, {"size": 0, "fields": []})
    if k == "S": L["size"] = vals[i]
    elif k == "O": L["fields"].append({"name": f, "off": vals[i]})
    else: L["fields"][-1]["size"] = vals[i]
for s, fields in structs.items():
    for lf, f in zip(layout[s]["fields"], fields):
        lf["base"] = f["base"]; lf["dims"] = f["dims"]
json.dump(layout, open(os.path.join(ROOT, "tools/cfglayout.json"), "w"), indent=1)
print({s: (L["size"], len(L["fields"])) for s, L in layout.items()})
