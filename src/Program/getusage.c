/*
 * getusage.c - CPU usage for the clock bar, without sysinfo.library
 *
 * exec counts how often the scheduler found nothing to do (IdleCount) and how often it switched tasks
 * (DispCount). The share of dispatches among both since the last call is a rough "CPU busy" percentage.
 */

#include <proto/exec.h>
#include <exec/execbase.h>


static ULONG oldidle, olddisp;

/* CPU usage in percent since the previous call. */
int getusage(void)
{
    LONG idlediff, dispdiff;

    idlediff = SysBase->IdleCount - oldidle;
    dispdiff = SysBase->DispCount - olddisp;

    oldidle = SysBase->IdleCount;
    olddisp = SysBase->DispCount;

    return ((idlediff + dispdiff) ? (dispdiff * 100 / (idlediff + dispdiff)) : 100);
}
