/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include "nv4.h"
#include "disk-slot.h"
#include <string.h>
static int fake(void *ctx,uint64_t l,unsigned n,uint8_t *b){
    memset(b,0,512*n);
    if(!l){
        b[510]=85;b[511]=170;b[450]=0x76;b[456]=4;b[460]=64;b[461]=1;
    }else if(l==NV4_BASE)memcpy(b,"RDSK",4);
    else if(l==NV4_BASE+NV4_DATA){
        memcpy(b,"SFS\002",4);
        unsigned w[]={2,2147483648u,119,874774528,978981376,512};
        for(unsigned j=0;j<6;j++)for(unsigned k=0;k<4;k++)b[32+4*j+k]=w[j]>>(24-8*k);
        if(ctx)b[33]=1;
    }else b[0]=l==NV4_BASE+4096?42:99;
    return 1;
}
int main(void){
    struct block0 d={1000215216,512,8,0,fake};
    uint8_t buf[4096];
    assert(nv4_clone(&d));
    d.context=buf;assert(!nv4_clone(&d));d.context=0;
    assert(nv4_fetch(&d,NV4_SPAN,4095,2,buf) && !buf[0] && buf[512]==42);
    assert(nv4_fetch(&d,NV4_SPAN,NV4_DATA,1,buf) && nv4_be(buf)==0x53465302);
    assert(!nv4_fetch(&d,NV4_SPAN,NV4_SPAN-1,2,buf));
    assert(nv4_fetch(&d,d.blocks,0,1,buf) && buf[510]==85);
    assert(nv4_class(0x12345678,0x010802));
    assert(!nv4_class(0x34831106,0x0c0330));
    assert(!nv4_class(~0u,0x010802));
    assert(nv4_bar(16384,~0u) && !nv4_bar(4096,~0u) && !nv4_bar(12288,~0u));
    assert(!nv4_bar(0x2000000,~0u) && !nv4_bar(16384,0));
    assert(nv4_range(1000215216,1000215208,8,1));
    assert(!nv4_range(1000215216,1000215209,8,1));
    assert(!nv4_range(1,0,8,1) && !nv4_range(100,0,9,1));
    assert(!nv4_range(100,0,0,1) && !nv4_range(100,~0u,1,1));
    for(unsigned op=2;op<=0x103;op++)assert(!nv4_range(100,0,1,op));
    assert((unsigned)NV4_CAP>SD4_CAPACITY && NV4_INFO+4<2048);
    return 0;
}
