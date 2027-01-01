/* numbers.h - numbers with a separator between the thousands, see numbers.c. GPL, see ra.h. */
#ifndef DOPUS_RA_NUMBERS_H
#define DOPUS_RA_NUMBERS_H

void num_printf(char *to, char *fmt, ...);
void num_tenths(char *to, ULONG tenths, int unit);
void num_point(char *text);

#endif
