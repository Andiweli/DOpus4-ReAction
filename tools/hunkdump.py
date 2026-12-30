#!/usr/bin/env python3
import struct,sys
d=open(sys.argv[1],'rb').read(); p=0
def u32():
    global p; v=struct.unpack('>I',d[p:p+4])[0]; p+=4; return v
assert u32()==0x3f3
while True:
    n=u32()
    if n==0: break
    for _ in range(n): u32()
nh=u32(); f=u32(); l=u32(); sizes=[u32()&0x3fffffff for _ in range(l-f+1)]
print("hunks:",nh,"sizes(words):",sizes)
h=-1; cur=None; names={0x3e9:'CODE',0x3ea:'DATA',0x3eb:'BSS'}
while p<len(d):
    t=u32()&0x3fffffff
    if t in names:
        h+=1; cur=h
        if t==0x3eb: u32(); print("hunk",h,"BSS"); continue
        sz=u32(); print("hunk",h,names[t],sz*4,"bytes"); p+=sz*4
    elif t in (0x3ec,0x3f7,0x3f8,0x3fd,0x3fe) : # RELOC32 / DREL32 / DREL16(?)
        cnt=0; tabs=[]
        while True:
            c=u32()
            if c==0: break
            tgt=u32(); offs=struct.unpack('>%dI'%c,d[p:p+4*c]) if t!=0x3f8 else (); 
            if t==0x3f8: raise SystemExit("16-bit reloc table, unsupported")
            p+=4*c; tabs.append((tgt,c,offs))
        print("  reloc type %x for hunk %d:"%(t,cur),[(a,b) for a,b,_ in tabs])
        if len(sys.argv)>2 and cur==int(sys.argv[2]):
            for a,b,o in tabs:
                if int(sys.argv[3],0) in o: print("   ** offset",sys.argv[3],"is relocated against hunk",a)
    elif t==0x3f2: pass
    elif t==0x3f0:
        while True:
            c=u32()&0xffffff
            if c==0: break
            p+=c*4; u32()
    elif t==0x3f1:
        c=u32(); p+=c*4
    else: print("unknown hunk type %x at %d"%(t,p-4)); break
