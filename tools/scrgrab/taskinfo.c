/* taskinfo - show the state of a hung program (dev helper, not part of DOpus)
 *
 *   taskinfo CLI/N,TASKS/S,LIBS/S,EXPUNGE/K,SEMS/S
 *
 * CLI:   CLI process number (as Status shows it): prints its state, signals, the hunks of the loaded command
 *        and every stack long that points into one of those hunks (likely return addresses) as hunk+offset.
 * TASKS: list all tasks (ready + waiting) with state, wait mask and received signals.
 * SEMS:  for each task that waits for a semaphore: which one, and which task owns it (finds deadlocks).
 * LIBS:  list libraries, devices and resources with version, open count and the expunge vector.
 * EXPUNGE: unload this one library (only if nobody has it open) - to find which expunge crashes.
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/tasks.h>
#include <exec/semaphores.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>

static const char ver[] = "$VER: taskinfo 1.0 (06.12.2026)";
extern struct ExecBase *SysBase;

#define MAXH 16

static void showtask(struct Task *t)
{
    Printf("%08lx st=%ld pri=%ld wait=%08lx recvd=%08lx sp=%08lx '%s'\n", (ULONG)t, (LONG)t->tc_State,
           (LONG)t->tc_Node.ln_Pri, t->tc_SigWait, t->tc_SigRecvd, (ULONG)t->tc_SPReg,
           t->tc_Node.ln_Name ? t->tc_Node.ln_Name : "");
}

/* A task waiting in ObtainSemaphore() has a struct SemaphoreRequest {link, waiter} on its stack, linked into the
 * semaphore's ss_WaitQueue. Find it by the waiter field, then follow the links back to the semaphore. */
static struct SignalSemaphore *waitsem(struct Task *t)
{
    ULONG *sp = (ULONG *)((ULONG)t->tc_SPReg & ~1);
    int i, j;
    for (i = 0; i < 1024; i++) {
        ULONG *r = (ULONG *)((UBYTE *)sp + i * 2); /* stacks are only word aligned */
        struct MinNode *n = (struct MinNode *)r;
        if ((r[2] & ~1) != (ULONG)t || (r[0] & 1) || (r[1] & 1) || !TypeOfMem((APTR)r[0]) || !TypeOfMem((APTR)r[1])) continue;
        if (n->mln_Pred->mln_Succ != n) continue;
        for (j = 0; j < 32; j++) {
            struct SignalSemaphore *ss;
            n = n->mln_Pred;
            if (!n || ((ULONG)n & 1) || !TypeOfMem(n)) break;
            ss = (struct SignalSemaphore *)((UBYTE *)n - 16); /* n = &ss->ss_WaitQueue? */
            if (ss->ss_Link.ln_Type == NT_SIGNALSEM && (ss->ss_Owner == NULL || TypeOfMem(ss->ss_Owner))) return ss;
        }
    }
    return NULL;
}

static void showsems(void)
{
    static struct { struct Task *t, *owner; struct SignalSemaphore *ss; WORD nest, queue; } w[32];
    struct Node *n;
    int c = 0, i;
    Disable();
    for (n = SysBase->TaskWait.lh_Head; n->ln_Succ && c < 32; n = n->ln_Succ) {
        struct Task *t = (struct Task *)n;
        if (t->tc_SigWait != SIGF_SINGLE) continue;
        w[c].t = t;
        if ((w[c].ss = waitsem(t))) {
            w[c].owner = w[c].ss->ss_Owner; w[c].nest = w[c].ss->ss_NestCount; w[c].queue = w[c].ss->ss_QueueCount;
        }
        c++;
    }
    Enable();
    for (i = 0; i < c; i++) {
        Printf("%08lx '%s' waits for ", (ULONG)w[i].t, w[i].t->tc_Node.ln_Name ? w[i].t->tc_Node.ln_Name : "");
        if (!w[i].ss) { PutStr("signal $10, no semaphore found\n"); continue; }
        Printf("semaphore %08lx '%s' owner %08lx '%s' nest %ld queue %ld\n", (ULONG)w[i].ss,
               w[i].ss->ss_Link.ln_Name ? w[i].ss->ss_Link.ln_Name : "", (ULONG)w[i].owner,
               w[i].owner && w[i].owner->tc_Node.ln_Name ? w[i].owner->tc_Node.ln_Name : "", (LONG)w[i].nest, (LONG)w[i].queue);
    }
    Printf("%ld task(s) waiting for a semaphore\n", (LONG)c);
}

