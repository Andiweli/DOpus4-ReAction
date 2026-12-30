/* click - find a window by its title and click one of its gadgets by label (dev helper, not part of DOpus)
 *
 *   click WINDOW,GADGET,WAIT/N,LIST/S,RMB/S,NOFRONT/S,MENU/K
 *
 * WINDOW:  part of the window title (case ignored), or else of a screen title (then that screen's first window that takes input). Without it LIST shows every screen and window.
 * GADGET:  the gadget's label as shown (case ignored, '_' ignored, exact; "#3" = the 3rd gadget with a label),
 *          or @N for its GadgetID (DOpus draws its own button texts: its gadgets have no label).
 *          The window's screen is brought to the front, the window activated and the gadget's centre clicked.
 *          Without GADGET the window is only brought to the front and activated (for keys sent with inject).
 * WAIT:    wait up to this many seconds for the window (and the gadget) to appear.
 * LIST:    print the windows (with WINDOW: only that one) and their gadgets with position and label.
 * MENU:    pick a menu item of the window: "Menu/Item" (labels, case and '_' ignored), e.g. MENU Configure/Cancel.
 * RMB:     click with the right button instead.  NOFRONT: do not bring the screen to the front.
 * Return code: 0 done, 5 window not found, 10 gadget not found, 20 error.
 * Works on any screen and screen mode: positions come from Intuition, not from fixed coordinates.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <string.h>

static const char ver[] __attribute__((used)) = "$VER: click 1.0 (11.12.2026)";

/* lower case, '_' dropped, trailing blanks dropped */
static void norm(const char *s, char *d, int max)
{
    int n = 0;
    for (; *s && n < max - 1; s++) {
        if (*s == '_') continue;
        d[n++] = (*s >= 'A' && *s <= 'Z') ? *s + 32 : *s;
    }
    while (n && d[n - 1] == ' ') n--;
    while (n && d[0] == ' ') { memmove(d, d + 1, n); n--; }
    d[n] = 0;
}

static int contains(const char *hay, const char *needle)
{
    char h[128], n[128];
    norm(hay ? hay : "", h, sizeof(h));
    norm(needle, n, sizeof(n));
    return strstr(h, n) != NULL;
}

/* the gadget's label: IntuiText chain (first text) or a plain string */
static const char *glabel(struct Gadget *g)
{
    if (g->Flags & GFLG_LABELIMAGE) return NULL;
    if (g->Flags & GFLG_LABELSTRING) return (const char *)g->GadgetText;
    if (g->GadgetText && g->GadgetText->IText) return (const char *)g->GadgetText->IText;
    return NULL;
}

/* gadget box in window coordinates */
static void gbox(struct Window *w, struct Gadget *g, WORD *x, WORD *y, WORD *wd, WORD *ht)
{
    *x = g->LeftEdge; *y = g->TopEdge; *wd = g->Width; *ht = g->Height;
    if (g->Flags & GFLG_RELRIGHT) *x += w->Width - 1;
    if (g->Flags & GFLG_RELBOTTOM) *y += w->Height - 1;
    if (g->Flags & GFLG_RELWIDTH) *wd += w->Width;
    if (g->Flags & GFLG_RELHEIGHT) *ht += w->Height;
    if ((w->Flags & WFLG_GIMMEZEROZERO) && !(g->GadgetType & GTYP_GZZGADGET)) {
        *x += w->BorderLeft;
        *y += w->BorderTop;
    }
}

static struct Window *findwin(const char *t)
{
    struct Screen *s;
    struct Window *w;
    for (s = IntuitionBase->FirstScreen; s; s = s->NextScreen)
        for (w = s->FirstWindow; w; w = w->NextWindow)
            if (w->Title && contains((char *)w->Title, t)) return w;
    /* no window title matches: a screen title (ConfigOpus' window title changes with the page) - its first window */
    for (s = IntuitionBase->FirstScreen; s; s = s->NextScreen)
        if (s->Title && contains((char *)s->Title, t) && s->FirstWindow) {
            /* one that takes input: the viewer has a helper window (console output) without IDCMP on its screen */
            for (w = s->FirstWindow; w; w = w->NextWindow)
                if (w->IDCMPFlags) return w;
            return s->FirstWindow;
        }
    return NULL;
}

