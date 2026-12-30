/*
 * Snow - lets it snow on the screen in front (Directory Opus 4.22, extras/Christmas).   GNU GPL, see GPL-README.txt
 *
 *   Snow SECONDS/N,PLOW/S
 *
 * SECONDS: stop after this time (otherwise any mouse click, any key or Ctrl+C ends it).   PLOW: the plow comes at once.
 *
 * The snow falls in a borderless window as big as the screen that shows a copy of the screen, so nothing
 * of the programs below is changed: when the window closes, the system puts their picture back. SAVED is that
 * copy, also used to wipe flakes and the pile. The pile is one height per column; when it is deep enough a
 * plow crosses the screen, pushes it together and throws it up.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <devices/inputevent.h>
#include <string.h>

const char ver[] = "$VER: Snow 1.0 (12.12.2026)";

#define MAXFLAKES 160
#define PW        56 /* the plow: width, height (with room for its beacon) */
#define PH        30
#define STEP      3  /* pixels per picture it drives */

struct flake {
    long x, y, vx, vy; /* 1/256 pixel */
    short size;        /* 1-3 pixels */
    short ox, oy;      /* where it is drawn, ox = -1: nowhere */
    short thrown;      /* 1 = thrown up by the plow: falls fast */
};

static struct flake flakes[MAXFLAKES];
static struct Window *win;
static struct BitMap *saved, *work;
static struct RastPort workrp;
static UBYTE *pile;
static int W, H, nflakes;
enum { WHITE, ORANGE, DARK, YELLOW, GLASS, NPENS };
static const ULONG rgb[NPENS] = { 0xFFFFFF, 0xF08018, 0x181818, 0xFFE040, 0x90C8F0 };
static LONG pens[NPENS], got[NPENS];

static ULONG seed = 4711;
static int rnd(int n)
{
    seed = seed * 1103515245UL + 12345;
    return ((int)((seed >> 16) & 0x7fff) % n);
}

static void new_flake(struct flake *f, int anywhere)
{
    f->size = 1 + rnd(3);
    f->x = (long)rnd(W) << 8;
    f->y = anywhere ? (long)rnd(H) << 8 : -(long)(rnd(30) + 3) * 256;
    f->vy = 200 + f->size * 130 + rnd(160);
    f->vx = rnd(160) - 80;
    f->thrown = 0;
}

/* The snow of the columns X0..X1 into RP, whose left/top edge is at XO,YO of the screen. */
static void draw_pile(struct RastPort *rp, int x0, int x1, int xo, int yo)
{
    int x, start;

    if (x0 < 0) x0 = 0;
    if (x1 >= W) x1 = W - 1;
    SetAPen(rp, pens[WHITE]);
    for (x = start = x0; x <= x1; x = start) {
        while (start <= x1 && pile[start] == pile[x]) start++;
        if (pile[x]) RectFill(rp, x - xo, H - pile[x] - yo, start - 1 - xo, H - 1 - yo);
    }
}

/* Take flake F off the screen again. */
static void wipe(struct flake *f)
{
    int w = f->size, h = f->size;

    if (f->ox < 0) return;
    if (f->ox + w > W) w = W - f->ox;
    if (f->oy + h > H) h = H - f->oy;
    BltBitMapRastPort(saved, f->ox, f->oy, win->RPort, f->ox, f->oy, w, h, 0xc0);
    if (f->oy + h > H - 60) draw_pile(win->RPort, f->ox, f->ox + w - 1, 0, 0);
    f->ox = -1;
}

/* Flake F has landed in column X: it rolls down to the lowest place nearby, then the pile grows there by N pixels. */
static void settle(int x, int n)
{
    int i;

    for (; n > 0; n--) {
        for (i = 0; i < 40; i++) {
            if (x > 0 && pile[x - 1] < pile[x] && (x == W - 1 || pile[x - 1] <= pile[x + 1]))
                x--;
            else if (x < W - 1 && pile[x + 1] < pile[x])
                x++;
            else
                break;
        }
        if (pile[x] < 50) {
            pile[x]++;
            SetAPen(win->RPort, pens[WHITE]);
            WritePixel(win->RPort, x, H - pile[x]);
        }
        x += rnd(7) - 3;
        if (x < 0) x = 0;
        if (x >= W) x = W - 1;
    }
}

static void box(int pen, int dir, int x0, int y0, int x1, int y1)
{
    if (dir < 0) { /* driving to the left: mirrored */
        int t = PW - 1 - x0;
        x0 = PW - 1 - x1;
        x1 = t;
    }
    SetAPen(&workrp, pens[pen]);
    RectFill(&workrp, x0 + STEP, y0, x1 + STEP, y1);
}

