/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef _INLINE_XFDMASTER_H
#define _INLINE_XFDMASTER_H

#ifndef _SFDC_VARARG_DEFINED
#define _SFDC_VARARG_DEFINED
#ifdef __HAVE_IPTR_ATTR__
typedef APTR _sfdc_vararg __attribute__((iptr));
#else
typedef ULONG _sfdc_vararg;
#endif /* __HAVE_IPTR_ATTR__ */
#endif /* _SFDC_VARARG_DEFINED */

#ifndef __INLINE_MACROS_H
#include <inline/macros.h>
#endif /* !__INLINE_MACROS_H */

#ifndef XFDMASTER_BASE_NAME
#define XFDMASTER_BASE_NAME xfdMasterBase
#endif /* !XFDMASTER_BASE_NAME */

#define xfdAllocBufferInfo() \
      LP0(0x1e, struct xfdBufferInfo *, xfdAllocBufferInfo ,\
      , XFDMASTER_BASE_NAME)

#define xfdFreeBufferInfo(___bufferinfo) \
      LP1NR(0x24, xfdFreeBufferInfo , struct xfdBufferInfo *, ___bufferinfo, a1,\
      , XFDMASTER_BASE_NAME)

#define xfdAllocSegmentInfo() \
      LP0(0x2a, struct xfdSegmentInfo *, xfdAllocSegmentInfo ,\
      , XFDMASTER_BASE_NAME)

#define xfdFreeSegmentInfo(___segmentinfo) \
      LP1NR(0x30, xfdFreeSegmentInfo , struct xfdSegmentInfo *, ___segmentinfo, a1,\
      , XFDMASTER_BASE_NAME)

#define xfdRecogBuffer(___bufferinfo) \
      LP1(0x36, BOOL, xfdRecogBuffer , struct xfdBufferInfo *, ___bufferinfo, a0,\
      , XFDMASTER_BASE_NAME)

#define xfdDecrunchBuffer(___bufferinfo) \
      LP1(0x3c, BOOL, xfdDecrunchBuffer , struct xfdBufferInfo *, ___bufferinfo, a0,\
      , XFDMASTER_BASE_NAME)

#define xfdRecogSegment(___segmentinfo) \
      LP1(0x42, BOOL, xfdRecogSegment , struct xfdSegmentInfo *, ___segmentinfo, a0,\
      , XFDMASTER_BASE_NAME)

#define xfdDecrunchSegment(___segmentinfo) \
      LP1(0x48, BOOL, xfdDecrunchSegment , struct xfdSegmentInfo *, ___segmentinfo, a0,\
      , XFDMASTER_BASE_NAME)

#define xfdGetErrorText(___error) \
      LP1(0x4e, CONST_STRPTR, xfdGetErrorText , ULONG, ___error, d0,\
      , XFDMASTER_BASE_NAME)

#define xfdTestHunkStructure(___buffer, ___length) \
      LP2(0x54, BOOL, xfdTestHunkStructure , APTR, ___buffer, a0, ULONG, ___length, d0,\
      , XFDMASTER_BASE_NAME)

#define xfdTestHunkStructureNew(___buffer, ___length) \
      LP2(0x5a, UWORD, xfdTestHunkStructureNew , APTR, ___buffer, a0, ULONG, ___length, d0,\
      , XFDMASTER_BASE_NAME)

#define xfdRelocate(___buffer, ___length, ___result, ___mode) \
      LP4(0x60, UWORD, xfdRelocate , APTR, ___buffer, a0, ULONG, ___length, d0, ULONG *, ___result, a1, ULONG, ___mode, d1,\
      , XFDMASTER_BASE_NAME)

#define xfdTestHunkStructureFlags(___buffer, ___length, ___flags) \
      LP3(0x66, UWORD, xfdTestHunkStructureFlags , APTR, ___buffer, a0, ULONG, ___length, d0, ULONG, ___flags, d1,\
      , XFDMASTER_BASE_NAME)

#define xfdStripHunks(___buffer, ___length, ___result, ___flags) \
      LP4(0x6c, UWORD, xfdStripHunks , APTR, ___buffer, a0, ULONG, ___length, d0, ULONG *, ___result, a1, ULONG, ___flags, d1,\
      , XFDMASTER_BASE_NAME)

#define xfdAllocObject(___objecttype) \
      LP1(0x72, APTR, xfdAllocObject , ULONG, ___objecttype, d0,\
      , XFDMASTER_BASE_NAME)

#define xfdFreeObject(___object) \
      LP1NR(0x78, xfdFreeObject , APTR, ___object, a1,\
      , XFDMASTER_BASE_NAME)

#define xfdRecogLinker(___linkerinfo) \
      LP1(0x7e, BOOL, xfdRecogLinker , struct xfdLinkerInfo *, ___linkerinfo, a0,\
      , XFDMASTER_BASE_NAME)

#define xfdUnlink(___linkerinfo) \
      LP1(0x84, BOOL, xfdUnlink , struct xfdLinkerInfo *, ___linkerinfo, a0,\
      , XFDMASTER_BASE_NAME)

#define xfdScanData(___buffer, ___length, ___result, ___flags, ___scanhook) \
      LP5(0x8a, UWORD, xfdScanData , APTR, ___buffer, a0, ULONG, ___length, d0, ULONG *, ___result, a1, ULONG, ___flags, d1, struct xfdScanHook *, ___scanhook, a2,\
      , XFDMASTER_BASE_NAME)

#define xfdFreeScanList(___scannode) \
      LP1NR(0x90, xfdFreeScanList , struct xfdScanNode *, ___scannode, a1,\
      , XFDMASTER_BASE_NAME)

#define xfdObjectType(___object) \
      LP1(0x96, ULONG, xfdObjectType , APTR, ___object, a1,\
      , XFDMASTER_BASE_NAME)

#define xfdInitScanHook(___entry, ___data) \
      LP2FP(0x9c, struct xfdScanHook *, xfdInitScanHook , __fpt, ___entry, a0, APTR, ___data, a1,\
      , XFDMASTER_BASE_NAME, BOOL (*__fpt)())

#endif /* !_INLINE_XFDMASTER_H */
