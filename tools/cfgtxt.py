#!/usr/bin/env python3
"""cfgtxt - Directory Opus 4 configuration: binary DirectoryOpus.CFG  <->  editable text.

  cfgtxt.py dump  in.CFG  out.txt      binary -> text
  cfgtxt.py build in.txt  out.CFG      text -> binary
  cfgtxt.py check in.CFG               binary -> text -> binary and compare (pointer fields and garbage after string terminators ignored)

Field offsets come from tools/cfglayout.json (generated from config.h by gen-cfglayout.py with the m68k compiler).
Only config version 10022 (the current format) is handled.  Run with python3 -I."""
import json, os, re, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
LAYOUT = json.load(open(os.path.join(HERE, "cfglayout.json")))
MENUCOUNT, DRIVECOUNT, GADCOUNT, FUNCNUM, CONFIG_VERSION = 100, 32, 84, 16, 10022
SCAL = {"char": ">b", "unsigned char": ">B", "UBYTE": ">B", "short": ">h", "WORD": ">h", "USHORT": ">H", "UWORD": ">H",
        "int": ">i", "LONG": ">i", "ULONG": ">I"}
STRINGS = {"menutit", "outputcmd", "output", "language", "pubscreen_name", "startupscript", "autodirs", "toolicon", "projecticon",
           "drawericon", "defaulttool", "showpat", "hidepat", "showpatparsed", "hidepatparsed", "configreturnscript", "fontbufs",
           "uniconscript", "shellstartup", "name", "type", "typeid", "actionstring"}
# a "blank" menu/button/drive entry (what an unused slot looks like); blank entries are left out of the text
BLANK = {"newdopusfunction": dict(which=0, stack=4000, key=255, qual=0, type=0, pri=0, delay=2, fpen=0, bpen=1, pad=0, pad2=[0, 0, 0]),
         "button": dict(which=0, stack=4000, key=255, qual=0, type=0, pri=0, delay=2, fpen=0, bpen=1, pad=0, pad2=[0, 0, 0]),
         "dopusfunction": dict(which=0, stack=0, key=255, qual=0, type=0, pri=0, delay=0, fpen=1, bpen=0, pad=0)}
# BLANK holds the built-in defaults; a configuration's own "blank" slot is its most common empty entry and is written as [menu default] /
# [drive default] / [button default] (TEMPL is what is in effect)
TEMPL = {k: dict(v) for k, v in BLANK.items()}
NUMKEYS = ("which", "stack", "key", "qual", "type", "pri", "delay", "fpen", "bpen", "pad", "pad2")

def S(name): return LAYOUT[name]
def isptr(f): return f["base"].endswith("*")
def nitems(f):
    n = 1
    for d in f["dims"]: n *= d
    return n

# ---------------------------------------------------------------- binary <-> dict (generic, by layout)
def dec_str(raw):
    i = raw.find(b"\0")
    return raw[:i] if i >= 0 else raw

def reshape(flat, dims):
    if len(dims) <= 1: return flat
    k = len(flat) // dims[0]
    return [reshape(flat[i * k:(i + 1) * k], dims[1:]) for i in range(dims[0])]

def decode_struct(data, off, sname):
    out = {}
    for f in S(sname)["fields"]:
        if isptr(f): continue
        o = off + f["off"]; base = f["base"]; dims = f["dims"]; name = f["name"]
        if base.startswith("struct ") and base != "struct Rectangle":
            sub = base[7:]
            esz = S(sub)["size"]
            out[name] = [decode_struct(data, o + i * esz, sub) for i in range(nitems(f))]
        elif base == "struct Rectangle":
            out[name] = [list(struct.unpack(">4h", data[o + i * 8:o + i * 8 + 8])) for i in range(nitems(f))]
        elif name in STRINGS and base in ("char", "unsigned char") and dims:
            n = dims[-1]; cnt = nitems(f) // n
            strs = [dec_str(data[o + i * n:o + (i + 1) * n]) for i in range(cnt)]
            out[name] = strs if len(dims) > 1 else strs[0]
        else:
            fmt = SCAL[base]; sz = struct.calcsize(fmt)
            flat = [struct.unpack(fmt, data[o + i * sz:o + (i + 1) * sz])[0] for i in range(nitems(f))]
            out[name] = flat[0] if not dims else reshape(flat, dims)
    return out

def flatten(v):
    if isinstance(v, list):
        for x in v: yield from flatten(x)
    else: yield v

