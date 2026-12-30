#!/usr/bin/env python3
"""Convert a GNU-Unifont-style .hex file (CODEPOINT:HEXBITMAP, 8x8 glyphs = 16 hex digits) to the spike's UF8 format.

UF8 (all big endian):  "UF8\\0" | ULONG count | UWORD width | UWORD height | count x { ULONG codepoint, UBYTE rows[height] }
sorted by codepoint, so the Amiga side can binary-search it.  Only 8x8 glyphs are taken (Unscii-8 is public domain).
usage: hex2uf8.py in.hex out.uf8   (run with python3 -I)"""
import struct, sys
src, dst = sys.argv[1], sys.argv[2]
g = {}
for line in open(src, encoding="ascii"):
    line = line.strip()
    if not line or ":" not in line: continue
    cp, bits = line.split(":")
    if len(bits) != 16: continue            # skip non-8x8 entries
    g[int(cp, 16)] = bytes.fromhex(bits)
with open(dst, "wb") as f:
    f.write(b"UF8\0" + struct.pack(">IHH", len(g), 8, 8))
    for cp in sorted(g): f.write(struct.pack(">I", cp) + g[cp])
print(len(g), "glyphs ->", dst)
