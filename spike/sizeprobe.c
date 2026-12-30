/*
sizeprobe - what does the file system tell us about a BIG file (> 2 GB / > 4 GB)?   usage: sizeprobe <file> [<file> ...]
For each file it prints/logs (OUT:sizeprobe.log):
  1. Examine():          fib_Size (as unsigned and signed), fib_DirEntryType
  2. ExAll() on the parent dir with ED_SIZE: ed_Size for that entry
  3. Open() + classic Seek(): Seek(fh,0,OFFSET_END) returns the OLD position, Seek(fh,0,OFFSET_CURRENT) the new = size (32 bit!)
  4. 64 bit packets sent to the file's handler (only if the handler supports them, else an error is returned):
       ACTION_SEEK64 (26400):  Arg1=fh_Arg1  Arg2=pointer to a 64 bit position  Arg3=mode   -> Res1/Res2 and the 64 bit value
  Nothing is written to the file: positions only; the file is closed afterwards.
*/
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/exall.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#define ACTION_SEEK64 26400

static FILE *logf;
static void lg(const char *fmt,...)
{
    va_list ap; char b[300];
    va_start(ap,fmt); vsnprintf(b,sizeof(b),fmt,ap); va_end(ap);
    fputs(b,stdout); fflush(stdout);
    if (logf) { fputs(b,logf); fflush(logf); }
}

