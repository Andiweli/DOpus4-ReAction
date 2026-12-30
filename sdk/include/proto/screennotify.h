/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef PROTO_SCREENNOTIFY_H
#define PROTO_SCREENNOTIFY_H

#include <clib/screennotify_protos.h>

#if defined(_CONST_BASES)
# ifndef __CONSTLIBBASEDECL__
# define __CONSTLIBBASEDECL__ const
# endif /* __CONSTLIBBASEDECL__ */
# ifndef __SEGMENTLIBBASEDECL__
# define __SEGMENTLIBBASEDECL__  __attribute__((__section__(".data")))
# endif /* __SEGMENTLIBBASEDECL__ */
#endif /* _CONST_BASES */
#ifdef __amigaos4__
# include <interfaces/screennotify.h>
# ifndef __NOGLOBALIFACE__
   extern struct ScreenNotifyIFace *IScreenNotify;
# endif /* __NOGLOBALIFACE__*/
#endif /* !__amigaos4__ */
#ifndef __NOLIBBASE__
  extern struct Library *
# ifdef __CONSTLIBBASEDECL__
   __CONSTLIBBASEDECL__
# endif /* __CONSTLIBBASEDECL__ */
  ScreenNotifyBase
# ifdef __SEGMENTLIBBASEDECL__
 __SEGMENTLIBBASEDECL__
# endif /* __SEGMENTLIBBASEDECL__ */
;
#endif /* !__NOLIBBASE__ */

#ifndef _NO_INLINE
# if defined(__GNUC__)
#  ifdef __AROS__
#   include <defines/screennotify.h>
#  else
#   include <inline/screennotify.h>
#  endif
# elif defined(__VBCC__)
#  include <inline/screennotify_protos.h>
# else
#  include <pragmas/screennotify_pragmas.h>
# endif
#endif /* _NO_INLINE */

#endif /* !PROTO_SCREENNOTIFY_H */
