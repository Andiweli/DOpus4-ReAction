/*
unicodefont - spike step 2.  Installs
  (1) a memory font "unicode.font" (8 px) that every program can open normally (OpenFont/ASL font requester): its bitmap
      strike holds the Latin-1 part (U+0020..U+00FF) of Unscii-8, so even an UNPATCHED Text() prints Latin-1 correctly;
  (2) a patch of graphics.library Text(): when the RastPort's font is unicode.font AND the string has a byte >= 0x80, the
      text is decoded as UTF-8 and drawn by UText() (see ufont.c).  Everything else (other fonts, pure ASCII) goes straight
      to the original Text().
  (3) step 3: the same rule for TextLength() (-54) and TextFit() (-696) so programs that measure/truncate text before drawing
      (DirectoryOpus, string gadgets) count CHARACTERS (8 px each) instead of bytes.  TextFit() returns a BYTE count that
      always ends on a character boundary, so callers that copy that many bytes stay correct.
usage:  unicodefont [NOPATCH] [fontfile]     (NOPATCH = only add the font, do not patch Text(): for comparison)
        run it in its own Shell window and leave it open; CTRL-C there removes everything.  (Run >NIL: works too)
old usage:  Run >NIL: unicodefont [fontfile]       stop it with  Break <task>  or CTRL-C in its window.
The patch code runs on other tasks' stacks and must not use libc/baserel data: this file is built WITHOUT -fbaserel.
*/
#include <exec/types.h>
#include <exec/memory.h>
#include <graphics/text.h>
#include <graphics/gfxbase.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
#include "ufont.h"

#define LVO_TEXT (-60)
#define LVO_TEXTLENGTH (-54)
#define LVO_TEXTFIT (-696)

static struct UFont *uf;
static struct TextFont *tface;
static APTR orig_text,orig_textlength,orig_textfit;
static volatile LONG disabled;
static UBYTE *strike;                       /* CHIP: the Latin-1 strike of the memory font */
static ULONG *charloc;
static ULONG strike_size;
static char fontname[]="unicode.font";

#define LO 32
#define HI 255
#define NCHARS (HI-LO+1)                    /* 224 */
#define COLS (NCHARS+1)                     /* + the default glyph */
#define MODULO ((COLS+1)&~1)                /* bytes per strike row, even */

static struct TextFont *build_font(void)
{
    struct TextFont *tf;
    int i,r;

    strike_size=MODULO*8;
    strike=(UBYTE *)AllocMem(strike_size,MEMF_CHIP|MEMF_CLEAR);
    charloc=(ULONG *)AllocMem(COLS*4,MEMF_PUBLIC|MEMF_CLEAR);
    tf=(struct TextFont *)AllocMem(sizeof(struct TextFont),MEMF_PUBLIC|MEMF_CLEAR);
    if (!strike || !charloc || !tf) return NULL;
    for (i=0;i<COLS;i++) {
        struct UGlyph *g=(i<NCHARS)?ufont_lookup(uf,LO+i):uf->missing;
        for (r=0;r<8;r++) strike[r*MODULO+i]=g->rows[r];
        charloc[i]=((ULONG)(i*8)<<16)|8;    /* bit offset in the strike, width 8 */
    }
    tf->tf_Message.mn_Node.ln_Type=NT_FONT;
    tf->tf_Message.mn_Node.ln_Name=fontname;
    tf->tf_YSize=8; tf->tf_XSize=8; tf->tf_Style=FS_NORMAL;
    tf->tf_Flags=FPF_ROMFONT|FPF_DESIGNED;
    tf->tf_Baseline=6; tf->tf_BoldSmear=1; tf->tf_Accessors=1;
    tf->tf_LoChar=LO; tf->tf_HiChar=HI;
    tf->tf_CharData=strike; tf->tf_Modulo=MODULO; tf->tf_CharLoc=charloc;
    tf->tf_CharSpace=NULL; tf->tf_CharKern=NULL;
    return tf;
}

/* call the original Text(): a1=rastport a0=string d0=count a6=GfxBase */
static void call_orig(fn,rp,s,len,gb)
APTR fn;
struct RastPort *rp;
const char *s;
ULONG len;
struct Library *gb;
{
    register struct RastPort *a1 __asm("a1")=rp;
    register const char *a0 __asm("a0")=s;
    register ULONG d0 __asm("d0")=len;
    register struct Library *a6 __asm("a6")=gb;
    __asm volatile ("jsr (%4)" : "+r"(d0),"+r"(a0),"+r"(a1) : "r"(a6),"a"(fn) : "d1","cc","memory");
}

