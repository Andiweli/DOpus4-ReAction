/* Startup stage markers for the DETACH build. Each marker function is registered in libnix's INIT list at a
   priority around __initdetach (-70) and appends 8 bytes {marker, FindTask(NULL)} to OUT:dopus_stage.log,
   opening/closing the file each time (no handle is kept, so parent and re-launched child do not collide).
   Records show how far the parent and the child get. */
#include <exec/types.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stabs.h>
#ifndef STAGE_PATH
#define STAGE_PATH "OUT:dopus_stage.log"
#endif
static void mark(ULONG code) __attribute__((no_instrument_function));
static void mark(ULONG code)
{
  struct ExecBase *SysBase = *(struct ExecBase **)4;
  struct Library *DOSBase = OpenLibrary("dos.library", 36);
  if (DOSBase) {
    BPTR fh = Open(STAGE_PATH, MODE_READWRITE);
    if (fh) { ULONG r[2]; r[0] = code; r[1] = (ULONG)FindTask(NULL); Seek(fh, 0, OFFSET_END); Write(fh, r, 8); Close(fh); }
    CloseLibrary(DOSBase);
  }
}
void st0(void) { mark(0xA0); }   /* before cpucheck (-80)            */
void st1(void) { mark(0xA1); }   /* after initlibraries (-79), before detach (-70) */
void st2(void) { mark(0xA2); }   /* after detach: only the CHILD gets here          */
void st3(void) { mark(0xA3); }   /* after nocommandline (-40)                        */
void st4(void) { mark(0xA4); }   /* after C++ init (123-128 = -5), just before main  */
ADD2INIT(st0, -100);
ADD2INIT(st1, -75);
ADD2INIT(st2, -65);
ADD2INIT(st3, -30);
ADD2INIT(st4, 100);