def encode_struct(d, sname):
    buf = bytearray(S(sname)["size"])
    for f in S(sname)["fields"]:
        if isptr(f) or f["name"] not in d: continue
        o = f["off"]; base = f["base"]; dims = f["dims"]; name = f["name"]; v = d[name]
        if base.startswith("struct ") and base != "struct Rectangle":
            sub = base[7:]; esz = S(sub)["size"]
            for i, e in enumerate(v): buf[o + i * esz:o + (i + 1) * esz] = encode_struct(e, sub)
        elif base == "struct Rectangle":
            for i, r in enumerate(v): buf[o + i * 8:o + (i + 1) * 8] = struct.pack(">4h", *r)
        elif name in STRINGS and base in ("char", "unsigned char") and dims:
            n = dims[-1]; strs = v if len(dims) > 1 else [v]
            for i, s in enumerate(strs):
                b = s[:n - 1] if len(s) >= n else s
                buf[o + i * n:o + i * n + len(b)] = b
        else:
            fmt = SCAL[base]; sz = struct.calcsize(fmt)
            for i, x in enumerate(flatten(v)): buf[o + i * sz:o + (i + 1) * sz] = struct.pack(fmt, x)
    return bytes(buf)

# ---------------------------------------------------------------- the whole file
def cstr(data, pos):
    e = data.index(b"\0", pos)
    return data[pos:e], e + 1

def read_cfg(data):
    csz = S("Config")["size"]
    cfg = decode_struct(data, 0, "Config")
    if cfg["magic"] != 0xFACE or cfg["version"] != CONFIG_VERSION:
        raise SystemExit("not a version %d configuration (version %d, magic %#x)" % (CONFIG_VERSION, cfg["version"], cfg["magic"]))
    pos = csz
    mf, mn, df = [], [], []
    for _ in range(MENUCOUNT): s, pos = cstr(data, pos); mf.append(s)
    for _ in range(MENUCOUNT): s, pos = cstr(data, pos); mn.append(s)
    for _ in range(DRIVECOUNT): s, pos = cstr(data, pos); df.append(s)
    for i in range(MENUCOUNT): cfg["menu"][i]["name"] = mn[i]; cfg["menu"][i]["function"] = mf[i]
    for i in range(DRIVECOUNT): cfg["drive"][i]["function"] = df[i]
    types, banks, hotkeys = [], [], []
    while pos < len(data):
        tag = data[pos:pos + 2]; pos += 2
        if tag == b"\x06F":
            t = decode_struct(data, pos, "wr_dopusfiletype"); pos += S("wr_dopusfiletype")["size"]
            t["recognition"], pos = cstr(data, pos)
            t["function"] = []
            for _ in range(FUNCNUM): s, pos = cstr(data, pos); t["function"].append(s)
            t["iconpath"], pos = cstr(data, pos)
            types.append(t)
        elif tag == b"\x03G":
            esz = S("newdopusfunction")["size"]
            b = [decode_struct(data, pos + i * esz, "newdopusfunction") for i in range(GADCOUNT)]; pos += esz * GADCOUNT
            for i in range(GADCOUNT): b[i]["function"], pos = cstr(data, pos)
            for i in range(GADCOUNT): b[i]["name"], pos = cstr(data, pos)
            banks.append(b)
        elif tag == b"\x05H":
            h = decode_struct(data, pos, "dopushotkey"); pos += S("dopushotkey")["size"]
            h["function"], pos = cstr(data, pos)
            hotkeys.append(h)
        else: raise SystemExit("unknown record %r at %d" % (tag, pos - 2))
    return {"config": cfg, "types": types, "banks": banks, "hotkeys": hotkeys}

def write_cfg(m):
    cfg = m["config"]
    out = bytearray(encode_struct(cfg, "Config"))
    for i in range(MENUCOUNT): out += cfg["menu"][i]["function"] + b"\0"
    for i in range(MENUCOUNT): out += cfg["menu"][i]["name"] + b"\0"
    for i in range(DRIVECOUNT): out += cfg["drive"][i]["function"] + b"\0"
    for t in m["types"]:
        out += b"\x06F" + encode_struct(t, "wr_dopusfiletype") + t["recognition"] + b"\0"
        for f in t["function"]: out += f + b"\0"
        out += t["iconpath"] + b"\0"
    for b in m["banks"]:
        out += b"\x03G"
        for g in b: out += encode_struct(g, "newdopusfunction")
        for g in b: out += g["function"] + b"\0"
        for g in b: out += g["name"] + b"\0"
    for h in m["hotkeys"]:
        out += b"\x05H" + encode_struct(h, "dopushotkey") + h["function"] + b"\0"
    return bytes(out)

