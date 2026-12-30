/* Function-entry/exit tracer for -finstrument-functions. Compiled WITHOUT baserel so it works
   regardless of a4. Writes 32-bit big-endian records to OUT:dopus_trace.log (TRACE_PATH):
     first record: 0xFFFFFFFF, address of __cyg_profile_func_enter  (to compute load base)
     enter: function address;  exit: function address | 1            */
#include <exec/types.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#ifndef TRACE_PATH
#define TRACE_PATH "OUT:dopus_trace.log"
#endif
static BPTR fh; static struct Library *dosb; static int state; static struct Task *owner;
void __cyg_profile_func_enter(void *fn, void *cs) __attribute__((no_instrument_function));
void __cyg_profile_func_exit(void *fn, void *cs) __attribute__((no_instrument_function));
static void rec(ULONG v) __attribute__((no_instrument_function));
static void rec(ULONG v)
{
  struct ExecBase *SysBase = *(struct ExecBase **)4;
  struct Library *DOSBase;
  if (state == 2) return;
  /* Only the task that opened the log may write: DOS packets use the process message port, which the
     program itself uses for private messages in its sub-processes (arbiter) -> would raise AN_AsyncPkt. */
  if (state == 1 && FindTask(NULL) != owner) return;
  if (state == 0) {
    state = 2;                       /* guard against recursion while opening */
    dosb = OpenLibrary("dos.library", 36);
    DOSBase = dosb;
    if (dosb) fh = Open(TRACE_PATH, MODE_NEWFILE);
    owner = FindTask(NULL);
    state = fh ? 1 : 3;
    if (fh) { ULONG h[2] = { 0xFFFFFFFFUL, (ULONG)&__cyg_profile_func_enter }; Write(fh, h, 8); }
  }
  if (state != 1) return;
  DOSBase = dosb;
  Write(fh, &v, 4);
}
void __cyg_profile_func_enter(void *fn, void *cs) { rec((ULONG)fn); }
void __cyg_profile_func_exit(void *fn, void *cs)  { rec((ULONG)fn | 1); }

/* marker 0xFFFFFFFE: libnix init-list stage reached (before main) */
static void trace_early(void) __attribute__((constructor(101), no_instrument_function));
static void trace_early(void) { rec(0xFFFFFFFEUL); }
