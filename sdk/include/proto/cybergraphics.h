/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef PROTO_CYBERGRAPHICS_H
#define PROTO_CYBERGRAPHICS_H

#include <clib/cybergraphics_protos.h>

#if defined(_CONST_BASES)
# ifndef __CONSTLIBBASEDECL__
# define __CONSTLIBBASEDECL__ const
# endif /* __CONSTLIBBASEDECL__ */
# ifndef __SEGMENTLIBBASEDECL__
# define __SEGMENTLIBBASEDECL__  __attribute__((__section__(".data")))
# endif /* __SEGMENTLIBBASEDECL__ */
#endif /* _CONST_BASES */
#ifdef __amigaos4__
# include <interfaces/cybergraphics.h>
# ifndef __NOGLOBALIFACE__
   extern struct CyberGfxIFace *ICyberGfx;
# endif /* __NOGLOBALIFACE__*/
#endif /* !__amigaos4__ */
#ifndef __NOLIBBASE__
  extern struct Library *
# ifdef __CONSTLIBBASEDECL__
   __CONSTLIBBASEDECL__
# endif /* __CONSTLIBBASEDECL__ */
  CyberGfxBase
# ifdef __SEGMENTLIBBASEDECL__
 __SEGMENTLIBBASEDECL__
# endif /* __SEGMENTLIBBASEDECL__ */
;
#endif /* !__NOLIBBASE__ */

#ifndef _NO_INLINE
# if defined(__GNUC__)
#  ifdef __AROS__
#   include <defines/cybergraphics.h>
#  else
#   include <inline/cybergraphics.h>
#  endif
# elif defined(__VBCC__)
#  include <inline/cybergraphics_protos.h>
# else
#  include <pragmas/cybergraphics_pragmas.h>
# endif
#endif /* _NO_INLINE */

#endif /* !PROTO_CYBERGRAPHICS_H */