/* Draw the plow with its left edge at PX (it may be partly outside) into WORK and bring it to the screen in one go. */
static void draw_plow(int px, int dir, int tick)
{
    int x0 = px - STEP, w = PW + 2 * STEP, y = H - PH, sx = 0, i, b = (tick >> 3) & 1;

    if (x0 < 0) sx = -x0;
    if (x0 + w > W) w = W - x0;
    if (w <= sx) return;
    BltBitMap(saved, x0 + sx, y, work, sx, 0, w - sx, PH, 0xc0, 0xff, NULL);
    for (i = x0 + sx; i < x0 + w; i++)
        if (pile[i]) {
            int h = pile[i] > PH ? PH : pile[i];
            SetAPen(&workrp, pens[WHITE]);
            RectFill(&workrp, i - x0, PH - h, i - x0, PH - 1);
        }
    box(ORANGE, dir, 0, 12, 24, 24);                  /* the load: sand */
    box(YELLOW, dir, 2, 10, 22, 12);
    box(DARK, dir, 0, 24, 46, 25);                    /* frame */
    box(ORANGE, dir, 27, 6, 40, 24);                  /* cab */
    box(GLASS, dir, 32, 8, 39, 14);
    box(ORANGE, dir, 40, 15, 45, 24);                 /* bonnet */
    box(b ? YELLOW : DARK, dir, 31, 3, 35, 5);        /* the flashing light on the roof, with rays when it is on */
    if (b) {
        box(YELLOW, dir, 33, 0, 33, 1);
        box(YELLOW, dir, 28, 4, 29, 4);
        box(YELLOW, dir, 37, 4, 38, 4);
        box(YELLOW, dir, 29, 1, 30, 1);
        box(YELLOW, dir, 36, 1, 37, 1);
    }
    box(YELLOW, dir, 44, 17, 45, 18);                 /* head light */
    for (i = 0; i < 3; i++) {                         /* wheels */
        static const UBYTE wx[3] = { 3, 14, 35 };
        box(DARK, dir, wx[i] + 1, 22, wx[i] + 6, 29);
        box(DARK, dir, wx[i], 23, wx[i] + 7, 28);
        box(WHITE, dir, wx[i] + 3, 25, wx[i] + 4, 26);
    }
    box(DARK, dir, 46, 22, 49, 23);                   /* arm and blade */
    for (i = 0; i < 14; i++) {
        int bend = i > 9 ? i - 9 : (i < 4 ? 4 - i : 0);
        box(DARK, dir, 49 + bend, 16 + i, 51 + bend, 16 + i);
    }
    BltBitMapRastPort(work, sx, 0, win->RPort, x0 + sx, y, w - sx, PH, 0xc0);
}

/* One step of the plow: the blade takes the snow of the columns it reaches; some is pushed along, some thrown up. */
static void plow_snow(int px, int dir)
{
    int blade = dir > 0 ? px + PW - 4 : px + 3, i, x, snow = 0;

    for (i = 0; i < STEP + 8; i++) {
        x = blade - i * dir;
        if (x >= 0 && x < W && pile[x]) {
            snow += pile[x];
            BltBitMapRastPort(saved, x, H - pile[x], win->RPort, x, H - pile[x], 1, pile[x], 0xc0);
            pile[x] = 0;
        }
    }
    if (blade < 0 || blade >= W || !snow) return;
    for (i = 1; i < 14 && snow > 12; i++) { /* the heap in front of the blade */
        x = blade + i * dir;
        if (x >= 0 && x < W && pile[x] < 24 - i) {
            pile[x]++;
            snow--;
            SetAPen(win->RPort, pens[WHITE]);
            WritePixel(win->RPort, x, H - pile[x]);
        }
    }
    for (i = 0, x = 0; i < nflakes && x < 3; i++)
        if (!flakes[i].thrown && rnd(8) == 0) { /* borrow falling flakes as spray */
            struct flake *f = &flakes[i];
            wipe(f);
            f->x = (long)blade << 8;
            f->y = (long)(H - 14) << 8;
            f->vx = dir * (300 + rnd(900));
            f->vy = -(500 + rnd(900));
            f->size = 2 + rnd(2);
            f->thrown = 1;
            x++;
        }
}

/*
 * Few colours (the 4-colour Workbench: grey, black, white, blue): orange and yellow come out as the background grey and the
 * plow cannot be seen, only its light when it is off. A colour that has the pen of the background (0) or of a part it must be
 * told apart from takes the nearest pen that is none of these. Pens the screen has to spare are never changed.
 */
