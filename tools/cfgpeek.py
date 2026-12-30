#!/usr/bin/env python3
"""Show colour related bytes of a Directory Opus 4 config file (e.g. S:DirectoryOpus.CFG copied to Linux).
usage: python3 -I cfgpeek.py FILE        Offsets are for struct Config of this source tree (size 9200)."""
import sys, struct
d = open(sys.argv[1], "rb").read()
ver, mag = struct.unpack(">HH", d[0:4])
print("file size", len(d), " version", ver, " magic", hex(mag), "(expect 0xface)")
for name, off in (("filesfg", 5224), ("filesbg", 5225), ("filesselfg", 5226), ("filesselbg", 5227),
                  ("dirsfg", 5228), ("dirsbg", 5229), ("cursorcol", 5245)):
    print("%-10s @%d = %d" % (name, off, d[off]))
