/* modes - list the display modes (ID, size, maximum depth, name) of the display database (dev helper, not part of DOpus)
 *
 *   modes [RTG/S]      RTG: only graphics card modes (P96/CGX IDs from 0x10000000 up; P96 does not set DIPF_IS_FOREIGN)
 */
#include <exec/types.h>
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>

static const char ver[] __attribute__((used)) = "$VER: modes 1.0 (11.12.2026)";

int main(void)
{
    LONG args[1] = {0};
    struct RDArgs *rda;
    ULONG id = INVALID_ID;

    if (!(rda = ReadArgs("RTG/S", args, NULL))) {
        PrintFault(IoErr(), "modes");
        return 20;
    }
    while ((id = NextDisplayInfo(id)) != INVALID_ID) {
        struct DimensionInfo dim;
        struct NameInfo name;
        struct DisplayInfo disp;
        DisplayInfoHandle h = FindDisplayInfo(id);
        if (!h) continue;
        if (!GetDisplayInfoData(h, (UBYTE *)&dim, sizeof(dim), DTAG_DIMS, 0)) continue;
        if (!GetDisplayInfoData(h, (UBYTE *)&disp, sizeof(disp), DTAG_DISP, 0)) continue;
        if (disp.NotAvailable) continue;
        if (!GetDisplayInfoData(h, (UBYTE *)&name, sizeof(name), DTAG_NAME, 0)) name.Name[0] = 0;
        if (args[0] && id < 0x10000000) continue;
        Printf("%08lx %4ldx%-4ld depth %2ld %s '%s'\n", id, (LONG)(dim.Nominal.MaxX - dim.Nominal.MinX + 1),
               (LONG)(dim.Nominal.MaxY - dim.Nominal.MinY + 1), (LONG)dim.MaxDepth,
               id >= 0x10000000 ? "rtg   " : "native", name.Name);
    }
    FreeArgs(rda);
    return 0;
}
