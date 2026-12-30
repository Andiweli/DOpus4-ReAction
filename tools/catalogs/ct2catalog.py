# ct2catalog.py OUTDIR : src/catalogs/deutsch/*.ct -> *.catalog. Stops if a text is missing or has other % formats.
import re
import sys,os,struct
S=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../src/')
MODS={'dopus4':('Program/dopusstrings.h','Program/strings.c','dopus4'),'dopus4_config':('Config/configstrings.h','Config/strings.c','dopus4_config'),
'dopus4_disk':('DOpus_Disk/diskstrings.h',None,'dopus4_disk'),'dopus4_icon':('DOpus_Icon/iconstrings.h',None,'dopus4_icon'),
'dopus4_print':('DOpus_Print/printstrings.h',None,'dopus4_print'),'dopus4_lib':('Library/dopuslib.h','Library/language.c','dopus4_lib')}
def unesc(s): # C literal body -> python str (latin1)
    return s.encode('latin1').decode('unicode_escape')
def esc(s):
    return ''.join({'\n':'\\n','\\':'\\\\','\t':'\\t','\033':'\\x1b'}.get(c, c if ord(c)>=32 else '\\x%02x'%ord(c)) for c in s)
LIT=r'"((?:[^"\\]|\\.)*)"'
def ids(p):
    t=open(S+p,encoding='latin1').read(); r={}
    for m in re.finditer(r'enum[^{;]*\{(.*?)\}',t,re.S):
        n=-1
        for e in re.sub(r'/\*.*?\*/|//[^\n]*','',m[1],flags=re.S).split(','):
            e=e.strip()
            if not e: continue
            a=re.match(r'(\w+)\s*(?:=\s*(\w+))?$',e)
            if not a: continue
            if a[2]: n=int(a[2],0) if a[2][0].isdigit() else r.get(a[2],0)
            else: n+=1
            if a[1].startswith('STR_'): r[a[1]]=n
    for m in re.finditer(r'#define\s+(STR_\w+)\s+(\d+)',t): r[m[1]]=int(m[2])
    return r
def texts(p):
    t=open(S+p,encoding='latin1').read(); r={}
    for m in re.finditer(r'\{\s*(STR_\w+)\s*,\s*((?:'+LIT+r'\s*)+)\}',t):
        r[m[1]]=''.join(unesc(x) for x in re.findall(LIT,m[2]))
    return r
import glob
def en(mod):
    h,c,_=MODS[mod]; i=ids(h); d={}
    for f in ([c] if c else glob.glob(S+h.split('/')[0]+'/*.c')): 
        d.update(texts(f[len(S):] if f.startswith('/') else f))
    return i,d
def ct(mod):
    n=MODS[mod][2]
    if not n: return {},{}
    L=open(S+'catalogs/deutsch/'+n+'.ct',encoding='latin1').read().split('\n'); d={};df={};i=0
    while i<len(L):
        if re.match(r'^STR_\w+\s*$',L[i]):
            k=L[i].strip(); v=L[i+1]; i+=2
            while v.endswith('\\') and not v.endswith('\\\\'): v=v[:-1]+L[i]; i+=1
            d[k]=unesc(v)
            if i<len(L) and L[i].startswith(';#DEF'):
                q=L[i][6:]
                while q.endswith('\\') and not q.endswith('\\\\'): i+=1; q=q[:-1]+re.sub('^; ?','',L[i])
                try: df[k]=unesc(q)
                except Exception: df[k]=q
            continue
        i+=1
    return d,df

fm=lambda s: re.findall(r'%[-0-9.]*([lq]?[a-zA-Z%])',s)
ch=lambda t,d: t+struct.pack('>I',len(d))+d+(b'\0' if len(d)&1 else b'')
os.makedirs(sys.argv[1],exist_ok=True)
for m in MODS:
    i,e=en(m); g,_=ct(m); st=b''
    for k in sorted(e,key=lambda k:i[k]):
        if k not in g or fm(g[k])!=fm(e[k]): sys.exit('%s: %s missing or wrong format'%(m,k))
        t=g[k].encode('latin1')+b'\0'; st+=struct.pack('>II',i[k],len(t))+t+b'\0'*(-len(t)%4)
    v=('$VER: %s.catalog 4.22 (30.12.2026)'%m).encode()+b'\0'
    b=b'CTLG'+ch(b'FVER',v)+ch(b'LANG',b'deutsch\0')+ch(b'CSET',b'\0'*32)+ch(b'STRS',st)
    open(os.path.join(sys.argv[1],m+'.catalog'),'wb').write(ch(b'FORM',b))
