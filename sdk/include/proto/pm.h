/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef PROTO_POPUPMENU_H
#define PROTO_POPUPMENU_H

#include <clib/popupmenu_protos.h>

#if defined(_CONST_BASES)
# ifndef __CONSTLIBBASEDECL__
# define __CONSTLIBBASEDECL__ const
# endif /* __CONSTLIBBASEDECL__ */
# ifndef __SEGMENTLIBBASEDECL__
# define __SEGMENTLIBBASEDECL__  __attribute__((__section__(".data")))
# endif /* __SEGMENTLIBBASEDECL__ */
#endif /* _CONST_BASES */
#ifdef __amigaos4__
# include <interfaces/popupmenu.h>
# ifndef __NOGLOBALIFACE__
   extern struct PopupMenuIFace *IPopupMenu;
# endif /* __NOGLOBALIFACE__*/
#endif /* !__amigaos4__ */
#ifndef __NOLIBBASE__
  extern struct Library *
# ifdef __CONSTLIBBASEDECL__
   __CONSTLIBBASEDECL__
# endif /* __CONSTLIBBASEDECL__ */
  PopupMenuBase
# ifdef __SEGMENTLIBBASEDECL__
 __SEGMENTLIBBASEDECL__
# endif /* __SEGMENTLIBBASEDECL__ */
;
#endif /* !__NOLIBBASE__ */

#ifndef _NO_INLINE
# if defined(__GNUC__)
#  ifdef __AROS__
#   include <defines/popupmenu.h>
#  else
#   include <inline/popupmenu.h>
#  endif
# elif defined(__VBCC__)
#  include <inline/popupmenu_protos.h>
# else
#  include <pragmas/popupmenu_pragmas.h>
# endif
#endif /* _NO_INLINE */

#endif /* !PROTO_POPUPMENU_H */
