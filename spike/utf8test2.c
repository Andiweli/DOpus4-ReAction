/*
utf8test2 - spike step 2 test: opens the memory font "unicode.font" 8 (start unicodefont first!) and draws UTF-8 text with the
PLAIN graphics Text() call - exactly as DirectoryOpus or any program would.  The same lines are first drawn with topaz to
show the difference.  Results/timings: window + OUT:utf8test2.log.   Close the window to quit.
*/
#include <exec/types.h>
#include <intuition/intuition.h>
#include <graphics/text.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

static FILE *logf;
static void lg(const char *fmt,...)
{
    va_list ap; char b[256];
    va_start(ap,fmt); vsnprintf(b,sizeof(b),fmt,ap); va_end(ap);
    fputs(b,stdout); fflush(stdout);
    if (logf) { fputs(b,logf); fflush(logf); }
}
static ULONG ms_now(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    return (ULONG)((ds.ds_Minute%1440)*60000UL + ds.ds_Tick*20UL);
}

static const char *lines[] = {
    "ASCII: The quick brown fox jumps over the lazy dog 0123456789",
    "Latin-1: Caf\xC3\xA9 M\xC3\xBCller \xC3\x84rger \xC3\x9F \xC3\xB1 \xC3\xA5 \xC3\xB8 \xC3\xA6 \xC3\xBF \xC2\xA3 \xC2\xA5 \xC2\xA9 \xC2\xAE \xC2\xBD",
    "Latin Ext-A: Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87 g\xC4\x99\xC5\x9Bl\xC4\x85 / P\xC5\x99\xC3\xADli\xC5\xA1 \xC5\xBElu\xC5\xA5ou\xC4\x8Dk\xC3\xBD / \xC5\x9E\xC4\x9F\xC4\xB0",
    "Greek: \xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC \xCE\xB1\xCE\xB2\xCE\xB3\xCE\xB4 \xCE\xA9\xCE\xA3\xCE\xA0",
    "Cyrillic: \xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xD0\xBC\xD0\xB8\xD1\x80! \xD0\xA4\xD0\xB0\xD0\xB9\xD0\xBB \xD0\x81\xD1\x91",
    "Symbols: \xE2\x86\x90 \xE2\x86\x92 \xE2\x86\x91 \xE2\x86\x93 \xE2\x9C\x93 \xE2\x99\xA5 \xE2\x98\xBA \xE2\x98\x85 \xE2\x99\xAA",
    "Raw Latin-1 byte (old name): Caf\xE9.txt",
    NULL };

