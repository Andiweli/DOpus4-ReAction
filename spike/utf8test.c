/*
utf8test - spike tool: draws UTF-8 text with the bitmap Unicode font (ufont.c) and benchmarks it against graphics Text().
usage: utf8test [fontfile]      (default PROGDIR:unscii8.uf8, then unscii8.uf8)
Results are shown in the window and written to OUT:utf8test.log (if OUT: exists) and stdout.  Close the window to quit.
*/
#include <exec/types.h>
#include <intuition/intuition.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
#include "ufont.h"

#ifndef DOPUS_BUILDID
#define DOPUS_BUILDID "?"
#endif

static FILE *logf;
static void lg(const char *fmt,...) __attribute__((format(printf,1,2)));
#include <stdarg.h>
static void lg(const char *fmt,...)
{
    va_list ap; char b[256];
    va_start(ap,fmt); vsnprintf(b,sizeof(b),fmt,ap); va_end(ap);
    fputs(b,stdout); fflush(stdout);
    if (logf) { fputs(b,logf); fflush(logf); }
}

static ULONG ms_now(void)                       /* milliseconds since some midnight; DateStamp has 20 ms resolution */
{
    struct DateStamp ds;
    DateStamp(&ds);
    return (ULONG)((ds.ds_Minute%1440)*60000UL + ds.ds_Tick*20UL);
}

static const char *lines[] = {
    "ASCII: The quick brown fox jumps over the lazy dog 0123456789",
    "Latin-1: Caf\xC3\xA9 M\xC3\xBCller \xC3\x84rger \xC3\x9F \xC3\xB1 \xC3\xA5 \xC3\xB8 \xC3\xA6 \xC3\xBF \xC2\xA3 \xC2\xA5 \xC2\xA9 \xC2\xAE \xC2\xBD",
    "Latin Ext-A: Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87 g\xC4\x99\xC5\x9Bl\xC4\x85 ja\xC5\xBA\xC5\x84 / P\xC5\x99\xC3\xADli\xC5\xA1 \xC5\xBElu\xC5\xA5ou\xC4\x8Dk\xC3\xBD k\xC5\xAF\xC5\x88 / \xC5\x9E\xC4\x9F\xC4\xB0",
    "Greek: \xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC \xCE\xB1\xCE\xB2\xCE\xB3\xCE\xB4 \xCE\xA9\xCE\xA3\xCE\xA0",
    "Cyrillic: \xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xD0\xBC\xD0\xB8\xD1\x80! \xD0\xA4\xD0\xB0\xD0\xB9\xD0\xBB \xD0\x81\xD1\x91",
    "Symbols: \xE2\x86\x90 \xE2\x86\x92 \xE2\x86\x91 \xE2\x86\x93 \xE2\x86\x94 \xE2\x9C\x93 \xE2\x99\xA5 \xE2\x99\xA6 \xE2\x99\xA3 \xE2\x99\xA0 \xE2\x98\xBA \xE2\x98\xBB \xE2\x98\x85 \xE2\x99\xAA",
    "Box: \xE2\x94\x8C\xE2\x94\x80\xE2\x94\x80\xE2\x94\xAC\xE2\x94\x80\xE2\x94\x80\xE2\x94\x90 \xE2\x94\x82  \xE2\x94\x82  \xE2\x94\x82 \xE2\x94\x94\xE2\x94\x80\xE2\x94\x80\xE2\x94\xB4\xE2\x94\x80\xE2\x94\x80\xE2\x94\x98 \xE2\x96\x80\xE2\x96\x84\xE2\x96\x88\xE2\x96\x93\xE2\x96\x92\xE2\x96\x91",
    "CJK (not in 8x8 font): \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \xE4\xB8\xAD\xE6\x96\x87 \xED\x95\x9C\xEA\xB5\xAD\xEC\x96\xB4",
    "Plane 1: \xF0\x9F\x98\x80 \xF0\x9F\x9A\x80 \xF0\x9F\x8E\x89",
    "Mixed old name, raw Latin-1 byte: Caf\xE9.txt (still readable)",
    NULL };

