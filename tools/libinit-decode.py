#!/usr/bin/env python3
import struct,sys
d=open(sys.argv[1],'rb').read()
m={0x10:"Lib_Init entered (extra = dopusbase arg)",0x11:"MakeLibrary+AddLibrary OK (extra = base)",
   0x12:"system libs opened (bit mask: 1 dos,2 intuition,4 gfx,8 layers,16 utility,32 mathieeesingbas)",
   0x13:"calling ReadStringFile",0x14:"ReadStringFile OK",0x15:"Lib_Init returns (extra = base; 0 = FAILED)",
   0x1F:"ReadStringFile FAILED -> init aborted"}
for i in range(0,len(d)//8*8,8):
    c,e=struct.unpack(">II",d[i:i+8]); print("%-72s extra=0x%x"%(m.get(c,hex(c)),e))
