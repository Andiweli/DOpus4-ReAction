/* BUILD SHIM (not the real SysInfo SDK): sysinfo.library support is stubbed out.
   InitSysInfo() returns NULL, so DirectoryOpus falls back to its standard CPU meter
   even when the USESYSINFO tooltype is set. */
#ifndef PROTO_SYSINFO_SHIM_H
#define PROTO_SYSINFO_SHIM_H
#include <exec/types.h>
struct SysInfo { ULONG cpu_usage_implemented; ULONG reserved[63]; };
struct SI_CpuUsage { ULONG used_cputime_lastsec; ULONG used_cputime_lastsec_hz; ULONG pad[6]; };
#define CPU_USAGEF_LASTSEC_IMPLEMENTED 1
#define SYSINFONAME "sysinfo.library"
static inline void GetCpuUsage(struct SysInfo *s, struct SI_CpuUsage *u){ (void)s; u->used_cputime_lastsec=0; u->used_cputime_lastsec_hz=1; }
static inline void FreeSysInfo(struct SysInfo *s){ (void)s; }
static inline struct SysInfo *InitSysInfo(void){ return 0; }
#endif
