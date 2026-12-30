/* inject - feed key presses and mouse clicks into input.device (dev helper, not part of DOpus)
 *
 *   inject KEY,SHIFT/S,CTRL/S,ALT/S,AMIGA/S,X/N,Y/N,LMB/S,RMB/S,HOLD/N,DRAG/S,TOX/N,TOY/N
 *
 * KEY:   ESC, RETURN, SPACE, TAB, DEL, BS, UP, DOWN, LEFT, RIGHT, F1..F10, a single letter/digit,
 *        or a raw key code as $xx. Sent as press + release to the active window.
 * X,Y:   move the pointer to this position on the front screen first (pixels).
 * DRAG:  move to X,Y with small relative raw-mouse steps while the right button counts as held (for
 *        popupmenu.library, which ignores absolute pointer jumps); use while another inject holds RMB.
 * TOX,TOY: with RMB: after HOLD ticks drag to this position, wait 1/2 s, then release - press, move and
 *        release in a fixed order, however slowly other programs load.
 * LMB/RMB: click that button (press, HOLD ticks, release; HOLD default 5 = 1/10 s).
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <string.h>

static const char ver[] = "$VER: inject 1.0 (06.12.2026)";

static struct IOStdReq *io;
static struct InputEvent *ev;

static void send(UBYTE cls, UBYTE sub, UWORD code, UWORD qual, APTR addr)
{
    memset(ev, 0, sizeof(*ev));
    ev->ie_Class = cls;
    ev->ie_SubClass = sub;
    ev->ie_Code = code;
    ev->ie_Qualifier = qual;
    ev->ie_EventAddress = addr;
    {   /* real time stamps: input handlers (popupmenu.library) time press -> release */
        ULONG secs, micros;
        CurrentTime(&secs, &micros);
        ev->ie_TimeStamp.tv_secs = secs;
        ev->ie_TimeStamp.tv_micro = micros;
    }
    io->io_Command = IND_WRITEEVENT;
    io->io_Data = ev;
    io->io_Length = sizeof(*ev);
    DoIO((struct IORequest *)io);
}

static LONG keycode(const char *k)
{
    static const struct { const char *n; UBYTE c; } names[] = {
        {"ESC", 0x45}, {"RETURN", 0x44}, {"ENTER", 0x43}, {"SPACE", 0x40}, {"TAB", 0x42}, {"DEL", 0x46},
        {"BS", 0x41}, {"UP", 0x4c}, {"DOWN", 0x4d}, {"RIGHT", 0x4e}, {"LEFT", 0x4f}, {"HELP", 0x5f},
        {NULL, 0}};
    static const char row1[] = "qwertyuiop", row2[] = "asdfghjkl", row3[] = "zxcvbnm", digits[] = "1234567890";
    const char *p;
    int i;

    if (k[0] == '$') {
        LONG v = 0;
        for (p = k + 1; *p; p++) v = v * 16 + (*p <= '9' ? *p - '0' : (*p | 0x20) - 'a' + 10);
        return v;
    }
    for (i = 0; names[i].n; i++)
        if (!stricmp(k, names[i].n)) return names[i].c;
    if ((k[0] | 0x20) == 'f' && k[1] >= '1' && k[1] <= '9') {
        int n = k[1] - '0';
        if (k[2] == '0') n = 10;
        return 0x50 + n - 1;
    }
    if (k[1] == 0) {
        char c = k[0] | 0x20;
        if ((p = strchr(row1, c))) return 0x10 + (p - row1);
        if ((p = strchr(row2, c))) return 0x20 + (p - row2);
        if ((p = strchr(row3, c))) return 0x31 + (p - row3);
        if ((p = strchr(digits, k[0]))) return 0x01 + (p - digits);
    }
    return -1;
}