/* The patch.  Runs on the CALLER's task/stack: keep it small, no libc, no baserel data. */
__attribute__((used)) static void my_Text(
    register struct RastPort *rp __asm("a1"),
    register const char *s __asm("a0"),
    register ULONG len __asm("d0"),
    register struct Library *gb __asm("a6"))
{
    if (!disabled && rp && rp->Font==tface && len>0 && len<0x8000) {
        ULONG i;
        for (i=0;i<len;i++)
            if (s[i]&0x80) { UText(uf,rp,s,(int)len); return; }
    }
    call_orig(orig_text,rp,s,len,gb);
}


/* is there a byte >= 0x80?  DIR<0 (TextFit backwards): S points at the LAST byte and the text lies BEFORE it */
static int has_high(s,len,dir)
const char *s;
ULONG len;
LONG dir;
{
    ULONG i;
    if (dir<0) { for (i=0;i<len;i++) if (s[-(LONG)i]&0x80) return 1; }
    else for (i=0;i<len;i++) if (s[i]&0x80) return 1;
    return 0;
}

/* ---- TextLength(): stub below pushes a1,a0,d0,a6 and calls this ---- */
LONG c_TextLength(rp,s,len,gb)
struct RastPort *rp;
const char *s;
ULONG len;
struct Library *gb;
{
    if (!disabled && rp && rp->Font==tface && len>0 && len<0x8000 && has_high(s,len,1))
        return (LONG)UTextLength(uf,s,(int)len);
    {
        register struct RastPort *a1 __asm("a1")=rp;
        register const char *a0 __asm("a0")=s;
        register ULONG d0 __asm("d0")=len;
        register struct Library *a6 __asm("a6")=gb;
        __asm volatile ("jsr (%3)" : "+r"(d0),"+r"(a0),"+r"(a1) : "a"(orig_textlength),"r"(a6) : "d1","cc","memory");
        return (LONG)(WORD)d0;
    }
}

/* ---- TextFit(): returns the number of BYTES (whole characters) that fit; fills TextExtent like the original ---- */
ULONG c_TextFit(rp,s,len,te,ce,dir,cw,ch,gb)
struct RastPort *rp;
const char *s;
ULONG len;
struct TextExtent *te,*ce;
LONG dir;
ULONG cw,ch;
struct Library *gb;
{
    if (!disabled && rp && rp->Font==tface && len>0 && len<0x8000 && !ce && has_high(s,len,dir)) {
        ULONG used=0,cells=0,maxcells=(cw&0xFFFF)/8;
        ULONG cp;

        if (ch<8) maxcells=0;
        if (dir>=0) {                                   /* forward: S is the first byte */
            while (used<len && cells<maxcells) {
                used+=ufont_decode((const unsigned char *)s+used,(int)(len-used),&cp);
                cells++;
            }
        }
        else {                                          /* backward: S points at the LAST byte, text runs towards lower addresses */
            while (used<len && cells<maxcells) {
                const unsigned char *p=(const unsigned char *)s-used;
                ULONG n=1;
                while (n<4 && n<len-used && (p[-(LONG)n+1]&0xC0)==0x80) n++;   /* walk back over continuation bytes */
                /* p[-(n-1)] is now the lead byte candidate; accept it as one char if it decodes to exactly n bytes */
                { ULONG l=ufont_decode(p-(n-1),(int)n,&cp); if (l!=n) n=1; }
                used+=n; cells++;
            }
        }
        if (te) {
            te->te_Width=cells*8; te->te_Height=8;
            te->te_Extent.MinX=0; te->te_Extent.MaxX=cells*8-1;
            te->te_Extent.MinY=-(WORD)tface->tf_Baseline; te->te_Extent.MaxY=8-tface->tf_Baseline-1;
        }
        return used;
    }
    {
        register struct RastPort *a1 __asm("a1")=rp;
        register const char *a0 __asm("a0")=s;
        register ULONG d0 __asm("d0")=len;
        register struct TextExtent *a2 __asm("a2")=te;
        register struct TextExtent *a3 __asm("a3")=ce;
        register LONG d1 __asm("d1")=dir;
        register ULONG d2 __asm("d2")=cw;
        register ULONG d3 __asm("d3")=ch;
        register struct Library *a6 __asm("a6")=gb;
        __asm volatile ("jsr (%9)" : "+r"(d0),"+r"(a0),"+r"(a1),"+r"(d1) : "r"(a2),"r"(a3),"r"(d2),"r"(d3),"r"(a6),"a"(orig_textfit) : "cc","memory");
        return d0;
    }
}