static struct Gadget *findgad(struct Window *w, const char *label)
{
    struct Gadget *g;
    char a[128], b[128];
    int nth = 0, i = 0;
    if (label[0] == '#') {
        for (const char *p = label + 1; *p >= '0' && *p <= '9'; p++) nth = nth * 10 + *p - '0';
    }
    if (label[0] == '@') {
        LONG id = 0;
        for (const char *p = label + 1; *p >= '0' && *p <= '9'; p++) id = id * 10 + *p - '0';
        for (g = w->FirstGadget; g; g = g->NextGadget)
            if (!(g->GadgetType & GTYP_SYSGADGET) && g->GadgetID == id) return g;
        return NULL;
    }
    norm(label, b, sizeof(b));
    for (g = w->FirstGadget; g; g = g->NextGadget) {
        const char *l = glabel(g);
        if (!l || !*l) continue;
        if (nth) { if (++i == nth) return g; continue; }
        norm(l, a, sizeof(a));
        if (!strcmp(a, b)) return g;
    }
    return NULL;
}

static void listwin(struct Window *w)
{
    struct Gadget *g;
    Printf("  window %08lx '%s' at %ld,%ld size %ldx%ld%s screen '%s' mode %08lx\n", (ULONG)w,
           w->Title ? (char *)w->Title : "", (LONG)w->LeftEdge, (LONG)w->TopEdge, (LONG)w->Width, (LONG)w->Height,
           w == IntuitionBase->ActiveWindow ? " (active)" : "", w->WScreen->Title ? (char *)w->WScreen->Title : "",
           GetVPModeID(&w->WScreen->ViewPort));
    for (g = w->FirstGadget; g; g = g->NextGadget) {
        WORD x, y, wd, ht;
        const char *l = glabel(g);
        gbox(w, g, &x, &y, &wd, &ht);
        if (g->GadgetType & GTYP_SYSGADGET) continue;
        Printf("    gad id=%-5ld %4ld,%-4ld %4ldx%-4ld %s%s%s\n", (LONG)g->GadgetID, (LONG)x, (LONG)y, (LONG)wd, (LONG)ht,
               l && *l ? "'" : "", l ? l : "", l && *l ? "'" : "");
    }
}

static struct IOStdReq *io;
static struct InputEvent *ev;

static const char *itext(struct MenuItem *it)
{
    if ((it->Flags & ITEMTEXT) && it->ItemFill && ((struct IntuiText *)it->ItemFill)->IText)
        return (const char *)((struct IntuiText *)it->ItemFill)->IText;
    return NULL;
}

/* screen positions of the menu title and the item for "Menu/Item"; 0 = not found */
static int findmenu(struct Window *w, const char *path, WORD *mx, WORD *my, WORD *ix, WORD *iy)
{
    char want[128], a[128], *sl;
    struct Menu *m;
    struct MenuItem *it;
    struct Screen *s = w->WScreen;
    norm(path, want, sizeof(want));
    if (!(sl = strchr(want, '/'))) return 0;
    *sl++ = 0;
    for (m = w->MenuStrip; m; m = m->NextMenu) {
        norm(m->MenuName ? (char *)m->MenuName : "", a, sizeof(a));
        if (strcmp(a, want)) continue;
        for (it = m->FirstItem; it; it = it->NextItem) {
            const char *t = itext(it);
            if (!t) continue;
            norm(t, a, sizeof(a));
            if (strcmp(a, sl)) continue;
            *mx = m->LeftEdge + s->BarHBorder + m->Width / 2;
            *my = s->BarHeight / 2;
            *ix = m->LeftEdge + s->BarHBorder + it->LeftEdge + it->Width / 2;
            *iy = s->BarHeight + 1 + it->TopEdge + it->Height / 2;
            return 1;
        }
    }
    return 0;
}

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

