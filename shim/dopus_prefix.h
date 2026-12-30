/* pre-include system headers, THEN rename the Program's clashing identifiers */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dos/filehandler.h>
extern struct ExecBase *SysBase;
#include <sys/select.h>
#define select dopus_select
#define dprintf dopus_dprintf
extern struct Library *ScreenNotifyBase;