/* Entry stubs: take the OS register arguments and call the C functions with a normal stack frame.
   d2-d7/a2-a6 are preserved by the C functions (GCC ABI), d0/d1/a0/a1 are scratch for OS calls anyway. */
__asm(".text\n .even\n"
      " .globl _stub_TextLength\n_stub_TextLength:\n"
      " movel a6,sp@-\n movel d0,sp@-\n movel a0,sp@-\n movel a1,sp@-\n"
      " jsr _c_TextLength\n lea sp@(16),sp\n rts\n"
      " .even\n .globl _stub_TextFit\n_stub_TextFit:\n"
      " movel a6,sp@-\n movel d3,sp@-\n movel d2,sp@-\n movel d1,sp@-\n movel a3,sp@-\n movel a2,sp@-\n"
      " movel d0,sp@-\n movel a0,sp@-\n movel a1,sp@-\n"
      " jsr _c_TextFit\n lea sp@(36),sp\n rts\n");
extern void stub_TextLength(void);
extern void stub_TextFit(void);

int main(argc,argv)
int argc;
char **argv;
{
    const char *paths[3]={NULL,"PROGDIR:unscii8.uf8","unscii8.uf8"};
    int i,patch=1,first=1;

    if (argc>1 && !stricmp(argv[1],"NOPATCH")) { patch=0; first=2; }
    if (argc>first) paths[0]=argv[first];
    for (i=(argc>first)?0:1;i<3 && !uf;i++) if (paths[i]) uf=ufont_load(paths[i]);
    if (!uf) { puts("unicodefont: cannot load unscii8.uf8"); return 10; }
    if (!ufont_chipbuf_init()) { puts("unicodefont: no chip memory"); return 10; }
    if (!(tface=build_font())) { puts("unicodefont: out of memory"); return 10; }

    AddFont(tface);
    if (patch) {
        orig_text=SetFunction((struct Library *)GfxBase,LVO_TEXT,(ULONG (*)())my_Text);
        orig_textlength=SetFunction((struct Library *)GfxBase,LVO_TEXTLENGTH,(ULONG (*)())stub_TextLength);
        orig_textfit=SetFunction((struct Library *)GfxBase,LVO_TEXTFIT,(ULONG (*)())stub_TextFit);
    }
    printf("unicodefont: font \"%s\" 8 added, Text() %s. CTRL-C to remove.\n",fontname,patch?"patched":"NOT patched");
    fflush(stdout);

    Wait(SIGBREAKF_CTRL_C);

    /* remove: each vector only if nobody patched it after us; otherwise stay resident in pass-through mode */
    if (patch) {
        static const struct { LONG lvo; APTR *orig; APTR mine; } pt[3]={
            {LVO_TEXT,&orig_text,(APTR)my_Text},
            {LVO_TEXTLENGTH,&orig_textlength,(APTR)stub_TextLength},
            {LVO_TEXTFIT,&orig_textfit,(APTR)stub_TextFit}};
        int k,stuck=0;

        disabled=1;                                 /* from now on all three just pass through */
        for (k=0;k<3;k++) {
            Forbid();
            if (*(UWORD *)((UBYTE *)GfxBase+pt[k].lvo)==0x4EF9 && *(ULONG *)((UBYTE *)GfxBase+pt[k].lvo+2)==(ULONG)pt[k].mine) {
                Permit();
                SetFunction((struct Library *)GfxBase,pt[k].lvo,(ULONG (*)())*pt[k].orig);
            }
            else { Permit(); stuck++; }
        }
        if (stuck) {
            printf("unicodefont: %d patch(es) have another patch on top; mine are pass-through and stay resident.\n",stuck);
            puts("(do not free this task's memory; reboot to clean up)");
            for (;;) Wait(0);
        }
        puts("unicodefont: patches removed.");
        Delay(50);                                  /* let a task that is still inside one of our functions leave it */
    }
    Forbid();
    if (tface->tf_Accessors<=1) { RemFont(tface); Permit(); }
    else { Permit(); puts("unicodefont: the font is still open somewhere; it stays in the font list (resident)."); for (;;) Wait(0); }
    FreeMem(tface,sizeof(struct TextFont)); FreeMem(charloc,COLS*4); FreeMem(strike,strike_size);
    ufont_chipbuf_free(); ufont_free(uf);
    return 0;
}