static void probe(const char *path)
{
    struct FileInfoBlock *fib=(struct FileInfoBlock *)AllocDosObject(DOS_FIB,NULL);
    BPTR lock,fh;
    char dirbuf[300],*fp;

    lg("\n=== %s\n",path);
    if (!fib) { lg("no memory\n"); return; }
    if ((lock=Lock((STRPTR)path,ACCESS_READ))) {
        if (Examine(lock,fib)) lg("Examine: fib_Size = %lu (as signed %ld, hex %08lx), type %ld, name %s\n",
            (unsigned long)fib->fib_Size,(long)fib->fib_Size,(unsigned long)fib->fib_Size,(long)fib->fib_DirEntryType,fib->fib_FileName);
        else lg("Examine failed, IoErr %ld\n",(long)IoErr());
        UnLock(lock);
    } else lg("Lock failed, IoErr %ld\n",(long)IoErr());

    /* ExAll on the parent directory, ED_SIZE */
    strncpy(dirbuf,path,sizeof(dirbuf)-1); dirbuf[sizeof(dirbuf)-1]=0;
    fp=(char *)FilePart((STRPTR)dirbuf);
    {
        char name[120]; strncpy(name,fp,119); name[119]=0;
        *fp=0;
        if ((lock=Lock((STRPTR)(dirbuf[0]?dirbuf:""),ACCESS_READ))) {
            struct ExAllControl *eac=(struct ExAllControl *)AllocDosObject(DOS_EXALLCONTROL,NULL);
            UBYTE *buf=(UBYTE *)AllocMem(4096,MEMF_CLEAR);
            if (eac && buf) {
                BOOL more; int found=0;
                eac->eac_LastKey=0; eac->eac_MatchString=NULL; eac->eac_MatchFunc=NULL;
                do {
                    struct ExAllData *ed;
                    more=ExAll(lock,(struct ExAllData *)buf,4096,ED_SIZE,eac);
                    for (ed=(struct ExAllData *)buf;eac->eac_Entries && ed;ed=ed->ed_Next) {
                        if (!stricmp((char *)ed->ed_Name,name)) {
                            lg("ExAll ED_SIZE: ed_Size = %lu (signed %ld, hex %08lx)\n",(unsigned long)ed->ed_Size,(long)ed->ed_Size,(unsigned long)ed->ed_Size);
                            found=1;
                        }
                    }
                } while (more && !found);
                if (!found) lg("ExAll: entry not found (IoErr %ld)\n",(long)IoErr());
            }
            if (buf) FreeMem(buf,4096);
            if (eac) FreeDosObject(DOS_EXALLCONTROL,eac);
            UnLock(lock);
        }
    }

    /* MorphOS/WinUAE extended examine: ACTION_EXAMINE_OBJECT64 (26408), 64 bit size in the FIB reserved area (228 hi, 232 lo) */
    if ((lock=Lock((STRPTR)path,ACCESS_READ))) {
        struct FileInfoBlock *f2=(struct FileInfoBlock *)AllocDosObject(DOS_FIB,NULL);
        struct MsgPort *port=((struct FileLock *)BADDR(lock))->fl_Task;
        if (f2 && port) {
            LONG r;
            memset(((UBYTE *)f2)+228,0xEE,8);
            SetIoErr(0);
            r=DoPkt(port,26408,(LONG)lock,(LONG)MKBADDR(f2),0,0,0);
            lg("ACTION_EXAMINE_OBJECT64 (26408): Res1=%ld IoErr=%ld  size64 = 0x%08lx%08lx  (fib_Size field %lu)\n",(long)r,(long)IoErr(),
                *(unsigned long *)(((UBYTE *)f2)+228),*(unsigned long *)(((UBYTE *)f2)+232),(unsigned long)f2->fib_Size);
        }
        if (f2) FreeDosObject(DOS_FIB,f2);
        UnLock(lock);
    }

    if ((fh=Open((STRPTR)path,MODE_OLDFILE))) {
        struct FileHandle *h=(struct FileHandle *)BADDR(fh);
        LONG old,now;
        long long q;
        LONG r1,r2;

        old=Seek(fh,0,OFFSET_END);
        now=Seek(fh,0,OFFSET_CURRENT);
        lg("classic Seek: END returned old pos %ld, then pos = %lu (signed %ld, hex %08lx)\n",(long)old,(unsigned long)now,(long)now,(unsigned long)now);
        Seek(fh,0,OFFSET_BEGINNING);
        lg("handler port %p, fh_Arg1 %lx\n",h->fh_Type,(unsigned long)h->fh_Arg1);
        if (h->fh_Type) {
            q=0;
            SetIoErr(0);
            r1=DoPkt(h->fh_Type,ACTION_SEEK64,h->fh_Arg1,(LONG)&q,OFFSET_END,0,0);
            r2=IoErr();
            lg("ACTION_SEEK64 (to END): Res1=%ld Res2=%ld  old position (64 bit) = %lld = 0x%08lx%08lx\n",(long)r1,(long)r2,q,(unsigned long)(q>>32),(unsigned long)q);
            q=0;
            SetIoErr(0);
            r1=DoPkt(h->fh_Type,ACTION_SEEK64,h->fh_Arg1,(LONG)&q,OFFSET_CURRENT,0,0);
            r2=IoErr();
            lg("ACTION_SEEK64 (CURRENT, i.e. the size after the seek to END): Res1=%ld Res2=%ld  value = %lld = 0x%08lx%08lx\n",(long)r1,(long)r2,q,(unsigned long)(q>>32),(unsigned long)q);
            q=0;
            DoPkt(h->fh_Type,ACTION_SEEK64,h->fh_Arg1,(LONG)&q,OFFSET_BEGINNING,0,0);   /* back to the start */
        }
        Close(fh);
    } else lg("Open failed, IoErr %ld\n",(long)IoErr());
    FreeDosObject(DOS_FIB,fib);
}

int main(argc,argv)
int argc;
char **argv;
{
    int i;
    logf=fopen("OUT:sizeprobe.log","w");
    lg("sizeprobe: dos.library %u.%u\n",(unsigned)DOSBase->dl_lib.lib_Version,(unsigned)DOSBase->dl_lib.lib_Revision);
    if (argc<2) { lg("usage: sizeprobe <file> [<file>...]\n"); }
    for (i=1;i<argc;i++) probe(argv[i]);
    if (logf) fclose(logf);
    return 0;
}
