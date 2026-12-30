/* Replacement for libnix's detach.o.
   libnix's detach.c builds the CreateNewProc tag list with a varargs helper that takes the address of its first
   argument (createnewproctags(DOSBase, Tag, ...) { return CreateNewProc(&Tag); }). Compiled by a modern GCC the helper
   is inlined, &Tag becomes a single local and the process is created with a garbage tag list (the re-launched child
   then dies with an illegal instruction before running a single instruction of startup).
   This version uses an explicit TagItem array. Behaviour is otherwise identical to libnix's detach.c. */
#include <exec/memory.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdlib.h>
#include <stabs.h>

extern struct WBStartup *_WBenchMsg;
extern char *__commandline;
extern void *__SaveSP;
extern char *__procname;
/* the program (data.c) may define its own; libnix has no default */
long __priority __attribute__((weak)) = 0;
extern unsigned long __stack;

static struct SignalSemaphore *sem = NULL;

void __initdetach(void)
{
  struct Library *DOSBase, *SysBase = *(struct Library **)4;
  struct SignalSemaphore *sema;

  if (_WBenchMsg)
    return;
  if ((sema = sem)) {          /* I must be the child process */
    ObtainSemaphore(sema);     /* assert that my parent is already dead */
    ReleaseSemaphore(sema);
    FreeMem(sema, sizeof(*sema));
    return;
  }
                               /* I must be the parent */
  if ((sem = sema = (struct SignalSemaphore *)AllocMem(sizeof(*sema), MEMF_PUBLIC | MEMF_CLEAR))) {
    InitSemaphore(sema);
    if ((DOSBase = OpenLibrary("dos.library", 37))) {
      struct CommandLineInterface *cli = Cli();
      APTR pr, stack = __SaveSP;
      struct TagItem tags[8];

      ObtainSemaphore(sema);   /* assert that my child is suspended until I'm finished */
      tags[0].ti_Tag = NP_Seglist;     tags[0].ti_Data = (ULONG)cli->cli_Module; /* child gets my seglist */
      tags[1].ti_Tag = NP_FreeSeglist; tags[1].ti_Data = 1;                      /* and must free it */
      tags[2].ti_Tag = NP_Cli;         tags[2].ti_Data = 1;                      /* it must be a CLI process */
      tags[3].ti_Tag = NP_StackSize;   tags[3].ti_Data = __stack;
      tags[4].ti_Tag = NP_Name;        tags[4].ti_Data = (ULONG)__procname;
      tags[5].ti_Tag = NP_Priority;    tags[5].ti_Data = (ULONG)__priority;
      tags[6].ti_Tag = NP_Arguments;   tags[6].ti_Data = (ULONG)__commandline;
      tags[7].ti_Tag = TAG_END;        tags[7].ti_Data = 0;
      pr = CreateNewProc(tags);
      CloseLibrary(DOSBase);
      if (pr) {
        cli->cli_Module = 0;   /* I'm no longer owner of this */
        /* adjust stack, release semaphore and return 0 in one */
        asm("movel %0,sp;movel %1,a6;movel %2,a0;moveql #0,d0;jmp a6@(-570)"::
            "r"(stack), "r"(SysBase), "r"(sema) : "a6", "a0");
      }
      ReleaseSemaphore(sema);  /* again only caution - you never know */
    }
    FreeMem(sema, sizeof(*sema)); /* couldn't start child :( */
  }
  exit(20);
}
ADD2INIT(__initdetach, -70);