static void distinct_pens(struct ColorMap *cm, int count)
{
    static const UBYTE avoid[3][3] = { { ORANGE, WHITE, DARK }, { YELLOW, DARK, ORANGE }, { GLASS, ORANGE, ORANGE } };
    ULONG c[3];
    int k, p, best;
    long d, bestd;

    if (count > 256) count = 256;
    for (k = 0; k < 3; k++) {
        int i = avoid[k][0], a = pens[avoid[k][1]], b = pens[avoid[k][2]];

        if (pens[i] != 0 && pens[i] != a && pens[i] != b) continue;
        for (best = -1, bestd = 0, p = 1; p < count; p++) {
            if (p == a || p == b) continue;
            GetRGB32(cm, p, 1, c);
            d = ((long)(c[0] >> 24) - (long)(rgb[i] >> 16)) * ((long)(c[0] >> 24) - (long)(rgb[i] >> 16)) +
                ((long)(c[1] >> 24) - (long)((rgb[i] >> 8) & 255)) * ((long)(c[1] >> 24) - (long)((rgb[i] >> 8) & 255)) +
                ((long)(c[2] >> 24) - (long)(rgb[i] & 255)) * ((long)(c[2] >> 24) - (long)(rgb[i] & 255));
            if (best < 0 || d < bestd) best = p, bestd = d;
        }
        if (best >= 0) pens[i] = best;
    }
}

/* Open the window over the screen in front. Returns an error text or NULL. */
static const char *open_all(void)
{
    struct Screen *s;
    struct List *l;
    struct PubScreenNode *n;
    char name[MAXPUBSCREENNAME + 2];
    struct ColorMap *cm;
    int i, pub = 0, depth;

    name[0] = 0;
    Forbid();
    s = IntuitionBase->FirstScreen;
    Permit();
    if ((l = LockPubScreenList())) { /* a public screen gets locked until our window is open */
        for (n = (struct PubScreenNode *)l->lh_Head; n->psn_Node.ln_Succ; n = (struct PubScreenNode *)n->psn_Node.ln_Succ)
            if (n->psn_Screen == s) strcpy(name, n->psn_Node.ln_Name);
        UnlockPubScreenList();
        if (name[0] && LockPubScreen(name)) pub = 1;
    }
    W = s->Width;
    H = s->Height;
    depth = GetBitMapAttr(s->RastPort.BitMap, BMA_DEPTH);
    if ((pile = AllocVec(W, MEMF_ANY | MEMF_CLEAR)) && (saved = AllocBitMap(W, H, depth, BMF_MINPLANES, s->RastPort.BitMap)) &&
        (work = AllocBitMap(PW + 2 * STEP + 16, PH, depth, BMF_MINPLANES, s->RastPort.BitMap))) {
        BltBitMap(s->RastPort.BitMap, 0, 0, saved, 0, 0, W, H, 0xc0, 0xff, NULL);
        WaitBlit();
        InitRastPort(&workrp);
        workrp.BitMap = work;
        win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)s, WA_Left, 0, WA_Top, 0, WA_Width, W, WA_Height, H, WA_Borderless,
                             TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_SmartRefresh, TRUE, WA_NoCareRefresh, TRUE,
                             WA_BackFill, (ULONG)LAYERS_NOBACKFILL, WA_IDCMP,
                             IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW, TAG_DONE);
    }
    if (pub) UnlockPubScreen(name, NULL);
    if (!win) return ("not enough memory");
    BltBitMapRastPort(saved, 0, 0, win->RPort, 0, 0, W, H, 0xc0); /* the system may have cleared the window all the same */
    cm = s->ViewPort.ColorMap;
    for (i = 0; i < NPENS; i++) {
        ULONG r = (rgb[i] >> 16) * 0x01010101, g = ((rgb[i] >> 8) & 255) * 0x01010101, b = (rgb[i] & 255) * 0x01010101;
        got[i] = pens[i] = ObtainBestPen(cm, r, g, b, OBP_Precision, PRECISION_GUI, OBP_FailIfBad, TRUE, TAG_DONE);
        if (pens[i] < 0) pens[i] = FindColor(cm, r, g, b, -1);
    }
    distinct_pens(cm, 1 << depth);
    return (NULL);
}

static void close_all(void)
{
    int i;

    if (win) {
        for (i = 0; i < NPENS; i++)
            if (got[i] >= 0) ReleasePen(win->WScreen->ViewPort.ColorMap, got[i]);
        /* the picture from before: for what is below and does not redraw itself */
        BltBitMapRastPort(saved, 0, 0, win->RPort, 0, 0, W, H, 0xc0);
        CloseWindow(win);
    }
    WaitBlit();
    if (work) FreeBitMap(work);
    if (saved) FreeBitMap(saved);
    if (pile) FreeVec(pile);
}