# ---------------------------------------------------------------- text
def qstr(b):
    o = ['"']
    for c in b:
        if c == 0x22: o.append('\\"')
        elif c == 0x5C: o.append("\\\\")
        elif 32 <= c < 127: o.append(chr(c))
        else: o.append("\\x%02x" % c)
    o.append('"')
    return "".join(o)

def unq(s):
    b = bytearray(); i = 1
    assert s[0] == '"' and s[-1] == '"', s
    s = s[1:-1]; i = 0
    while i < len(s):
        c = s[i]
        if c == "\\":
            n = s[i + 1]
            if n == "x": b.append(int(s[i + 2:i + 4], 16)); i += 4; continue
            b.append(ord(n)); i += 2; continue
        b.append(ord(c)); i += 1
    return bytes(b)

def vtext(v):
    if isinstance(v, bytes): return qstr(v)
    if isinstance(v, list): return ", ".join(vtext(x) for x in v)
    return str(v)

def isblank_pad(name, v):
    return (name.startswith("pad") or name == "morepadding" or name.startswith("pad_")) and not any(flatten(v) if isinstance(v, list) else [v])

def dump_fields(out, d, sname, skip=()):
    for f in S(sname)["fields"]:
        n = f["name"]
        if isptr(f) or n in skip or n not in d: continue
        v = d[n]
        if isblank_pad(n, v): continue
        if isinstance(v, list) and v and isinstance(v[0], list) and not (f["base"] == "struct Rectangle"):
            for i, row in enumerate(v): out.append("%s.%d = %s" % (n, i, vtext(row)))
        elif isinstance(v, list) and f["base"] == "struct Rectangle":
            for i, r in enumerate(v): out.append("%s.%d = %s" % (n, i, vtext(r)))
        elif isinstance(v, list) and v and isinstance(v[0], bytes):
            for i, s in enumerate(v): out.append("%s.%d = %s" % (n, i, qstr(s)))
        else: out.append("%s = %s" % (n, vtext(v)))

def tkey(e, keys):
    return tuple((k, tuple(e[k]) if isinstance(e.get(k), list) else e.get(k)) for k in keys if k in e)

def choose_default(entries, tname):
    """the most common numeric setting among EMPTY entries (no name, no function); first one wins a tie; built-in default if there are none"""
    keys = [k for k in NUMKEYS if k in BLANK[tname]]
    counts = {}; order = []
    for e in entries:
        if e.get("name") or e.get("function"): continue
        k = tkey(e, keys)
        if k not in counts: counts[k] = 0; order.append(k)
        counts[k] += 1
    if not order: return dict(BLANK[tname])
    best = order[0]
    for k in order:
        if counts[k] > counts[best]: best = k
    return {a: (list(b) if isinstance(b, tuple) else b) for a, b in best}

def is_blank(e, tname, extra):
    t = TEMPL[tname]
    for k, v in t.items():
        if e.get(k) != v: return False
    return all(not e.get(x) for x in extra)

def to_text(m):
    cfg = m["config"]; out = []
    out += ["; Directory Opus 4 configuration - text form of DirectoryOpus.CFG (version %d)." % cfg["version"],
            "; Edit with any text editor, then convert back with  cfgtxt build.  Strings are \"quoted\"; \\xNN is a byte given in hex;",
            "; sections that are left out (blank menu entries, buttons, drives) keep their default (blank) value.", ""]
    out.append("[config]")
    dump_fields(out, cfg, "Config", skip=("menu", "drive", "version", "magic"))
    out.append("version = %d" % cfg["version"]); out.append("")
    TEMPL["newdopusfunction"] = choose_default(cfg["menu"], "newdopusfunction")
    TEMPL["dopusfunction"] = choose_default(cfg["drive"], "dopusfunction")
    TEMPL["button"] = choose_default([g for b in m["banks"] for g in b], "button")
    for nm, sn, tn in (("menu", "newdopusfunction", "newdopusfunction"), ("drive", "dopusfunction", "dopusfunction"), ("button", "newdopusfunction", "button")):
        out.append("[%s default]" % nm); dump_fields(out, TEMPL[tn], sn, skip=("name", "function")); out.append("")
    for i, e in enumerate(cfg["menu"]):
        if is_blank(e, "newdopusfunction", ("name", "function")): continue
        out.append("[menu %d]" % i); out.append("name = %s" % qstr(e["name"])); out.append("function = %s" % qstr(e["function"]))
        dump_fields(out, e, "newdopusfunction", skip=("name", "function")); out.append("")
    for i, e in enumerate(cfg["drive"]):
        if is_blank(e, "dopusfunction", ("name", "function")): continue
        out.append("[drive %d]" % i); out.append("name = %s" % qstr(e["name"])); out.append("function = %s" % qstr(e["function"]))
        dump_fields(out, e, "dopusfunction", skip=("name", "function")); out.append("")
    for t in m["types"]:
        out.append("[filetype]")
        dump_fields(out, t, "wr_dopusfiletype")
        out.append("recognition = %s" % qstr(t["recognition"]))
        for i, f in enumerate(t["function"]): out.append("function.%d = %s" % (i, qstr(f)))
        out.append("iconpath = %s" % qstr(t["iconpath"])); out.append("")
    for bi, b in enumerate(m["banks"]):
        out.append("[bank %d]" % bi); out.append("")
        for gi, g in enumerate(b):
            if is_blank(g, "button", ("name", "function")): continue
            out.append("[button %d.%d]" % (bi, gi)); out.append("name = %s" % qstr(g["name"])); out.append("function = %s" % qstr(g["function"]))
            dump_fields(out, g, "newdopusfunction", skip=("name", "function")); out.append("")
    for h in m["hotkeys"]:
        out.append("[hotkey]"); dump_fields(out, h, "dopushotkey", skip=("func",))
        f = h["func"][0] if isinstance(h["func"], list) else h["func"]
        out.append("function = %s" % qstr(h["function"]))
        dump_fields(out, f, "dopusfunction", skip=("name", "function")); out.append("name_func = %s" % qstr(f["name"])); out.append("")
    return "\n".join(out) + "\n"

