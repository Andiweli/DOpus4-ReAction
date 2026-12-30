/* Tries to open dopus.library exactly the way DirectoryOpus 4.17 does and reports every result. */
#include <proto/dos.h>
#include <proto/exec.h>
#include <exec/libraries.h>
#include <string.h>
static void say(const char *s){ Write(Output(), (APTR)s, strlen(s)); }
static void num(const char *label, long v){ char t[16],b[16]; int i=0,j=0,neg=v<0; unsigned long u=neg?-v:v; if(!u) t[i++]='0'; while(u){t[i++]='0'+u%10; u/=10;} if(neg) b[j++]='-'; while(i) b[j++]=t[--i]; b[j]=0; say(label); say(b); }
int main(void){
  static const char *names[] = { "PROGDIR:libs/dopus.library", "PROGDIR:dopus.library", "dopus.library", "DOpus:libs/dopus.library", "libs/dopus.library", NULL };
  struct Library *l; int i;
  struct Library *lm = OpenLibrary("mathieeesingbas.library",0);
  say("open test (v22, like DirectoryOpus 4.17)\n");
  say(lm ? "mathieeesingbas.library: ok\n" : "mathieeesingbas.library: NOT AVAILABLE\n"); if(lm) CloseLibrary(lm);
  for(i=0; names[i]; i++){
    say(names[i]); say(": ");
    SetIoErr(0);
    l = OpenLibrary((char*)names[i], 22);
    if(l){ num("OK v", l->lib_Version); num(".", l->lib_Revision); num("  opencnt ", l->lib_OpenCnt); say("\n"); CloseLibrary(l); }
    else { num("FAILED  IoErr=", IoErr()); say("\n"); }
  }
  say("--- same names with version 0 ---\n");
  for(i=0; names[i]; i++){
    say(names[i]); say(": ");
    l = OpenLibrary((char*)names[i], 0);
    if(l){ num("OK v", l->lib_Version); num(".", l->lib_Revision); say("\n"); CloseLibrary(l); } else say("FAILED\n");
  }
  return 0;
}