int main(void)
{
    LONG args[7] = {0};
    struct RDArgs *rda;
    struct MsgPort *port = NULL;
    struct Window *w = NULL;
    struct Gadget *g = NULL;
    LONG wait, t;
    int rc = 20;

    if (!(rda = ReadArgs("WINDOW,GADGET,WAIT/N,LIST/S,RMB/S,NOFRONT/S,MENU/K", args, NULL))) {
        PrintFault(IoErr(), "click");
        return 20;
    }
    wait = args[2] ? *(LONG *)args[2] * 10 : 0;

    if (args[3] && !args[0]) {
        struct Screen *s;
        ULONG il = LockIBase(0);
        for (s = IntuitionBase->FirstScreen; s; s = s->NextScreen) {
            Printf("screen '%s' %ldx%ld\n", s->Title ? (char *)s->Title : "", (LONG)s->Width, (LONG)s->Height);
            for (w = s->FirstWindow; w; w = w->NextWindow) listwin(w);
        }
        UnlockIBase(il);
        rc = 0;
        goto out;
    }
    if (!args[0]) { PutStr("click: WINDOW needed\n"); goto out; }

    /* wait for the window and (if asked) its gadget; Intuition lists are read under LockIBase */
    for (t = 0;; t++) {
        ULONG il = LockIBase(0);
        w = findwin((char *)args[0]);
        g = (w && args[1]) ? findgad(w, (char *)args[1]) : NULL;
        if (w && args[3]) listwin(w);
        UnlockIBase(il);
        if (w && (g || !args[1] || args[3])) break;
        if (t >= wait) break;
        Delay(5);
    }
    if (!w) { Printf("click: no window '%s'\n", args[0]); rc = 5; goto out; }
    if (args[3]) { rc = 0; goto out; }
    if (args[1] && !g) { Printf("click: no gadget '%s' in '%s'\n", args[1], args[0]); rc = 10; goto out; }

    if (!args[5]) ScreenToFront(w->WScreen);
    ActivateWindow(w);
    Delay(10);
    if (g || args[6]) {
        struct IEPointerPixel *pp;
        WORD x, y, wd, ht;
        UWORD b = args[4] ? IECODE_RBUTTON : IECODE_LBUTTON;
        UWORD q = args[4] ? IEQUALIFIER_RBUTTON : IEQUALIFIER_LEFTBUTTON;

        if (!(port = CreateMsgPort()) || !(io = (struct IOStdReq *)CreateIORequest(port, sizeof(*io))) ||
            !(ev = AllocVec(sizeof(*ev) + sizeof(struct IEPointerPixel), MEMF_PUBLIC | MEMF_CLEAR))) {
            PutStr("click: no memory\n");
            goto out;
        }
        if (OpenDevice("input.device", 0, (struct IORequest *)io, 0)) {
            io->io_Device = NULL;
            PutStr("click: cannot open input.device\n");
            goto out;
        }
        pp = (struct IEPointerPixel *)(ev + 1);
        pp->iepp_Screen = w->WScreen;
        if (args[6]) {
            WORD mx, my, ix, iy;
            ULONG il = LockIBase(0);
            int ok = findmenu(w, (char *)args[6], &mx, &my, &ix, &iy);
            UnlockIBase(il);
            if (!ok) { Printf("click: no menu item '%s' in '%s'\n", args[6], args[0]); rc = 10; goto out; }
            pp->iepp_Position.X = mx; pp->iepp_Position.Y = my;
            send(IECLASS_NEWPOINTERPOS, IESUBCLASS_PIXEL, IECODE_NOBUTTON, 0, pp);
            Delay(3);
            send(IECLASS_RAWMOUSE, 0, IECODE_RBUTTON, IEQUALIFIER_RBUTTON | IEQUALIFIER_RELATIVEMOUSE, NULL);
            Delay(10);
            pp->iepp_Position.X = ix; pp->iepp_Position.Y = iy;
            send(IECLASS_NEWPOINTERPOS, IESUBCLASS_PIXEL, IECODE_NOBUTTON, IEQUALIFIER_RBUTTON, pp);
            Delay(10);
            send(IECLASS_RAWMOUSE, 0, IECODE_RBUTTON | IECODE_UP_PREFIX, IEQUALIFIER_RELATIVEMOUSE, NULL);
            Printf("click: menu '%s' in '%s' (title %ld,%ld item %ld,%ld)\n", args[6], args[0], (LONG)mx, (LONG)my,
                   (LONG)ix, (LONG)iy);
            rc = 0;
            goto out;
        }
        gbox(w, g, &x, &y, &wd, &ht);
        pp->iepp_Screen = w->WScreen;
        pp->iepp_Position.X = w->LeftEdge + x + wd / 2;
        pp->iepp_Position.Y = w->TopEdge + y + ht / 2;
        send(IECLASS_NEWPOINTERPOS, IESUBCLASS_PIXEL, IECODE_NOBUTTON, 0, pp);
        Delay(3);
        send(IECLASS_RAWMOUSE, 0, b, q | IEQUALIFIER_RELATIVEMOUSE, NULL); /* relative, 0/0: no pointer jump */
        Delay(5);
        send(IECLASS_RAWMOUSE, 0, b | IECODE_UP_PREFIX, IEQUALIFIER_RELATIVEMOUSE, NULL);
        Printf("click: '%s' in '%s' at %ld,%ld\n", args[1], args[0], (LONG)pp->iepp_Position.X,
               (LONG)pp->iepp_Position.Y);
    }
    else
        Printf("click: window '%s' found and activated\n", w->Title ? (char *)w->Title : "");
    rc = 0;
out:
    if (io && io->io_Device) CloseDevice((struct IORequest *)io);
    if (io) DeleteIORequest((struct IORequest *)io);
    if (port) DeleteMsgPort(port);
    if (ev) FreeVec(ev);
    FreeArgs(rda);
    return rc;
}
