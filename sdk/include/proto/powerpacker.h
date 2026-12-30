/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef PROTO_POWERPACKER_H
#define PROTO_POWERPACKER_H

#include <libraries/powerpacker.h>
#include <clib/powerpacker_protos.h>

#if defined(_CONST_BASES)
# ifndef __CONSTLIBBASEDECL__
# define __CONSTLIBBASEDECL__ const
# endif /* __CONSTLIBBASEDECL__ */
# ifndef __SEGMENTLIBBASEDECL__
# define __SEGMENTLIBBASEDECL__  __attribute__((__section__(".data")))
# endif /* __SEGMENTLIBBASEDECL__ */
#endif /* _CONST_BASES */
#ifdef __amigaos4__
# include <interfaces/powerpacker.h>
# ifndef __NOGLOBALIFACE__
   extern struct PPIFace *IPP;
# endif /* __NOGLOBALIFACE__*/
#endif /* !__amigaos4__ */
#ifndef __NOLIBBASE__
  extern struct Library
# ifdef __CONSTLIBBASEDECL__
   __CONSTLIBBASEDECL__
# endif /* __CONSTLIBBASEDECL__ */
  PPBase
# ifdef __SEGMENTLIBBASEDECL__
 __SEGMENTLIBBASEDECL__
# endif /* __SEGMENTLIBBASEDECL__ */
;
#endif /* !__NOLIBBASE__ */

#ifndef _NO_INLINE
# if defined(__GNUC__)
#  ifdef __AROS__
#   include <defines/powerpacker.h>
#  else
#   include <inline/powerpacker.h>
#  endif
# elif defined(__VBCC__)
#  include <inline/powerpacker_protos.h>
# else
#  include <pragmas/powerpacker_pragmas.h>
# endif
#endif /* _NO_INLINE */

#endif /* !PROTO_POWERPACKER_H */