int main(argc,argv)
int argc;
char **argv;
{
    struct UFont *f=NULL;
    struct Window *w;
    struct RastPort *rp;
    struct IntuiMessage *m;
    const char *paths[3]={ NULL,"PROGDIR:unscii8.uf8","unscii8.uf8" };
    int i,y,n;
    ULONG t0,t1,t2,t3,N=300;
    char buf[128];
    const char *benchline=lines[0];
    int blen;

    logf=fopen("OUT:utf8test.log","w");
    lg("utf8test (build %s)\n",DOPUS_BUILDID);
    if (argc>1) paths[0]=argv[1];
    for (i=(argc>1)?0:1;i<3 && !f;i++) if (paths[i]) f=ufont_load(paths[i]);
    if (!f) { lg("cannot load the font file unscii8.uf8\n"); if (logf) fclose(logf); return 10; }
    if (!ufont_chipbuf_init()) { lg("no chip memory\n"); return 10; }
    lg("font: %lu glyphs, %ux%u cells\n",(unsigned long)f->count,f->w,f->h);

    w=OpenWindowTags(NULL,WA_Left,20,WA_Top,20,WA_Width,640,WA_Height,260,WA_Title,(ULONG)"UTF-8 spike (8x8 Unicode font)",
        WA_CloseGadget,TRUE,WA_DragBar,TRUE,WA_DepthGadget,TRUE,WA_Activate,TRUE,WA_IDCMP,IDCMP_CLOSEWINDOW,TAG_END);
    if (!w) { lg("cannot open window\n"); return 10; }
    rp=w->RPort;
    SetAPen(rp,1); SetBPen(rp,0); SetDrMd(rp,JAM2);

    y=w->BorderTop+12;
    for (i=0;lines[i];i++) {
        Move(rp,8,y); UText(f,rp,lines[i],strlen(lines[i]));
        lg("line %d: %d cells\n",i,UTextLength(f,lines[i],strlen(lines[i]))/8);
        y+=11;
    }
    /* the same Latin-1 line through plain Text(): shows what the old path makes of it */
    Move(rp,8,y); Text(rp,"Text() of line 2 (UTF-8 bytes seen as Latin-1):",46); y+=11;
    Move(rp,8,y); Text(rp,lines[1],strlen(lines[1])); y+=14;

    /* ---- speed: N lines of 61 chars, ASCII, with Text() and UText(); then a mixed-script line with UText() ---- */
    blen=strlen(benchline);
    t0=ms_now();
    for (n=0;n<N;n++) { Move(rp,8,y); Text(rp,benchline,blen); }
    t1=ms_now();
    for (n=0;n<N;n++) { Move(rp,8,y); UText(f,rp,benchline,blen); }
    t2=ms_now();
    for (n=0;n<N;n++) { Move(rp,8,y); UText(f,rp,lines[2],strlen(lines[2])); }
    t3=ms_now();
    lg("speed, %lu lines each: Text() ASCII %ld ms, UText() ASCII %ld ms, UText() Latin-Ext line %ld ms\n",
        (unsigned long)N,(long)(t1-t0),(long)(t2-t1),(long)(t3-t2));
    sprintf(buf,"%lu lines: Text() %ld ms | UText() %ld ms | UText mixed %ld ms",(unsigned long)N,(long)(t1-t0),(long)(t2-t1),(long)(t3-t2));
    Move(rp,8,y); SetAPen(rp,0); RectFill(rp,8,y-8,630,y+2); SetAPen(rp,1);
    Move(rp,8,y); Text(rp,buf,strlen(buf));

    for (;;) {
        WaitPort(w->UserPort);
        while ((m=(struct IntuiMessage *)GetMsg(w->UserPort))) {
            ULONG c=m->Class; ReplyMsg((struct Message *)m);
            if (c==IDCMP_CLOSEWINDOW) goto done;
        }
    }
done:
    CloseWindow(w);
    ufont_chipbuf_free();
    ufont_free(f);
    if (logf) fclose(logf);
    return 0;
}