/* small relative raw-mouse steps to tx,ty with the right button counting as held */
static void drag(LONG tx, LONG ty)
{
    int i;
    for (i = 0; i < 400; i++) {
        struct Screen *s = IntuitionBase->FirstScreen;
        LONG dx = tx - s->MouseX, dy = ty - s->MouseY;
        if (!dx && !dy) break;
        if (dx > 2) dx = 2; else if (dx < -2) dx = -2;
        if (dy > 2) dy = 2; else if (dy < -2) dy = -2;
        memset(ev, 0, sizeof(*ev));
        ev->ie_Class = IECLASS_RAWMOUSE;
        ev->ie_Code = IECODE_NOBUTTON;
        ev->ie_Qualifier = IEQUALIFIER_RBUTTON | IEQUALIFIER_RELATIVEMOUSE;
        ev->ie_X = dx;
        ev->ie_Y = dy;
        {
            ULONG secs, micros;
            CurrentTime(&secs, &micros);
            ev->ie_TimeStamp.tv_secs = secs;
            ev->ie_TimeStamp.tv_micro = micros;
        }
        io->io_Command = IND_WRITEEVENT;
        io->io_Data = ev;
        io->io_Length = sizeof(*ev);
        DoIO((struct IORequest *)io);
        WaitTOF();
    }
}

int main(void)
{
    LONG args[13] = {0};
    struct RDArgs *rda;
    struct MsgPort *port = NULL;
    int rc = 20;

    if (!(rda = ReadArgs("KEY,SHIFT/S,CTRL/S,ALT/S,AMIGA/S,X/N,Y/N,LMB/S,RMB/S,HOLD/N,DRAG/S,TOX/N,TOY/N", args, NULL))) {
        PrintFault(IoErr(), "inject");
        return 20;
    }
    if (!(port = CreateMsgPort()) || !(io = (struct IOStdReq *)CreateIORequest(port, sizeof(*io))) ||
        !(ev = AllocVec(sizeof(*ev) + sizeof(struct IEPointerPixel), MEMF_PUBLIC | MEMF_CLEAR))) {
        PutStr("inject: no memory\n");
        goto out;
    }
    if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) {
        PutStr("inject: cannot open input.device\n");
        io->io_Device = NULL;
        goto out;
    }
    if (args[5] && args[6] && args[10]) {
        drag(*(LONG *)args[5], *(LONG *)args[6]);
    }
    else if (args[5] && args[6]) {
        struct IEPointerPixel *pp = (struct IEPointerPixel *)(ev + 1);
        ULONG ilock = LockIBase(0);
        pp->iepp_Screen = IntuitionBase->FirstScreen;
        UnlockIBase(ilock);
        pp->iepp_Position.X = *(LONG *)args[5];
        pp->iepp_Position.Y = *(LONG *)args[6];
        send(IECLASS_NEWPOINTERPOS, IESUBCLASS_PIXEL, IECODE_NOBUTTON, 0, pp);
        Delay(2);
    }
    if (args[7] || args[8]) {
        UWORD b = args[7] ? IECODE_LBUTTON : IECODE_RBUTTON;
        UWORD q = args[7] ? IEQUALIFIER_LEFTBUTTON : IEQUALIFIER_RBUTTON;
        send(IECLASS_RAWMOUSE, 0, b, q | IEQUALIFIER_RELATIVEMOUSE, NULL); /* relative, 0/0: no pointer jump */
        Delay(args[9] ? *(LONG *)args[9] : 5);
        if (args[8] && args[11] && args[12]) {
            drag(*(LONG *)args[11], *(LONG *)args[12]);
            Delay(25);
        }
        send(IECLASS_RAWMOUSE, 0, b | IECODE_UP_PREFIX, IEQUALIFIER_RELATIVEMOUSE, NULL);
    }
    if (args[0]) {
        LONG c = keycode((char *)args[0]);
        UWORD q = 0;
        if (c < 0 || c > 0x7f) { Printf("inject: unknown key '%s'\n", args[0]); goto out; }
        if (args[1]) q |= IEQUALIFIER_LSHIFT;
        if (args[2]) q |= IEQUALIFIER_CONTROL;
        if (args[3]) q |= IEQUALIFIER_LALT;
        if (args[4]) q |= IEQUALIFIER_LCOMMAND;
        send(IECLASS_RAWKEY, 0, (UWORD)c, q, NULL);
        Delay(1);
        send(IECLASS_RAWKEY, 0, (UWORD)c | IECODE_UP_PREFIX, q, NULL);
    }
    rc = 0;
out:
    if (io && io->io_Device) CloseDevice((struct IORequest *)io);
    if (io) DeleteIORequest((struct IORequest *)io);
    if (port) DeleteMsgPort(port);
    if (ev) FreeVec(ev);
    FreeArgs(rda);
    return rc;
}
