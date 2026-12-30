#ifndef CLIB_XFDMASTER_PROTOS_H
#define CLIB_XFDMASTER_PROTOS_H

/* xfdmaster.library: prototypes of the functions that Directory Opus calls. Written for this project (GPL). */

#include <exec/types.h>
#include <libraries/xfdmaster.h>

APTR xfdAllocObject(ULONG type);
void xfdFreeObject(APTR object);
BOOL xfdRecogBuffer(struct xfdBufferInfo *info);
BOOL xfdDecrunchBuffer(struct xfdBufferInfo *info);

#endif
