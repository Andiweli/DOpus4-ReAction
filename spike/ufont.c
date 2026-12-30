/*
ufont.c - Unicode bitmap font + UTF-8 text renderer (spike, userland).

Idea: all glyphs are 8x8 (one byte per glyph row).  A string of N characters is composed into a 1-bit-plane template
(row r = the N row-bytes r of its glyphs, one byte per character) in a small CHIP RAM buffer and put on screen with ONE
BltTemplate() call - so drawing is blitter-fast, and it obeys the RastPort's pens and draw mode like Text() does.
Wide (16 px) glyphs would use two bytes per row; not in the spike.
*/
#include <exec/memory.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <string.h>
#include "ufont.h"

#define MAXCOLS 256                 /* characters per BltTemplate call */
static UBYTE *chipbuf;              /* MAXCOLS*8 bytes of CHIP RAM, shared: UText() holds ufont_sem while it composes+blits */
struct SignalSemaphore ufont_sem;   /* initialised by ufont_chipbuf_init() */
static int sem_ready;

int ufont_chipbuf_init(void)
{
    if (!sem_ready) { InitSemaphore(&ufont_sem); sem_ready=1; }
    if (!chipbuf) chipbuf=(UBYTE *)AllocMem(MAXCOLS*8+8,MEMF_CHIP|MEMF_CLEAR);
    return chipbuf!=NULL;
}
void ufont_chipbuf_free(void)
{
    if (chipbuf) { FreeMem(chipbuf,MAXCOLS*8+8); chipbuf=NULL; }
}

static const UBYTE missing_rows[8]={0xFE,0x82,0x82,0x82,0x82,0x82,0xFE,0x00};   /* an empty box */
static struct UGlyph missing_glyph={0xFFFD,{0xFE,0x82,0x82,0x82,0x82,0x82,0xFE,0x00}};

static ULONG rd32(const UBYTE *p) { return ((ULONG)p[0]<<24)|((ULONG)p[1]<<16)|((ULONG)p[2]<<8)|p[3]; }
static UWORD rd16(const UBYTE *p) { return (UWORD)((p[0]<<8)|p[1]); }

struct UFont *ufont_load(path)
const char *path;
{
    BPTR fh;
    struct UFont *f=NULL;
    UBYTE hdr[12];
    ULONG i;

    if (!(fh=Open((STRPTR)path,MODE_OLDFILE))) return NULL;
    if (Read(fh,hdr,12)!=12 || memcmp(hdr,"UF8\0",4)) goto fail;
    if (!(f=(struct UFont *)AllocMem(sizeof(*f),MEMF_ANY|MEMF_CLEAR))) goto fail;
    f->count=rd32(hdr+4); f->w=rd16(hdr+8); f->h=rd16(hdr+10);
    if (f->w!=8 || f->h!=8 || f->count==0 || f->count>100000) goto fail;
    f->blobsize=f->count*sizeof(struct UGlyph);
    if (!(f->blob=(UBYTE *)AllocMem(f->blobsize,MEMF_ANY))) goto fail;
    f->glyphs=(struct UGlyph *)f->blob;
    for (i=0;i<f->count;i++) {                       /* file records are 4+8 bytes, same as struct UGlyph */
        UBYTE rec[12];
        if (Read(fh,rec,12)!=12) goto fail;
        f->glyphs[i].cp=rd32(rec);
        memcpy(f->glyphs[i].rows,rec+4,8);
        if (f->glyphs[i].cp<256) f->latin1[f->glyphs[i].cp]=&f->glyphs[i];
    }
    Close(fh);
    f->missing=&missing_glyph;
    memcpy(missing_glyph.rows,missing_rows,8);
    return f;
fail:
    Close(fh);
    ufont_free(f);
    return NULL;
}

void ufont_free(f)
struct UFont *f;
{
    if (!f) return;
    if (f->blob) FreeMem(f->blob,f->blobsize);
    FreeMem(f,sizeof(*f));
}

struct UGlyph *ufont_lookup(f,cp)
struct UFont *f;
ULONG cp;
{
    LONG lo=0,hi=(LONG)f->count-1,mid;

    if (cp<256 && f->latin1[cp]) return f->latin1[cp];
    while (lo<=hi) {
        mid=(lo+hi)>>1;
        if (f->glyphs[mid].cp==cp) return &f->glyphs[mid];
        if (f->glyphs[mid].cp<cp) lo=mid+1; else hi=mid-1;
    }
    return f->missing;
}

int ufont_decode(s,avail,cp)
const unsigned char *s;
int avail;
ULONG *cp;
{
    ULONG c=s[0];
    int len,i;

    if (c<0x80) { *cp=c; return 1; }
    if (c>=0xC2 && c<=0xDF) { len=2; c&=0x1F; }
    else if (c>=0xE0 && c<=0xEF) { len=3; c&=0x0F; }
    else if (c>=0xF0 && c<=0xF4) { len=4; c&=0x07; }
    else { *cp=s[0]; return 1; }                     /* stray byte: treat as Latin-1 (old Amiga file names) */
    if (len>avail) { *cp=s[0]; return 1; }
    for (i=1;i<len;i++) {
        if ((s[i]&0xC0)!=0x80) { *cp=s[0]; return 1; }
        c=(c<<6)|(s[i]&0x3F);
    }
    if ((len==3 && c<0x800) || (len==4 && (c<0x10000 || c>0x10FFFF))) { *cp=s[0]; return 1; }
    *cp=c;
    return len;
}

int UTextLength(f,s,len)
struct UFont *f;
const char *s;
int len;
{
    ULONG cp;
    int n=0,l;

    while (len>0) {
        l=ufont_decode((const unsigned char *)s,len,&cp);
        s+=l; len-=l; n++;
    }
    return n*8;
}

int UTextFit(f,s,len,pixels)
struct UFont *f;
const char *s;
int len,pixels;
{
    ULONG cp;
    int used=0,l,cells=pixels/8;

    while (used<len && cells>0) {
        l=ufont_decode((const unsigned char *)s+used,len-used,&cp);
        used+=l; cells--;
    }
    return used;
}

void UText(f,rp,s,len)
struct UFont *f;
struct RastPort *rp;
const char *s;
int len;
{
    ULONG cp;
    int n,mod,l,r,x,y;
    UBYTE *col;

    if (!chipbuf || len<=0) return;
    ObtainSemaphore(&ufont_sem);                     /* several tasks may call the patched Text() at once */
    x=rp->cp_x; y=rp->cp_y-rp->TxBaseline;
    while (len>0) {
        /* compose up to MAXCOLS characters; column i of row r is chipbuf[r*mod+i] */
        n=0; mod=0;
        { /* first count how many we take so mod is known */
            const unsigned char *p=(const unsigned char *)s; int rem=len,c=0;
            while (rem>0 && c<MAXCOLS) { l=ufont_decode(p,rem,&cp); p+=l; rem-=l; c++; }
            mod=(c+1)&~1;
        }
        while (len>0 && n<MAXCOLS) {
            struct UGlyph *g;
            l=ufont_decode((const unsigned char *)s,len,&cp);
            g=ufont_lookup(f,cp);
            col=chipbuf+n;
            for (r=0;r<8;r++) col[r*mod]=g->rows[r];
            s+=l; len-=l; n++;
        }
        if (n&1) for (r=0;r<8;r++) chipbuf[r*mod+n]=0;
        BltTemplate((PLANEPTR)chipbuf,0,mod,rp,x,y,n*8,8);
        x+=n*8;
    }
    Move(rp,x,rp->cp_y);
    ReleaseSemaphore(&ufont_sem);
}
