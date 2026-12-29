/* SPDX-License-Identifier: MPL-2.0 */
#include "heaps.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
_Alignas(8) static uint8_t a[0x900000],b[sizeof a];
int main(void){
    const char *path=getenv("D12_IMAGE");
    FILE *f=fopen(path?path:"build/d12-pi5/private.img","rb");
    uint32_t hdr[8];
    assert(f && !fseek(f,0x380000,SEEK_SET) && fread(hdr,1,32,f)==32);
    assert(hdr[0]==0x44313241 && !fseek(f,hdr[1],SEEK_CUR));
    assert(fread(a,1,sizeof a,f)==sizeof a);
    fclose(f);
    a[0xf8]^=1; memcpy(b,a,sizeof a);
    assert(!direct_heaps(a) && !memcmp(a,b,sizeof a));
    a[0xf8]^=1;
    assert(direct_heaps(a));
    assert(!direct_heaps(a));
    puts("PASS Direct 54.57 release heap relocation, reject mismatch and replay");
}
