/* scrgrab - dump an Intuition screen to a file (dev helper, not part of DOpus)
 *
 *   scrgrab FILE/A,TITLE,LIST/S
 *
 * TITLE: substring of the screen's title (Title or DefaultTitle); default = front screen.
 * LIST:  only print the screens.
 * Output "SGRB" format, read on the host by tools/scrgrab/sgrb2png.py:
 *   "SGRB" u16 width, u16 height, u16 depth (big endian),
 *   (1<<depth) * RGB bytes, width*height chunky pen bytes.
 * Works for planar (OCS/ECS/AGA) and <=8 bit RTG screens via ReadPixelLine8.
 */
#include <exec/types.h>
#include <intuition/intuitionbase.h>
#include <graphics/gfx.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <string.h>

static const char ver[] = "$VER: scrgrab 1.1 (01.12.2026)";

static int contains(const char *s, const char *sub)
{
    int n;
    if (!s) return 0;
    n = strlen(sub);
    for (; *s; s++) {
        int i;
        for (i = 0; i < n && s[i]; i++)
            if ((s[i] | 0x20) != (sub[i] | 0x20)) break;
        if (i == n) return 1;
    }
    return 0;
}

static void put16(UBYTE *p, UWORD v) { p[0] = v >> 8; p[1] = v; }

int main(void)
{
    LONG args[3] = {0, 0, 0};
    struct RDArgs *rda;
    struct Screen *scr;
    ULONG ilock;
    int rc = 20;

    if (!(rda = ReadArgs("FILE/A,TITLE,LIST/S", args, NULL))) {
        PrintFault(IoErr(), "scrgrab");
        return 20;
    }
    ilock = LockIBase(0);
    if (args[2]) {
        for (scr = IntuitionBase->FirstScreen; scr; scr = scr->NextScreen)
            Printf("%08lx %ldx%ldx%ld mode %08lx '%s' / '%s'\n", (ULONG)scr, (LONG)scr->Width, (LONG)scr->Height,
                   GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH), GetVPModeID(&scr->ViewPort),
                   scr->Title ? (char *)scr->Title : "", scr->DefaultTitle ? (char *)scr->DefaultTitle : "");
        UnlockIBase(ilock);
        FreeArgs(rda);
        return 0;
    }
    for (scr = IntuitionBase->FirstScreen; scr; scr = scr->NextScreen)
        if (!args[1] || contains((char *)scr->Title, (char *)args[1]) || contains((char *)scr->DefaultTitle, (char *)args[1]))
            break;
    if (!scr) {
        UnlockIBase(ilock);
        PutStr("scrgrab: no such screen\n");
        FreeArgs(rda);
        return 10;
    }
    {
        WORD w = scr->Width, h = scr->Height;
        ULONG depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
        ULONG ncol, i, *rgb = NULL;
        UBYTE *line = NULL, hdr[10];
        struct BitMap *tbm = NULL;
        struct RastPort trp;
        BPTR fh = 0;

        if (depth > 8) { PutStr("scrgrab: >8 bit screens not supported\n"); goto out; }
        ncol = 1UL << depth;
        rgb = AllocVec(ncol * 3 * 4 + 4, MEMF_ANY);
        line = AllocVec(((w + 15) & ~15) + 16, MEMF_ANY);
        tbm = AllocBitMap(((w + 15) & ~15), 1, depth, 0, scr->RastPort.BitMap);
        if (!rgb || !line || !tbm) { PutStr("scrgrab: no memory\n"); goto out; }
        if (!(fh = Open((STRPTR)args[0], MODE_NEWFILE))) { PrintFault(IoErr(), (STRPTR)args[0]); goto out; }
        InitRastPort(&trp);
        trp.BitMap = tbm;
        GetRGB32(scr->ViewPort.ColorMap, 0, ncol, rgb);
        memcpy(hdr, "SGRB", 4);
        put16(hdr + 4, w); put16(hdr + 6, h); put16(hdr + 8, depth);
        Write(fh, hdr, 10);
        for (i = 0; i < ncol * 3; i++) { UBYTE c = rgb[i] >> 24; Write(fh, &c, 1); }
        for (i = 0; i < (ULONG)h; i++) {
            ReadPixelLine8(&scr->RastPort, 0, i, w, line, &trp);
            if (Write(fh, line, w) != w) { PrintFault(IoErr(), "scrgrab"); goto out; }
        }
        Printf("scrgrab: %ldx%ldx%ld '%s' -> %s\n", (LONG)w, (LONG)h, depth,
               scr->Title ? (char *)scr->Title : "", (char *)args[0]);
        rc = 0;
    out:
        UnlockIBase(ilock);
        if (fh) Close(fh);
        if (tbm) { WaitBlit(); FreeBitMap(tbm); }
        if (line) FreeVec(line);
        if (rgb) FreeVec(rgb);
    }
    FreeArgs(rda);
    return rc;
}
