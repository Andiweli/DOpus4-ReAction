/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef _INLINE_POWERPACKER_H
#define _INLINE_POWERPACKER_H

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

#ifndef POWERPACKER_BASE_NAME
#define POWERPACKER_BASE_NAME PPBase
#endif /* !POWERPACKER_BASE_NAME */

#define ppLoadData(___filename, ___col, ___memtype, ___bufferptr, ___lenptr, ___passwdfunc) \
      LP6(0x1e, ULONG, ppLoadData , CONST_STRPTR, ___filename, a0, ULONG, ___col, d0, ULONG, ___memtype, d1, APTR *, ___bufferptr, a1, ULONG *, ___lenptr, a2, APTR, ___passwdfunc, a3,\
      , POWERPACKER_BASE_NAME)

#endif /* !_INLINE_POWERPACKER_H */
