/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include "n5.h"
static void storele(uint8_t *p,unsigned n){
    for(unsigned i=0;i<4;i++)p[i]=n>>(8*i);
}
int main(void){
    uint8_t m[512]={0};
    unsigned length=30389*2048, end=START5+length;
    m[510]=85;m[511]=170;m[450]=12;m[466]=0x76;
    storele(m+454,2048);storele(m+458,258048);
    storele(m+470,START5);storele(m+474,length);
    assert(direct_mbr(m,end,length) && !direct_mbr(m,end-1,length));
    assert(!slice5(m));
    put3(m+432,0x41444e56);put3(m+436,0x4d453031);
    assert(slice5(m) && SPAN5==length);
    assert(!writable5(START5,1) && !writable5(START5+4095,2));
    assert(writable5(end-128,128) && !writable5(end-127,128));
    assert(!writable5(end,1) && !writable5(~0u,2));
    m[482]=0x76;storele(m+486,end-1);storele(m+490,16);
    assert(!direct_mbr(m,end+16,length) && !slice5(m));
    storele(m+486,end);
    assert(direct_mbr(m,end+16,length) && !slice5(m));
    m[482]=0;
    for(unsigned i=0;i<4;i++){
        unsigned bad[]={0,4096,length-1,0x80000000u};
        storele(m+474,bad[i]);assert(!slice5(m));
    }
    storele(m+474,length);
    m[458]^=1;assert(!slice5(m));
}
