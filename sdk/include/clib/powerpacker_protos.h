#ifndef CLIB_POWERPACKER_PROTOS_H
#define CLIB_POWERPACKER_PROTOS_H

/* powerpacker.library: prototypes of the functions that Directory Opus calls. Written for this project (GPL). */

#include <exec/types.h>

ULONG ppLoadData(CONST_STRPTR name, ULONG color, ULONG memtype, APTR *buffer, ULONG *length, APTR password);

#endif
