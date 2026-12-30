/* host driver for the Split/Combine core:  split_host split FROM [TO] SIZE|-pN [force] ;  split_host join FROM [TO] [del] [force] */
#define HOST
#include "../src/Split/splitcore.h"
int main(int c,char **v)
{
    if (c>=4 && !strcmp(v[1],"split")) {
        SplitOpts o; memset(&o,0,sizeof o);
        o.from=v[2]; o.to=(c>4 && v[3][0]!='-' && strcmp(v[3],"-")?v[3]:NULL);
        { const char *s=v[c>4?4:3]; if (s[0]=='-'&&s[1]=='p') o.parts=(unsigned)atoi(s+2); else o.partsize=sc_parsesize(s); }
        o.quiet=1; o.force=(c>5);
        return sc_split(&o);
    }
    if (c>=3 && !strcmp(v[1],"join")) {
        CombineOpts o; int i; memset(&o,0,sizeof o);
        o.from=v[2]; o.quiet=1;
        for (i=3;i<c;i++) { if (!strcmp(v[i],"del")) o.del=1; else if (!strcmp(v[i],"force")) o.force=1; else o.to=v[i]; }
        return sc_combine(&o);
    }
    return 20;
}
