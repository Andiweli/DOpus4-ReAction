/* settooltype - write an icon with exactly the given tool types (dev helper)
 *   settooltype FROM/A,TO/A,TT/M
 * FROM: icon to copy (name without .info), TO: new icon name (without .info), TT: tool types ("BOARDTYPE=uaegfx").
 */
#include <exec/types.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>

static const char ver[] = "$VER: settooltype 1.0 (01.12.2026)";
struct Library *IconBase;

int main(void)
{
    LONG args[3] = {0, 0, 0};
    struct RDArgs *rda;
    struct DiskObject *dob;
    int rc = 20;

    if (!(rda = ReadArgs("FROM/A,TO/A,TT/M", args, NULL))) { PrintFault(IoErr(), "settooltype"); return 20; }
    if ((IconBase = OpenLibrary("icon.library", 37))) {
        if ((dob = GetDiskObject((STRPTR)args[0]))) {
            STRPTR *old = dob->do_ToolTypes;
            dob->do_ToolTypes = args[2] ? (STRPTR *)args[2] : NULL;
            if (PutDiskObject((STRPTR)args[1], dob)) rc = 0;
            else PrintFault(IoErr(), (STRPTR)args[1]);
            dob->do_ToolTypes = old;
            FreeDiskObject(dob);
        }
        else PrintFault(IoErr(), (STRPTR)args[0]);
        CloseLibrary(IconBase);
    }
    FreeArgs(rda);
    return rc;
}
