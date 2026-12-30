#!/usr/bin/env python3
"""Convert an SGRB dump written by the Amiga scrgrab tool to PNG.
usage: sgrb2png.py in.sgrb out.png [--scale-y N]   (no dependencies)
--scale-y 2 doubles lines so hires-noninterlaced screens get a natural aspect."""
import struct, sys, zlib

def main():
    a = sys.argv[1:]
    sy = 1
    if "--scale-y" in a:
        i = a.index("--scale-y"); sy = int(a[i + 1]); del a[i:i + 2]
    src, dst = a
    d = open(src, "rb").read()
    if d[:4] != b"SGRB":
        sys.exit("not an SGRB file")
    w, h, depth = struct.unpack(">HHH", d[4:10])
    n = 1 << depth
    pal = d[10:10 + 3 * n]
    px = d[10 + 3 * n:]
    rows = []
    for y in range(h):
        r = bytearray(b"\0")
        for p in px[y * w:(y + 1) * w]:
            r += pal[3 * p:3 * p + 3]
        rows.extend([bytes(r)] * sy)
    def chunk(t, b):
        return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h * sy, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
    open(dst, "wb").write(png)
    print(f"{w}x{h}x{depth} -> {dst}")

main()
