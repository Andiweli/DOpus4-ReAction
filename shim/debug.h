/* stand-in for libdebug's <debug.h>: the DOpus modules only use the D() macro */
#ifndef DOPUS_SHIM_DEBUG_H
#define DOPUS_SHIM_DEBUG_H
#ifdef DEBUG
  void kprintf(const char *, ...);
  #define bug kprintf
  #define D(x) x
#else
  #define D(x)
#endif
#endif
