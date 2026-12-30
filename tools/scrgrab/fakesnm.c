/* fakesnm - a stand-in for screennotify.library, to test programs that use it (dev helper, not part of DOpus)
 *
 *   fakesnm LOG/A
 *
 * Start it with Run; it stays until the next reset. One second after a program calls AddWorkbenchClient() it is sent one
 * "Workbench opened" message. RemWorkbenchClient() returns FALSE as long as that message has not been replied, which is
 * how a program that waits for it without reading its port hangs. Written from the interface only (libraries/
 * screennotify.h), so the timing of the real library may differ.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/libraries.h>
#include <exec/execbase.h>
#include <libraries/screennotify.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>

static const char ver[] __attribute__((used)) = "$VER: fakesnm 1.0 (12.12.2026)";
extern struct ExecBase *SysBase;

struct client {
    struct MsgPort *port;
    struct Task *task;
    struct ScreenNotifyMessage msg;
    volatile LONG state; /* 0 free, 1 registered, 2 message out, 3 replied */
    volatile ULONG refused;
};
static struct client cl[8];
static struct MsgPort *reply;

static struct Library *l_open(register struct Library *l __asm("a6")) { l->lib_OpenCnt++; return l; }
static ULONG l_close(register struct Library *l __asm("a6")) { l->lib_OpenCnt--; return 0; }
static ULONG l_null(void) { return 0; }
static ULONG l_yes(void) { return 1; }

static APTR l_addwb(register struct MsgPort *port __asm("a0"))
{
    int i;
    APTR h = NULL;
    Forbid();
    for (i = 0; i < 8; i++)
        if (!cl[i].state) {
            cl[i].port = port; cl[i].task = FindTask(NULL); cl[i].refused = 0; cl[i].state = 1;
            h = &cl[i];
            break;
        }
    Permit();
    return h;
}

static ULONG l_remwb(register struct client *c __asm("a0"))
{
    ULONG ok = 1;
    if (!c) return 1;
    Forbid();
    if (c->state == 2) { c->refused++; ok = 0; } else c->state = 0;
    Permit();
    return ok;
}

static void out(const char *file, const char *fmt, LONG a, LONG b)
{
    LONG v[2];
    BPTR f = Open((STRPTR)file, MODE_READWRITE);
    if (!f) return;
    v[0] = a; v[1] = b;
    Seek(f, 0, OFFSET_END);
    VFPrintf(f, (STRPTR)fmt, v);
    Close(f);
}

int main(void)
{
    static APTR funcs[] = {l_open, l_close, l_null, l_null, l_yes, l_yes, l_yes, l_yes, l_addwb, l_remwb, (APTR)-1};
    LONG args[1] = {0};
    struct RDArgs *rda;
    struct Library *lib;
    ULONG said[8];
    char file[128];
    int i;

    if (!(rda = ReadArgs("LOG/A", args, NULL))) { PrintFault(IoErr(), "fakesnm"); return 20; }
    strncpy(file, (char *)args[0], 127); file[127] = 0;
    FreeArgs(rda);
    if (!(reply = CreateMsgPort()) || !(lib = MakeLibrary(funcs, NULL, NULL, sizeof(struct Library), 0))) return 20;
    lib->lib_Node.ln_Type = NT_LIBRARY;
    lib->lib_Node.ln_Name = "screennotify.library";
    lib->lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    lib->lib_Version = 1;
    lib->lib_IdString = "fakesnm";
    CacheClearU();
    AddLibrary(lib);
    memset(said, 0, sizeof(said));
    out(file, "fakesnm running\n", 0, 0);
    for (;;) {
        struct Message *m;
        Delay(50);
        while ((m = GetMsg(reply)))
            for (i = 0; i < 8; i++)
                if (m == &cl[i].msg.snm_Message) { cl[i].state = 3; out(file, "client %ld replied\n", i, 0); }
        for (i = 0; i < 8; i++) {
            BOOL sent = FALSE;
            Forbid();
            if (cl[i].state == 1) {
                cl[i].msg.snm_Message.mn_Node.ln_Type = NT_MESSAGE;
                cl[i].msg.snm_Message.mn_ReplyPort = reply;
                cl[i].msg.snm_Message.mn_Length = sizeof(struct ScreenNotifyMessage);
                cl[i].msg.snm_Type = SCREENNOTIFY_TYPE_WORKBENCH;
                cl[i].msg.snm_Value = (APTR)1;
                cl[i].state = 2; said[i] = 0;
                PutMsg(cl[i].port, &cl[i].msg.snm_Message);
                sent = TRUE;
            }
            Permit();
            if (sent) out(file, "client %ld message sent\n", i, 0);
            if (cl[i].refused > said[i] + 24) { said[i] = cl[i].refused; out(file, "client %ld wants to leave, refused %ld times\n", i, said[i]); }
        }
    }
}