def parse_value(s):
    s = s.strip()
    if not s: return []
    parts = re.findall(r'"(?:\\.|[^"\\])*"|[^,]+', s)
    vals = []
    for p in parts:
        p = p.strip().strip(",").strip()
        if not p: continue
        vals.append(unq(p) if p.startswith('"') else int(p, 0))
    return vals

def split_comment(line):
    inq = False; i = 0
    while i < len(line):
        c = line[i]
        if c == "\\" and inq: i += 2; continue
        if c == '"': inq = not inq
        elif c == ";" and not inq: return line[:i]
        i += 1
    return line

def assign(d, sname, key, vals):
    """put VALS (python list) into dict D for field KEY (possibly 'name.N' row syntax)"""
    row = None
    if "." in key: key, r = key.split("."); row = int(r)
    f = next(x for x in S(sname)["fields"] if x["name"] == key)
    dims = f["dims"]; base = f["base"]
    if key in STRINGS and base in ("char", "unsigned char") and dims:
        if len(dims) > 1:
            d.setdefault(key, [b""] * dims[0]); d[key][row] = vals[0] if vals else b""
        else: d[key] = vals[0] if vals else b""
    elif base == "struct Rectangle":
        d.setdefault(key, [[0, 0, 0, 0] for _ in range(nitems(f))]); d[key][row] = vals
    elif row is not None:
        if key not in d:
            tot = 1
            for x in dims[1:]: tot *= x
            d[key] = [[0] * dims[1] for _ in range(dims[0])] if len(dims) == 2 else [0] * dims[0]
        d[key][row] = vals if len(dims) == 2 else vals[0]
    elif not dims: d[key] = vals[0]
    else: d[key] = vals

def blank_struct(sname):
    d = {}
    for f in S(sname)["fields"]:
        if isptr(f): continue
        d[f["name"]] = None
    return d

def new_entry(sname, tname=None):
    e = encode_struct({}, sname)
    e = decode_struct(e, 0, sname)
    t = TEMPL[tname or sname]
    for k, v in t.items(): e[k] = list(v) if isinstance(v, list) else v
    e["name"] = b""; e["function"] = b""
    return e

def scan_defaults(text):
    """pass 1 of from_text: read the [menu default] / [drive default] / [button default] blocks into TEMPL"""
    for k in TEMPL: TEMPL[k] = dict(BLANK[k])
    cur = None
    for raw in text.split("\n"):
        line = split_comment(raw).strip()
        if not line: continue
        if line.startswith("["):
            hd = line.strip("[]").split()
            cur = {"menu": "newdopusfunction", "drive": "dopusfunction", "button": "button"}.get(hd[0]) if len(hd) == 2 and hd[1] == "default" else None
            continue
        if cur and "=" in line:
            key, val = [x.strip() for x in line.split("=", 1)]
            vals = parse_value(val)
            sn = "dopusfunction" if cur == "dopusfunction" else "newdopusfunction"
            TEMPL[cur] = dict(BLANK[cur]) if False else TEMPL[cur]
            if key.startswith("pad2"): TEMPL[cur][key.split(".")[0]] = vals
            else: TEMPL[cur][key] = vals[0]

