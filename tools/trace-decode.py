#!/usr/bin/env python3
"""Decode RAM:dopus_trace.log from DirectoryOpus.trace.
usage: trace-decode.py dopus_trace.log DirectoryOpus.trace [N]   (N = how many last records to show)"""
import struct, subprocess, sys, bisect
log, exe = sys.argv[1], sys.argv[2]; last = int(sys.argv[3]) if len(sys.argv) > 3 else 40
nm = subprocess.run(["m68k-amigaos-nm", "-n", exe], capture_output=True, text=True).stdout.splitlines()
syms = []
for l in nm:
    p = l.split()
    if len(p) == 3 and p[1] in "Tt": syms.append((int(p[0], 16), p[2]))
syms.sort(); addrs = [a for a, _ in syms]
d = open(log, "rb").read(); recs = struct.unpack(">%dI" % (len(d) // 4), d[:len(d) // 4 * 4])
assert recs[0] == 0xFFFFFFFF, "bad log header"
ref = dict((n, a) for a, n in syms)["___cyg_profile_func_enter"]
base = recs[1] - ref
print("load base of text hunk: 0x%x, %d records" % (base, len(recs) - 2))
def name(v):
    if v == 0xFFFFFFFE: return '<<init-list stage reached, before main>>'
    off = (v & ~1) - base
    i = bisect.bisect_right(addrs, off) - 1
    return "%s+0x%x" % (syms[i][1], off - syms[i][0]) if i >= 0 else "?0x%x" % v
stack = []
for v in recs[2:]:
    if v == 0xFFFFFFFE: continue
    if v & 1:
        if stack: stack.pop()
    else: stack.append(v)
print("\nCall stack at the end of the log (outermost first) - the crash is in/under the last entry:")
for v in stack: print("   ", name(v))
print("\nLast %d records:" % last)
for v in recs[2:][-last:]: print("   %-5s %s" % ("exit" if v & 1 else "enter", name(v)))
