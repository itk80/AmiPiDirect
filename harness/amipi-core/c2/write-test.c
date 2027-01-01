/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <string.h>
#include "write.h"
static unsigned at,calls,fault;
static uint8_t buf[4096],saved[4096];
static int io(unsigned l,unsigned n,uint8_t *p,int wr){
    assert(l==at);calls++;
    if(fault==1+wr)return 0;
    if(wr)memcpy(saved,p,n*512);
    else {memcpy(p,saved,n*512);if(fault==3)p[n*512-1]^=1;}
    return 1;
}
int main(void){
    unsigned sizes[]={0x800000,0x1400000,30389u*2048,488153u*2048};
    for(unsigned kind=0;kind<4;kind++){
        struct media4 d={0x40000,sizes[kind],1,0};
        calls=0;
        assert(!store4(&d,4095,8,buf,io) && !store4(&d,d.size-7,8,buf,io));
        assert(!store4(&d,~0u,1,buf,io) && !store4(&d,4096,9,buf,io));
        d.start=0;assert(!store4(&d,4096,1,buf,io) && !calls);d.start=0x40000;
        at=d.start+d.size-8;fault=0;buf[4095]=42;
        assert(store4(&d,d.size-8,8,buf,io) && d.verified==1 && saved[4095]==42);
        for(fault=1;fault<=3;fault++){
            d.enabled=1;assert(!store4(&d,d.size-8,8,buf,io) && !d.enabled);
            assert(!store4(&d,d.size-8,8,buf,io) && d.verified==1);
        }
    }
}