def from_text(text):
    scan_defaults(text)
    cfg = decode_struct(bytes(S("Config")["size"]), 0, "Config")
    cfg["magic"] = 0xFACE
    for i in range(MENUCOUNT): cfg["menu"][i] = new_entry("newdopusfunction")
    for i in range(DRIVECOUNT): cfg["drive"][i] = new_entry("dopusfunction")
    m = {"config": cfg, "types": [], "banks": [], "hotkeys": []}
    cur = None; sect = None
    for ln, raw in enumerate(text.split("\n"), 1):
        line = split_comment(raw).strip()
        if not line: continue
        if line.startswith("["):
            hd = line.strip("[]").split()
            sect = hd[0]
            if len(hd) == 2 and hd[1] == "default": sect = "default"; cur = None; continue      # handled in pass 1 (scan_defaults)
            if sect == "config": cur = (cfg, "Config")
            elif sect == "menu": cur = (cfg["menu"][int(hd[1])], "newdopusfunction")
            elif sect == "drive": cur = (cfg["drive"][int(hd[1])], "dopusfunction")
            elif sect == "filetype":
                t = {"function": [b""] * FUNCNUM, "recognition": b"", "iconpath": b""}
                t.update(decode_struct(bytes(S("wr_dopusfiletype")["size"]), 0, "wr_dopusfiletype")); m["types"].append(t); cur = (t, "wr_dopusfiletype")
            elif sect == "bank":
                while len(m["banks"]) <= int(hd[1]): m["banks"].append([new_entry("newdopusfunction", "button") for _ in range(GADCOUNT)])
                cur = None
            elif sect == "button":
                bi, gi = [int(x) for x in hd[1].split(".")]
                while len(m["banks"]) <= bi: m["banks"].append([new_entry("newdopusfunction", "button") for _ in range(GADCOUNT)])
                cur = (m["banks"][bi][gi], "newdopusfunction")
            elif sect == "hotkey":
                h = decode_struct(bytes(S("dopushotkey")["size"]), 0, "dopushotkey"); h["function"] = b""
                h["func"] = [new_entry("dopusfunction")]; m["hotkeys"].append(h); cur = (h, "dopushotkey")
            else: raise SystemExit("line %d: unknown section %s" % (ln, line))
            continue
        if "=" not in line: raise SystemExit("line %d: expected key = value" % ln)
        key, val = [x.strip() for x in line.split("=", 1)]
        vals = parse_value(val)
        if sect == "default": continue
        if cur is None: raise SystemExit("line %d: entry outside a section" % ln)
        d, sname = cur
        try:
            if sect == "filetype" and key == "recognition": d["recognition"] = vals[0] if vals else b""
            elif sect == "filetype" and key.startswith("function."): d["function"][int(key.split(".")[1])] = vals[0] if vals else b""
            elif sect == "filetype" and key == "iconpath": d["iconpath"] = vals[0] if vals else b""
            elif sect in ("menu", "drive", "button") and key in ("name", "function"): d[key] = vals[0] if vals else b""
            elif sect == "hotkey" and key == "function": d["function"] = vals[0] if vals else b""
            elif sect == "hotkey" and key == "name_func": d["func"][0]["name"] = vals[0] if vals else b""
            elif sect == "hotkey" and key in ("which", "stack", "key", "qual", "type", "pri", "delay", "fpen", "bpen", "pad"): d["func"][0][key] = vals[0]
            else: assign(d, sname, key, vals)
        except Exception as e:
            raise SystemExit("line %d: %s (%s)" % (ln, e, raw))
    return m

# ---------------------------------------------------------------- canonical form for the round-trip check
def canon(data): return write_cfg(read_cfg(data))

if __name__ == "__main__":
    if len(sys.argv) < 3: print(__doc__); sys.exit(1)
    cmd = sys.argv[1]
    if cmd == "dump":
        open(sys.argv[3], "w", encoding="latin-1", newline="").write(to_text(read_cfg(open(sys.argv[2], "rb").read())))
    elif cmd == "build":
        open(sys.argv[3], "wb").write(write_cfg(from_text(open(sys.argv[2], encoding="latin-1").read())))
    elif cmd == "check":
        orig = open(sys.argv[2], "rb").read()
        a = canon(orig)
        txt = to_text(read_cfg(orig))
        b = write_cfg(from_text(txt))
        print("canonical sizes", len(a), len(b), "text lines", txt.count("\n"))
        if a == b: print("ROUND TRIP OK")
        else:
            i = next(i for i in range(min(len(a), len(b))) if a[i] != b[i]) if any(x != y for x, y in zip(a, b)) else min(len(a), len(b))
            print("MISMATCH at byte", i, a[i - 8:i + 8], b[i - 8:i + 8]); sys.exit(2)