int main(void)
{
    struct TextAttr ta={(STRPTR)"unicode.font",8,0,0};
    struct TextFont *uf;
    struct Window *w;
    struct RastPort *rp;
    struct IntuiMessage *m;
    int i,y,n,N=300;
    ULONG t0,t1,t2,t3;
    char buf[128];

    logf=fopen("OUT:utf8test2.log","w");
    lg("utf8test2\n");
    if (!(uf=OpenFont(&ta)) || strcmp(uf->tf_Message.mn_Node.ln_Name,"unicode.font")) {
        lg("font unicode.font 8 not found - start unicodefont first (Run >NIL: unicodefont)\n");
        if (logf) fclose(logf);
        return 10;
    }
    lg("font found: %ux%u baseline %u accessors %u\n",uf->tf_XSize,uf->tf_YSize,uf->tf_Baseline,uf->tf_Accessors);
    w=OpenWindowTags(NULL,WA_Left,20,WA_Top,20,WA_Width,640,WA_Height,330,WA_Title,(ULONG)"UTF-8 spike step 2: plain Text()",
        WA_CloseGadget,TRUE,WA_DragBar,TRUE,WA_DepthGadget,TRUE,WA_Activate,TRUE,WA_IDCMP,IDCMP_CLOSEWINDOW,TAG_END);
    if (!w) { lg("no window\n"); CloseFont(uf); return 10; }
    rp=w->RPort;
    SetAPen(rp,1); SetBPen(rp,0); SetDrMd(rp,JAM2);

    y=w->BorderTop+12;
    for (i=0;lines[i];i++) { Move(rp,8,y); Text(rp,lines[i],strlen(lines[i])); y+=11; }      /* window font (topaz) */
    y+=6;
    SetFont(rp,uf);
    for (i=0;lines[i];i++) { Move(rp,8,y); Text(rp,lines[i],strlen(lines[i])); y+=11; }      /* unicode.font */
    y+=6;
    /* ---- step 3: TextLength()/TextFit() must count characters, TextFit must return BYTES on a character boundary ---- */
    {
        static const char t[]="Caf\xC3\xA9 M\xC3\xBCller";          /* 11 characters, 13 bytes */
        struct TextExtent te;
        const char *a="abcdef";
        int tl=TextLength(rp,t,13),f1,f2,f3,f4,f5,f6,bad=0;

        f1=TextFit(rp,t,13,&te,NULL,1,40,0x7FFF);          /* 5 chars "Caf\xC3\xA9 " = 6 bytes, 40 px */
        f2=TextFit(rp,t,13,NULL,NULL,1,1000,0x7FFF);       /* everything: 13 bytes */
        f3=TextFit(rp,t+12,13,NULL,NULL,-1,32,0x7FFF);     /* backwards, 4 chars "ller" = 4 bytes */
        f4=TextFit(rp,t+12,13,NULL,NULL,-1,40,0x7FFF);     /* backwards, 5 chars "\xC3\xBCller" = 6 bytes */
        f5=TextFit(rp,a,6,NULL,NULL,1,40,0x7FFF);          /* plain ASCII goes to the original: 5 */
        f6=TextFit(rp,t,13,NULL,NULL,1,0,0x7FFF);          /* 0 px: 0 */
        lg("TextLength=%d (88) fit40=%d (6) te_Width=%d (40) fitall=%d (13) back32=%d (4) back40=%d (6) ascii40=%d (5) fit0=%d (0)\n",
            tl,f1,te.te_Width,f2,f3,f4,f5,f6);
        bad=(tl!=88)+(f1!=6)+(te.te_Width!=40)+(f2!=13)+(f3!=4)+(f4!=6)+(f5!=5)+(f6!=0);
        sprintf(buf,"step 3 checks: %s (TextLength %d, fit %d/%d/%d/%d, ascii %d)",bad?"FAIL":"all OK",tl,f1,f2,f3,f4,f5);
        Move(rp,8,y); Text(rp,buf,strlen(buf)); y+=11;
        /* a frame as wide as TextLength says, around the string */
        Move(rp,16,y+8); Text(rp,t,13);
        SetAPen(rp,2); Move(rp,15,y-1); Draw(rp,15+tl+1,y-1); Draw(rp,15+tl+1,y+9); Draw(rp,15,y+9); Draw(rp,15,y-1); SetAPen(rp,1);
        y+=18;
    }
    t0=ms_now();
    for (n=0;n<N;n++) { Move(rp,8,y); Text(rp,lines[0],strlen(lines[0])); }
    t1=ms_now();
    for (n=0;n<N;n++) { Move(rp,8,y); Text(rp,lines[2],strlen(lines[2])); }
    t2=ms_now();
    SetFont(rp,w->WScreen->RastPort.Font);
    for (n=0;n<N;n++) { Move(rp,8,y); Text(rp,lines[0],strlen(lines[0])); }
    t3=ms_now();
    lg("%d lines: unicode.font ASCII %ld ms | unicode.font UTF-8 %ld ms | screen font ASCII %ld ms\n",N,(long)(t1-t0),(long)(t2-t1),(long)(t3-t2));
    sprintf(buf,"%d lines ms: uni ASCII %ld | uni UTF-8 %ld | screen ASCII %ld",N,(long)(t1-t0),(long)(t2-t1),(long)(t3-t2));
    SetAPen(rp,0); RectFill(rp,8,y-8,630,y+2); SetAPen(rp,1);
    Move(rp,8,y); Text(rp,buf,strlen(buf));

    for (;;) {
        WaitPort(w->UserPort);
        while ((m=(struct IntuiMessage *)GetMsg(w->UserPort))) {
            ULONG c=m->Class; ReplyMsg((struct Message *)m);
            if (c==IDCMP_CLOSEWINDOW) goto done;
        }
    }
done:
    SetFont(rp,w->WScreen->RastPort.Font);
    CloseWindow(w);
    CloseFont(uf);
    if (logf) fclose(logf);
    return 0;
}
