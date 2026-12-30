/* Automatically generated header (sfdc 1.14)! Do not edit! */

#ifndef _INLINE_MULTIUSER_H
#define _INLINE_MULTIUSER_H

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

#ifndef MULTIUSER_BASE_NAME
#define MULTIUSER_BASE_NAME muBase
#endif /* !MULTIUSER_BASE_NAME */

#define muLogoutA(___taglist) \
      LP1(0x1e, ULONG, muLogoutA , struct TagItem *, ___taglist, a0,\
      , MULTIUSER_BASE_NAME)

#ifndef NO_INLINE_STDARG
#define muLogout(___taglist, ...) \
    ({_sfdc_vararg _tags[] = { ___taglist, __VA_ARGS__ }; muLogoutA((struct TagItem *) _tags); })
#endif /* !NO_INLINE_STDARG */

#define muLoginA(___taglist) \
      LP1(0x24, ULONG, muLoginA , struct TagItem *, ___taglist, a0,\
      , MULTIUSER_BASE_NAME)

#ifndef NO_INLINE_STDARG
#define muLogin(___taglist, ...) \
    ({_sfdc_vararg _tags[] = { ___taglist, __VA_ARGS__ }; muLoginA((struct TagItem *) _tags); })
#endif /* !NO_INLINE_STDARG */

#define muGetTaskOwner(___task) \
      LP1(0x2a, ULONG, muGetTaskOwner , struct Task *, ___task, d0,\
      , MULTIUSER_BASE_NAME)

#define muPasswd(___oldpwd, ___newpwd) \
      LP2(0x30, BOOL, muPasswd , STRPTR, ___oldpwd, a0, STRPTR, ___newpwd, a1,\
      , MULTIUSER_BASE_NAME)

#define muAllocUserInfo() \
      LP0(0x36, struct muUserInfo *, muAllocUserInfo ,\
      , MULTIUSER_BASE_NAME)

#define muFreeUserInfo(___info) \
      LP1NR(0x3c, muFreeUserInfo , struct muUserInfo *, ___info, a0,\
      , MULTIUSER_BASE_NAME)

#define muGetUserInfo(___info, ___keytype) \
      LP2(0x42, struct muUserInfo *, muGetUserInfo , struct muUserInfo *, ___info, a0, ULONG, ___keytype, d0,\
      , MULTIUSER_BASE_NAME)

#define muSetDefProtectionA(___taglist) \
      LP1(0x4e, BOOL, muSetDefProtectionA , struct TagItem *, ___taglist, a0,\
      , MULTIUSER_BASE_NAME)

#ifndef NO_INLINE_STDARG
#define muSetDefProtection(___taglist, ...) \
    ({_sfdc_vararg _tags[] = { ___taglist, __VA_ARGS__ }; muSetDefProtectionA((struct TagItem *) _tags); })
#endif /* !NO_INLINE_STDARG */

#define muGetDefProtection(___task) \
      LP1(0x54, ULONG, muGetDefProtection , struct Task *, ___task, d0,\
      , MULTIUSER_BASE_NAME)

#define muSetProtection(___name, ___mask) \
      LP2(0x5a, BOOL, muSetProtection , STRPTR, ___name, d1, LONG, ___mask, d2,\
      , MULTIUSER_BASE_NAME)

#define muLimitDOSSetProtection(___flag) \
      LP1(0x60, BOOL, muLimitDOSSetProtection , BOOL, ___flag, d0,\
      , MULTIUSER_BASE_NAME)

#define muCheckPasswd(___taglist) \
      LP1(0x66, BOOL, muCheckPasswd , struct TagItem *, ___taglist, a0,\
      , MULTIUSER_BASE_NAME)

#ifndef NO_INLINE_STDARG
#define muCheckPasswdTags(___taglist, ...) \
    ({_sfdc_vararg _tags[] = { ___taglist, __VA_ARGS__ }; muCheckPasswd((struct TagItem *) _tags); })
#endif /* !NO_INLINE_STDARG */

#define muGetPasswdDirLock() \
      LP0(0x72, BPTR, muGetPasswdDirLock ,\
      , MULTIUSER_BASE_NAME)

#define muGetConfigDirLock() \
      LP0(0x78, BPTR, muGetConfigDirLock ,\
      , MULTIUSER_BASE_NAME)

#define muGetTaskExtOwner(___task) \
      LP1(0x7e, struct muExtOwner *, muGetTaskExtOwner , struct Task *, ___task, d0,\
      , MULTIUSER_BASE_NAME)

#define muFreeExtOwner(___info) \
      LP1NR(0x84, muFreeExtOwner , struct muExtOwner *, ___info, a0,\
      , MULTIUSER_BASE_NAME)

#define muGetRelationshipA(___user, ___owner, ___taglist) \
      LP3(0x8a, ULONG, muGetRelationshipA , struct muExtOwner *, ___user, d0, ULONG, ___owner, d1, struct TagItem *, ___taglist, a0,\
      , MULTIUSER_BASE_NAME)

#ifndef NO_INLINE_STDARG
#define muGetRelationship(___user, ___owner, ___taglist, ...) \
    ({_sfdc_vararg _tags[] = { ___taglist, __VA_ARGS__ }; muGetRelationshipA((___user), (___owner), (struct TagItem *) _tags); })
#endif /* !NO_INLINE_STDARG */

#define muUserInfo2ExtOwner(___info) \
      LP1(0x90, struct muExtOwner *, muUserInfo2ExtOwner , struct muUserInfo *, ___info, a0,\
      , MULTIUSER_BASE_NAME)

#define muAllocGroupInfo() \
      LP0(0x96, struct muGroupInfo *, muAllocGroupInfo ,\
      , MULTIUSER_BASE_NAME)

#define muFreeGroupInfo(___info) \
      LP1NR(0x9c, muFreeGroupInfo , struct muGroupInfo *, ___info, a0,\
      , MULTIUSER_BASE_NAME)

#define muGetGroupInfo(___info, ___keytype) \
      LP2(0xa2, struct muGroupInfo *, muGetGroupInfo , struct muGroupInfo *, ___info, a0, ULONG, ___keytype, d0,\
      , MULTIUSER_BASE_NAME)

#define muAddMonitor(___monitor) \
      LP1(0xa8, BOOL, muAddMonitor , struct muMonitor *, ___monitor, a0,\
      , MULTIUSER_BASE_NAME)

#define muRemMonitor(___monitor) \
      LP1NR(0xae, muRemMonitor , struct muMonitor *, ___monitor, a0,\
      , MULTIUSER_BASE_NAME)

#define muKill(___task) \
      LP1(0xb4, BOOL, muKill , struct Task *, ___task, d0,\
      , MULTIUSER_BASE_NAME)

#define muFreeze(___task) \
      LP1(0xba, BOOL, muFreeze , struct Task *, ___task, d0,\
      , MULTIUSER_BASE_NAME)

#define muUnfreeze(___task) \
      LP1(0xc0, BOOL, muUnfreeze , struct Task *, ___task, d0,\
      , MULTIUSER_BASE_NAME)

#endif /* !_INLINE_MULTIUSER_H */
