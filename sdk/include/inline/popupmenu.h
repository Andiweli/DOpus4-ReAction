/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef _INLINE_POPUPMENU_H
#define _INLINE_POPUPMENU_H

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

/* The varargs wrappers below pass the ADDRESS of their first tag and rely on the remaining tags following it on the
   stack.  That only holds for a real call: if gcc inlines them (it may, they never use va_start) only the first tag is
   stored and the library reads stack garbage as the rest of the tag list.  noipa/noinline keeps them real calls - the
   same rule as AMIGA_VA_WRAPPER_ATTR in the toolchain's NDK headers.  (Fixed in 4.21: before, the lister pop-up menu
   was built from garbage tags and PM_FreePopupMenu() crashed at quit, "Memory header not located" on OS 3.2.) */
#ifndef PM_VA_WRAPPER
#define PM_VA_WRAPPER static __inline__ __stdargs __attribute__((unused, noipa, noinline))
#endif

#ifndef POPUPMENU_BASE_NAME
#define POPUPMENU_BASE_NAME PopupMenuBase
#endif /* !POPUPMENU_BASE_NAME */

#define PM_MakeMenuA(___tags) \
      LP1(0x1e, struct PopupMenu *, PM_MakeMenuA , struct TagItem *, ___tags, a1,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER struct PopupMenu * PM_MakeMenu(ULONG tag1, ...) { return PM_MakeMenuA((struct TagItem *)&tag1); }

#define PM_MakeItemA(___tags) \
      LP1(0x24, struct PopupMenu *, PM_MakeItemA , struct TagItem *, ___tags, a1,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER struct PopupMenu * PM_MakeItem(ULONG tag1, ...) { return PM_MakeItemA((struct TagItem *)&tag1); }

#define PM_FreePopupMenu(___menu) \
      LP1NR(0x2a, PM_FreePopupMenu , struct PopupMenu *, ___menu, a1,\
      , POPUPMENU_BASE_NAME)

#define PM_OpenPopupMenuA(___wnd, ___tags) \
      LP2(0x30, ULONG, PM_OpenPopupMenuA , struct Window *, ___wnd, a1, struct TagItem *, ___tags, a2,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER ULONG PM_OpenPopupMenu(struct Window *wnd, ULONG tag1, ...) { return PM_OpenPopupMenuA(wnd, (struct TagItem *)&tag1); }

#define PM_MakeIDListA(___tags) \
      LP1(0x36, struct PM_IDLst *, PM_MakeIDListA , struct TagItem *, ___tags, a1,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER struct PM_IDLst * PM_MakeIDList(ULONG tag1, ...) { return PM_MakeIDListA((struct TagItem *)&tag1); }

#define PM_ItemChecked(___pm, ___id) \
      LP2(0x3c, BOOL, PM_ItemChecked , struct PopupMenu *, ___pm, a1, ULONG, ___id, d1,\
      , POPUPMENU_BASE_NAME)

#define PM_GetItemAttrsA(___item, ___tags) \
      LP2(0x42, LONG, PM_GetItemAttrsA , struct PopupMenu *, ___item, a2, struct TagItem *, ___tags, a1,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER LONG PM_GetItemAttrs(struct PopupMenu *item, ULONG tag1, ...) { return PM_GetItemAttrsA(item, (struct TagItem *)&tag1); }

#define PM_SetItemAttrsA(___item, ___tags) \
      LP2(0x48, LONG, PM_SetItemAttrsA , struct PopupMenu *, ___item, a2, struct TagItem *, ___tags, a1,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER LONG PM_SetItemAttrs(struct PopupMenu *item, ULONG tag1, ...) { return PM_SetItemAttrsA(item, (struct TagItem *)&tag1); }

#define PM_FindItem(___menu, ___id) \
      LP2(0x4e, struct PopupMenu *, PM_FindItem , struct PopupMenu *, ___menu, a1, ULONG, ___id, d1,\
      , POPUPMENU_BASE_NAME)

#define PM_AlterState(___menu, ___idlst, ___action) \
      LP3NR(0x54, PM_AlterState , struct PopupMenu *, ___menu, a1, struct PM_IDLst *, ___idlst, a2, UWORD, ___action, d1,\
      , POPUPMENU_BASE_NAME)

#define PM_OBSOLETEFilterIMsgA(___window, ___menu, ___imsg, ___tags) \
      LP4A5(0x5a, ULONG, PM_OBSOLETEFilterIMsgA , ULONG, ___window, a1, ULONG, ___menu, a2, ULONG, ___imsg, a3, ULONG, ___tags, d7,\
      , POPUPMENU_BASE_NAME)

#define PM_ExLstA(___id) \
      LP1(0x60, struct PM_IDLst *, PM_ExLstA , ULONG *, ___id, a1,\
      , POPUPMENU_BASE_NAME)

#define PM_FilterIMsgA(___window, ___menu, ___imsg, ___tags) \
      LP4(0x66, APTR, PM_FilterIMsgA , struct Window *, ___window, a0, struct PopupMenu *, ___menu, a1, struct IntuiMessage *, ___imsg, a2, struct TagItem *, ___tags, a3,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER APTR PM_FilterIMsg(struct Window *window, struct PopupMenu *menu, struct IntuiMessage *imsg, ULONG tag1, ...) { return PM_FilterIMsgA(window, menu, imsg, (struct TagItem *)&tag1); }

#define PM_InsertMenuItemA(___menu, ___tags) \
      LP2(0x6c, LONG, PM_InsertMenuItemA , struct PopupMenu *, ___menu, a0, struct TagItem *, ___tags, a1,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER LONG PM_InsertMenuItem(struct PopupMenu *menu, ULONG tag1, ...) { return PM_InsertMenuItemA(menu, (struct TagItem *)&tag1); }

#define PM_RemoveMenuItem(___menu, ___item) \
      LP2(0x72, struct PopupMenu *, PM_RemoveMenuItem , struct PopupMenu *, ___menu, a0, struct PopupMenu *, ___item, a1,\
      , POPUPMENU_BASE_NAME)

#define PM_AbortHook(___handle) \
      LP1(0x78, BOOL, PM_AbortHook , APTR, ___handle, a0,\
      , POPUPMENU_BASE_NAME)

#define PM_GetVersion() \
      LP0(0x7e, STRPTR, PM_GetVersion ,\
      , POPUPMENU_BASE_NAME)

#define PM_ReloadPrefs() \
      LP0NR(0x84, PM_ReloadPrefs ,\
      , POPUPMENU_BASE_NAME)

#define PM_LayoutMenuA(___window, ___menu, ___tags) \
      LP3(0x8a, LONG, PM_LayoutMenuA , struct Window *, ___window, a0, struct PopupMenu *, ___menu, a1, struct TagItem *, ___tags, a2,\
      , POPUPMENU_BASE_NAME)

PM_VA_WRAPPER LONG PM_LayoutMenu(struct Window *window, struct PopupMenu *menu, ULONG tag1, ...) { return PM_LayoutMenuA(window, menu, (struct TagItem *)&tag1); }

#define PM_RexxHost() \
      LP0(0x90, ULONG, PM_RexxHost ,\
      , POPUPMENU_BASE_NAME)

#define PM_FreeIDList(___list) \
      LP1NR(0x96, PM_FreeIDList , struct PM_IDLst *, ___list, a0,\
      , POPUPMENU_BASE_NAME)

#endif /* !_INLINE_POPUPMENU_H */

/* hand-added: PM_ExLst(id, ...) is a tagcall taking a ULONG list (LVO 0x60), not generated by sfdc */
#ifndef PM_EXLST_INLINE
#define PM_EXLST_INLINE
PM_VA_WRAPPER struct PM_IDLst *PM_ExLst(ULONG id, ...) { return PM_ExLstA(&id); }
#endif
