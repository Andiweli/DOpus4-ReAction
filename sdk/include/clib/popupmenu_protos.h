#ifndef CLIB_POPUPMENU_PROTOS_H
#define CLIB_POPUPMENU_PROTOS_H

/* popupmenu.library: prototypes of the functions that Directory Opus calls. Written for this project (GPL). */

#include <exec/types.h>
#include <intuition/intuition.h>
#include <utility/tagitem.h>
#include <libraries/pm.h>

struct PopupMenu *PM_MakeMenuA(struct TagItem *tags);
struct PopupMenu *PM_MakeItemA(struct TagItem *tags);
struct PopupMenu *PM_FindItem(struct PopupMenu *menu, ULONG id);
struct PM_IDLst *PM_ExLstA(ULONG *id);
void PM_FreePopupMenu(struct PopupMenu *menu);
ULONG PM_OpenPopupMenuA(struct Window *window, struct TagItem *tags);
BOOL PM_ItemChecked(struct PopupMenu *menu, ULONG id);
LONG PM_GetItemAttrsA(struct PopupMenu *item, struct TagItem *tags);
LONG PM_SetItemAttrsA(struct PopupMenu *item, struct TagItem *tags);

#endif
