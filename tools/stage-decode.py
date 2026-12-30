#!/usr/bin/env python3
import struct,sys
d=open(sys.argv[1],'rb').read()
names={0xA0:"A0 before cpucheck",0xA1:"A1 after initlibraries, before detach",0xA2:"A2 AFTER detach (child only)",
       0xA3:"A3 after nocommandline",0xA4:"A4 just before main"}
for i in range(0,len(d)//8*8,8):
    c,t=struct.unpack(">II",d[i:i+8]); print("task 0x%08x  %s"%(t,names.get(c,hex(c))))