int main(void)
{
    LONG args[5] = {0, 0, 0, 0, 0};
    struct RDArgs *rda;

    if (!(rda = ReadArgs("CLI/N,TASKS/S,LIBS/S,EXPUNGE/K,SEMS/S", args, NULL))) {
        PrintFault(IoErr(), "taskinfo");
        return 20;
    }
    if (args[1]) {
        struct Node *n;
        Disable();
        /* only print after Enable(): collect pointers first */
        {
            struct Task *list[64];
            int c = 0, i;
            for (n = SysBase->TaskReady.lh_Head; n->ln_Succ && c < 64; n = n->ln_Succ) list[c++] = (struct Task *)n;
            for (n = SysBase->TaskWait.lh_Head; n->ln_Succ && c < 64; n = n->ln_Succ) list[c++] = (struct Task *)n;
            Enable();
            for (i = 0; i < c; i++) showtask(list[i]);
        }
    }
    if (args[4]) showsems();
    if (args[3]) {
        struct Library *l;
        Forbid();
        l = (struct Library *)FindName(&SysBase->LibList, (STRPTR)args[3]);
        if (l && l->lib_OpenCnt == 0) {
            Permit();
            Printf("expunging %s v%ld.%ld ...\n", (STRPTR)args[3], (LONG)l->lib_Version, (LONG)l->lib_Revision);
            Flush(Output());
            Delay(25); /* give the mailbox time to write the line out before a possible crash */
            Forbid();
            RemLibrary(l);
            Permit();
            PutStr("done\n");
        } else {
            Permit();
            Printf("%s: %s\n", (STRPTR)args[3], l ? "still open" : "not loaded");
        }
    }
    if (args[2]) {
        static struct List *lists[3];
        static const char *kind[3] = {"lib", "dev", "res"};
        int k;
        lists[0] = &SysBase->LibList; lists[1] = &SysBase->DeviceList; lists[2] = &SysBase->ResourceList;
        for (k = 0; k < 3; k++) {
            struct Library *list[96];
            int c = 0, i;
            struct Node *n;
            Forbid();
            for (n = lists[k]->lh_Head; n->ln_Succ && c < 96; n = n->ln_Succ) list[c++] = (struct Library *)n;
            Permit();
            for (i = 0; i < c; i++) {
                struct Library *l = list[i];
                Printf("%s %08lx v%ld.%ld open=%ld flags=%02lx expunge=%08lx '%s'\n", kind[k], (ULONG)l,
                       (LONG)l->lib_Version, (LONG)l->lib_Revision, (LONG)l->lib_OpenCnt, (ULONG)l->lib_Flags,
                       k < 2 ? *(ULONG *)((UBYTE *)l - 16) : 0, l->lib_Node.ln_Name ? l->lib_Node.ln_Name : "");
            }
        }
    }
    if (args[0]) {
        struct Process *p = FindCliProc(*(LONG *)args[0]);
        struct CommandLineInterface *cli;
        ULONG hs[MAXH], he[MAXH];
        int nh = 0, i;
        BPTR seg;
        ULONG *sp, *top;

        if (!p) { PutStr("no such CLI process\n"); goto out; }
        cli = BADDR(p->pr_CLI);
        showtask(&p->pr_Task);
        Printf("splower=%08lx spupper=%08lx\n", (ULONG)p->pr_Task.tc_SPLower, (ULONG)p->pr_Task.tc_SPUpper);
        for (seg = cli ? cli->cli_Module : 0; seg && nh < MAXH; seg = *(BPTR *)BADDR(seg)) {
            ULONG *s = BADDR(seg);
            hs[nh] = (ULONG)(s + 1);
            he[nh] = (ULONG)s + s[-1] - 4; /* s[-1] = allocation size incl. the size long */
            Printf("hunk %ld: %08lx-%08lx\n", (LONG)nh, hs[nh], he[nh]);
            nh++;
        }
        /* the process may run on a swapped stack: scan from the saved SP to the end of its stack region */
        sp = (ULONG *)p->pr_Task.tc_SPReg;
        top = (ULONG *)p->pr_Task.tc_SPUpper;
        if ((ULONG)sp < (ULONG)p->pr_Task.tc_SPLower || sp > top) {
            PutStr("SP outside tc_SPLower/Upper (swapped stack) - scanning 2 KB above SP\n");
            top = sp + 512;
        }
        for (; sp < top; sp++) {
            ULONG v = *sp;
            for (i = 0; i < nh; i++)
                if (v >= hs[i] && v < he[i]) {
                    Printf("  sp+%04lx: hunk %ld +%06lx\n", (ULONG)sp - (ULONG)p->pr_Task.tc_SPReg, (LONG)i,
                           v - hs[i]);
                    break;
                }
        }
    }
out:
    FreeArgs(rda);
    return 0;
}
