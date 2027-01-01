// SPDX-License-Identifier: MPL-2.0
#include <stdint.h>
/* Only the validated N6 data window has the geometry used by S:NVData. */
static int ready(const volatile uint32_t *p,int rw) {
    return (p[0x74/4] == 8 || (!rw && p[0x74/4] == 7)) && p[0x70/4] == 1953033u*512 && p[0x80/4] == 0x010802;
}
#ifdef NV_CHECK_TEST
#include <assert.h>
int main(void) {
    uint32_t p[33]={0};
    assert(!ready(p,0));
    p[32]=0x010802; p[28]=999952896; p[29]=6;
    assert(!ready(p,0));
    p[29]=7;
    assert(ready(p,0));
    assert(!ready(p,1));
    p[29]=8;
    assert(ready(p,1) && ready(p,0));
    p[28]--;
    assert(!ready(p,0));
    p[28]++; p[32]=0x0c0330;
    assert(!ready(p,0));
}
#else
int _start(const char *args,unsigned len) {
    while(len && *args<=' '){args++;len--;}
    while(len && args[len-1]<=' ')len--;
    if(len && (len!=2 || args[0]!='R' || args[1]!='W'))return 5;
    return ready((volatile uint32_t *)0x00f70000,len!=0) ? 0 : 5;
}
#endif
