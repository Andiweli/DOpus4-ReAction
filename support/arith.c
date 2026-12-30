/* The old prebuilt libasync.a calls these libgcc helpers; current m68k-amigaos toolchains (always 68020 code here) no longer ship them. */
long __divsi3(long a, long b) { return a / b; }
long __mulsi3(long a, long b) { return a * b; }
