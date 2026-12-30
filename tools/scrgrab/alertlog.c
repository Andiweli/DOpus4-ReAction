/* alertlog - write every system alert (guru or recoverable) to a file (dev helper, not part of DOpus)
 *
 *   alertlog FILE/A,TEST/S,CRASH/S,GURU/S
 *
 * Start it with Run; it stays until Ctrl-C or the next reset. It hooks exec.library Alert() and appends one line per
 * call to FILE: the alert number, the task that called it and the return address. A dead-end alert (number with the top
 * bit set) resets the machine before the line can be written, so under WinUAE every alert also goes straight into the
 * emulator's log ("ALERTLOG number task"), from inside the hook.
 * TEST:  only cause a harmless recoverable alert. CRASH: only run an illegal instruction (to test the tests).
 * GURU:  only cause a dead-end alert (the machine resets).
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/alerts.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>

static const char ver[] __attribute__((used)) = "$VER: alertlog 1.0 (12.12.2026)";
extern struct ExecBase *SysBase;

/* ring of 16 entries {number, task, return address, 0}; written by the hook in any context, so plain memory only */
ULONG al_ring[16 * 4];
volatile ULONG al_count;
APTR al_old;
extern void al_hook(void);
static char al_text[] = "ALERTLOG 00000000 task 00000000\n";

static void hex(char *d, ULONG v)
{
    int i;
    for (i = 7; i >= 0; i--, v >>= 4) d[i] = "0123456789abcdef"[v & 15];
}

/* called from the hook: WinUAE's debug output (uaelib trap at $f0ff60, function 86); nothing on a real Amiga */
void al_emulog(ULONG *r)
{
    UWORD *trap = (UWORD *)0xf0ff60;
    if (!TypeOfMem(trap) && (*trap == 0x4eb9 || *trap == 0xa00e)) {
        hex(al_text + 9, r[0]);
        hex(al_text + 23, r[1]);
        ((LONG (*)(LONG, const char *))trap)(86, al_text);
    }
}

__asm__(
"   .text\n"
"   .even\n"
"   .globl _al_hook\n"
"_al_hook:\n"
"   movem.l %d0-%d1/%a0-%a1/%a6,-(%sp)\n"
"   move.l  _al_count,%d0\n"
"   and.l   #15,%d0\n"
"   lsl.l   #4,%d0\n"
"   lea     _al_ring,%a0\n"
"   add.l   %d0,%a0\n"
"   move.l  %d7,(%a0)\n"          /* alert number */
"   move.l  276(%a6),4(%a0)\n"    /* SysBase->ThisTask */
"   move.l  20(%sp),8(%a0)\n"     /* return address */
"   addq.l  #1,_al_count\n"
"   move.l  %a0,-(%sp)\n"
"   jsr     _al_emulog\n"
"   addq.l  #4,%sp\n"
"   movem.l (%sp)+,%d0-%d1/%a0-%a1/%a6\n"
"   move.l  _al_old,-(%sp)\n"
"   rts\n");

static void line(const char *file, const char *fmt, ULONG *v)
{
    BPTR f = Open((STRPTR)file, MODE_READWRITE);
    if (!f) return;
    Seek(f, 0, OFFSET_END);
    VFPrintf(f, (STRPTR)fmt, (LONG *)v);
    Close(f);
}

int main(void)
{
    LONG args[4] = {0};
    struct RDArgs *rda;
    char file[128];
    ULONG seen = 0, v[6];

    if (!(rda = ReadArgs("FILE/A,TEST/S,CRASH/S,GURU/S", args, NULL))) {
        PrintFault(IoErr(), "alertlog");
        return 20;
    }
    strncpy(file, (char *)args[0], sizeof(file) - 1);
    file[sizeof(file) - 1] = 0;
    if (args[1]) { Alert(0x35000001); PutStr("alertlog: test alert done\n"); FreeArgs(rda); return 0; }
    if (args[3]) { Alert(0xB5000001); return 0; }
    if (args[2]) { __asm__ volatile("illegal"); FreeArgs(rda); return 0; }
    FreeArgs(rda);

    Disable();
    al_old = (APTR)SetFunction((struct Library *)SysBase, -108, (APTR)al_hook);
    CacheClearU();
    Enable();
    line(file, "alertlog running\n", v);
    while (!(SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C)) {
        while (seen < al_count) {
            ULONG *r = &al_ring[(seen & 15) * 4];
            struct Task *t = (struct Task *)r[1];
            struct Process *p = (struct Process *)t;
            char name[64];
            name[0] = 0;
            Forbid(); /* the task may be gone already: only look at memory that exists */
            if (t && TypeOfMem(t) && t->tc_Node.ln_Name && TypeOfMem(t->tc_Node.ln_Name)) {
                struct CommandLineInterface *cli = NULL;
                strncpy(name, t->tc_Node.ln_Name, 63);
                name[63] = 0;
                if (t->tc_Node.ln_Type == NT_PROCESS) cli = BADDR(p->pr_CLI);
                if (cli && TypeOfMem(cli) && cli->cli_CommandName) {
                    UBYTE *b = BADDR(cli->cli_CommandName);
                    int n = b[0] > 63 ? 63 : b[0];
                    if (n) { memcpy(name, b + 1, n); name[n] = 0; }
                }
            }
            Permit();
            v[0] = r[0]; v[1] = r[1]; v[2] = (ULONG)name; v[3] = r[2];
            line(file, "ALERT %08lx task %08lx '%s' called from %08lx\n", v);
            seen++;
        }
        Delay(25);
    }
    /* the hook stays in memory if someone else patched Alert() after us */
    Disable();
    if ((APTR)(*(ULONG *)((UBYTE *)SysBase - 106)) == (APTR)al_hook) {
        SetFunction((struct Library *)SysBase, -108, (APTR)al_old);
        CacheClearU();
        Enable();
        return 0;
    }
    Enable();
    Wait(0);
    return 0;
}
