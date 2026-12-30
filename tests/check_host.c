/* host driver: check_host ALGO file...   (prints "hex  name") */
#define HOST
#include "../src/Checksum/checkcore.h"
int main(int c,char **v)
{
    int a=!strcmp(v[1],"crc")?HA_CRC32:!strcmp(v[1],"md5")?HA_MD5:!strcmp(v[1],"sha1")?HA_SHA1:HA_SHA256,i; char hex[72];
    for (i=2;i<c;i++) { if (hash_file(v[i],a,hex,1)) { printf("ERR %s\n",v[i]); return 10; } printf("%s  %s\n",hex,v[i]); }
    return 0;
}
