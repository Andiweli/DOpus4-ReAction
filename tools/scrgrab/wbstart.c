/* wbstart - start a program as if its icon had been double-clicked on Workbench (dev helper, not part of DOpus)
 *
 *   wbstart NAME/A,SETSTACK/N,OWN/S,INFO/S
 *
 * NAME:     the program (its icon NAME.info gives the stack size, like on Workbench).
 * SETSTACK: first write this stack size into the icon (to test small stacks: SETSTACK 4096).
 * OWN:      do not ask Workbench, build the Workbench start message here (always so before workbench.library 45).
 * INFO:     only print the icon's stack size.
 * With workbench.library 45+ (3.1.4, 3.2, 3.9) the real Workbench starts the program (OpenWorkbenchObject) and
 * wbstart returns at once. Otherwise (3.0, 3.1, 3.5) wbstart loads the program, starts it with the icon's stack and a
 * WBStartup message, and stays until the program has ended (start it with Run), then unloads it - as Workbench does.
 * Not on 3.5: OpenWorkbenchObject() of its workbench.library 44.1414 hangs or crashes the system after some 3-11
 * calls, with any program (seen 2026-12-12 with a dummy that only opens a port).
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dostags.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <proto/wb.h>
#include <string.h>

static const char ver[] __attribute__((used)) = "$VER: wbstart 1.0 (11.12.2026)";
struct Library *IconBase, *WorkbenchBase;

int main(void)
{
    LONG args[4] = {0};
    struct RDArgs *rda;
    struct DiskObject *dob = NULL;
    char *name;
    LONG stack = 4096;
    int rc = 20;

    if (!(rda = ReadArgs("NAME/A,SETSTACK/N,OWN/S,INFO/S", args, NULL))) {
        PrintFault(IoErr(), "wbstart");
        return 20;
    }
    name = (char *)args[0];
    if (!(IconBase = OpenLibrary("icon.library", 37))) { PutStr("wbstart: no icon.library\n"); goto out; }
    if (!(dob = GetDiskObject(name))) { Printf("wbstart: no icon %s.info\n", name); goto out; }
    if (args[1]) {
        dob->do_StackSize = *(LONG *)args[1];
        if (!PutDiskObject(name, dob)) { Printf("wbstart: cannot write %s.info\n", name); goto out; }
        Printf("wbstart: icon stack set to %ld\n", dob->do_StackSize);
    }
    stack = dob->do_StackSize;
    Printf("wbstart: %s, icon stack %ld\n", name, stack);
    if (args[3]) { rc = 0; goto out; }
    if (stack < 4096) stack = 4096; /* Workbench's minimum */

    WorkbenchBase = OpenLibrary("workbench.library", 45);
    if (WorkbenchBase && !args[2]) {
        if (OpenWorkbenchObjectA(name, NULL)) { PutStr("wbstart: started by Workbench\n"); rc = 0; }
        else Printf("wbstart: Workbench could not start %s\n", name);
        goto out;
    }
    {
        /* build the WBStartup message ourselves (what Workbench does) */
        struct MsgPort *port = CreateMsgPort();
        struct WBStartup *wbs = AllocVec(sizeof(*wbs), MEMF_PUBLIC | MEMF_CLEAR);
        struct WBArg *wba = AllocVec(sizeof(*wba), MEMF_PUBLIC | MEMF_CLEAR);
        char dir[256];
        BPTR dirlock = 0, seg = 0;
        struct Process *proc = NULL;

        strncpy(dir, name, sizeof(dir) - 1);
        dir[sizeof(dir) - 1] = 0;
        *(PathPart(dir)) = 0;
        if (!port || !wbs || !wba) PutStr("wbstart: no memory\n");
        else if (!(dirlock = Lock(dir, ACCESS_READ))) Printf("wbstart: cannot lock '%s'\n", dir);
        else if (!(seg = LoadSeg(name))) Printf("wbstart: cannot load %s\n", name);
        else if (!(proc = CreateNewProcTags(NP_Seglist, seg, NP_FreeSeglist, FALSE, NP_StackSize, stack,
                                            NP_Name, FilePart(name), NP_CurrentDir, DupLock(dirlock),
                                            NP_HomeDir, DupLock(dirlock), NP_Input, 0, NP_Output, 0,
                                            NP_CloseInput, FALSE, NP_CloseOutput, FALSE, TAG_DONE)))
            Printf("wbstart: cannot create the process\n");
        else {
            wbs->sm_Message.mn_ReplyPort = port;
            wbs->sm_Message.mn_Length = sizeof(*wbs);
            wbs->sm_Message.mn_Node.ln_Type = NT_MESSAGE;
            wbs->sm_Process = &proc->pr_MsgPort;
            wbs->sm_Segment = seg;
            wbs->sm_NumArgs = 1;
            wbs->sm_ArgList = wba;
            wba->wa_Lock = DupLock(dirlock);
            wba->wa_Name = (BYTE *)FilePart(name);
            PutMsg(&proc->pr_MsgPort, (struct Message *)wbs);
            PutStr("wbstart: started with a WBStartup message (own), waiting for the program to end\n");
            Flush(Output());
            WaitPort(port);
            GetMsg(port);
            PutStr("wbstart: program ended\n");
            UnLock(wba->wa_Lock);
            UnLoadSeg(seg);
            seg = 0;
            rc = 0;
        }
        if (seg && !proc) UnLoadSeg(seg);
        if (dirlock) UnLock(dirlock);
        if (wba) FreeVec(wba);
        if (wbs) FreeVec(wbs);
        if (port) DeleteMsgPort(port);
    }
out:
    if (dob) FreeDiskObject(dob);
    if (WorkbenchBase) CloseLibrary(WorkbenchBase);
    if (IconBase) CloseLibrary(IconBase);
    FreeArgs(rda);
    return rc;
}
