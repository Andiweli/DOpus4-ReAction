#ifndef CLIB_CYBERGRAPHICS_PROTOS_H
#define CLIB_CYBERGRAPHICS_PROTOS_H

/* cybergraphics.library: prototypes of the functions that Directory Opus calls. Written for this project (GPL). */

#include <exec/types.h>

BOOL IsCyberModeID(ULONG id);
ULONG GetCyberIDAttr(ULONG attr, ULONG id);

#endif
