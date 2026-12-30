#!/usr/bin/env python3
"""print hunk memory type (CHIP/FAST/ANY) and size of every hunk of an Amiga executable"""
import struct,sys
for fn in sys.argv[1:]:
    d=open(fn,'rb').read(); st={'p':0}
    def u32():
        v=struct.unpack('>I',d[st['p']:st['p']+4])[0]; st['p']+=4; return v
    u32()
    while True:
        n=u32()
        if n==0: break
        st['p']+=4*n
    u32(); f=u32(); l=u32()
    raw=[u32() for _ in range(l-f+1)]
    print("%-22s"%fn.split('/')[-1],["%s:%d"%(("CHIP" if (r>>30)==1 else "FAST" if (r>>30)==2 else "EXT" if (r>>30)==3 else "ANY"),(r&0x3fffffff)*4) for r in raw])
