/* testfill.h - only for tests (-DRA_TESTFILL=low,high,high,high): a pattern as the background of the windows */
#include <graphics/gfxmacros.h>
struct TestFillMsg { struct Layer *layer; struct Rectangle r; LONG ox, oy; };
static UWORD tf_pat[8] = { 0x8811, 0x2288, 0x4422, 0x1144, 0x8a11, 0x2280, 0x0422, 0x1154 };
static struct { struct Hook h; int pen[2]; } tf_hook;

static ULONG tf_fill(struct Hook *h __asm("a0"), struct RastPort *rp __asm("a2"), struct TestFillMsg *m __asm("a1"))
{
    struct GfxBase *GfxBase = h->h_Data;
    struct RastPort r = *rp;

    r.Layer = NULL;
    SetAPen(&r, ((int *)(h + 1))[0]);
    SetBPen(&r, ((int *)(h + 1))[1]);
    SetDrMd(&r, JAM2);
    SetAfPt(&r, h->h_SubEntry ? (UWORD *)h->h_SubEntry : 0, 3);
    RectFill(&r, m->r.MinX, m->r.MinY, m->r.MaxX, m->r.MaxY);
    return (0);
}

static struct Hook *ra_testfill(void)
{
    static const int pens[2] = { RA_TESTFILL };

    tf_hook.h.h_Entry = (ULONG (*)())tf_fill;
    tf_hook.h.h_SubEntry = (ULONG (*)())tf_pat;
    tf_hook.h.h_Data = GfxBase;
    tf_hook.pen[0] = pens[0];
    tf_hook.pen[1] = pens[1];
    return (&tf_hook.h);
}