static void snow(long seconds, int plownow)
{
    struct IntuiMessage *msg;
    struct DateStamp ds;
    long start, now, last; /* seconds; LAST = when the plow was here */
    int i, x, y, tick = 0, plow = 0, dir = 1, px = 0, full = H / 24, quit = 0;
    ULONG sum;

    if (full < 9) full = 9;
    if (full > 16) full = 16;
    DateStamp(&ds);
    seed += ds.ds_Minute * 3000 + ds.ds_Tick;
    start = last = ds.ds_Minute * 60 + ds.ds_Tick / 50;
    nflakes = (long)W * H / 2600;
    if (nflakes < 50) nflakes = 50;
    if (nflakes > MAXFLAKES) nflakes = MAXFLAKES;
    for (i = 0; i < nflakes; i++) {
        new_flake(&flakes[i], 0);
        flakes[i].y = -(long)rnd(H) * 256; /* it starts slowly */
        flakes[i].ox = -1;
    }
    while (!quit) {
        Delay(2);
        tick++;
        if (CheckSignal(SIGBREAKF_CTRL_C)) quit = 1;
        while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort))) {
            if (msg->Class == IDCMP_INACTIVEWINDOW || (msg->Class == IDCMP_RAWKEY && !(msg->Code & IECODE_UP_PREFIX)) ||
                (msg->Class == IDCMP_MOUSEBUTTONS && (msg->Code == SELECTDOWN || msg->Code == MENUDOWN)))
                quit = 1;
            ReplyMsg((struct Message *)msg);
        }
        DateStamp(&ds);
        now = ds.ds_Minute * 60 + ds.ds_Tick / 50;
        if (now < start) { /* midnight */
            start -= 24 * 3600;
            last -= 24 * 3600;
        }
        if (seconds && now - start >= seconds) quit = 1;
        for (i = 0; i < nflakes; i++) wipe(&flakes[i]);

        if (plow) {
            px += dir * STEP;
            plow_snow(px, dir);
            draw_plow(px, dir, tick);
            if (px > W + PW || px < -2 * PW) {
                plow = 0;
                dir = -dir;
                last = now;
            }
        }
        else if ((tick & 31) == 0) {
            for (sum = 0, i = 0; i < W; i++) sum += pile[i];
            /* deep enough, or it is time again */
            if (sum > (ULONG)W * full || ((plownow || now - last >= 40) && sum > W)) {
                plow = 1;
                plownow = 0;
                px = dir > 0 ? -PW : W;
            }
        }

        SetAPen(win->RPort, pens[WHITE]);
        for (i = 0; i < nflakes; i++) {
            struct flake *f = &flakes[i];

            if (f->thrown)
                f->vy += 45;
            else if (rnd(12) == 0)
                f->vx += rnd(81) - 40 - f->vx / 8;
            f->x += f->vx;
            f->y += f->vy;
            if (f->thrown && (f->x < 0 || f->x >= (long)W << 8)) new_flake(f, 0);
            if (f->x < 0) f->x += (long)W << 8;
            if (f->x >= (long)W << 8) f->x -= (long)W << 8;
            x = f->x >> 8;
            y = f->y >> 8;
            if (y < 0) {
                if (f->thrown && f->vy < 0) f->vy = 0;
                continue;
            }
            if (y + f->size >= H - pile[x]) {
                settle(x, f->thrown ? 3 : f->size * W / 90); /* what the plow threw was counted already */
                SetAPen(win->RPort, pens[WHITE]);
                new_flake(f, 0);
                continue;
            }
            RectFill(win->RPort, x, y, x + f->size > W ? W - 1 : x + f->size - 1, y + f->size - 1);
            f->ox = x;
            f->oy = y;
        }
    }
}

int main(int argc, char **argv)
{
    LONG args[2] = { 0, 0 };
    struct RDArgs *rda = NULL;
    const char *err;

    if (argc && !(rda = ReadArgs("SECONDS/N,PLOW/S", args, NULL))) {
        PrintFault(IoErr(), "Snow");
        return (10);
    }
    if (!(err = open_all())) snow(args[0] ? *(LONG *)args[0] : 0, args[1] != 0);
    close_all();
    if (err && argc) Printf("Snow: %s\n", (LONG)err);
    if (rda) FreeArgs(rda);
    return (err ? 10 : 0);
}
