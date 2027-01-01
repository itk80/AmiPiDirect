/* SPDX-License-Identifier: MPL-2.0 */
#define N6 1
#include <assert.h>
#include <string.h>
#include "nvboot.h"
static unsigned calls,bad;
static uint8_t bytes[4096];
static int store(const struct block0 *disk,uint64_t l,unsigned n,const uint8_t *p){
    assert(disk->bytes==512 && l==START5+4096 && n==8 && calls++==0);
    memcpy(bytes,p,4096);return bad!=1;
}
static int flush(void){assert(calls++==1);return bad!=2;}
static int readback(void *ctx,uint64_t l,unsigned n,uint8_t *p){
    assert(!ctx && l==START5+4096 && n==8 && calls++==2);
    memcpy(p,bytes,4096);if(bad==3)p[4095]^=1;return bad!=4;
}
/* Build a synthetic verified N6 drive. Reject any broken prerequisite. */
static unsigned corrupt;
static int media(void *ctx,uint64_t l,unsigned n,uint8_t *b){
    (void)ctx;
    memset(b,0,n*512);
    if(l==0){
        b[510]=85;b[511]=170;b[450]=0x76;
        put3(b+454,__builtin_bswap32(START5));put3(b+458,__builtin_bswap32(LENGTH5));
        if(corrupt==1)b[511]=0;
    }else if(l==START5){
        put3(b,0x5244534b);put3(b+4,64);put3(b+28,1);put3(b+64,40960);
        put3(b+132,4095);put3(b+144,512);put3(b+152,165);fix6(b);
        if(n==3){
            for(unsigned i=0;i<2;i++){
                uint8_t *p=b+512*(1+i);
                put3(p,0x50415254);put3(p+4,64);put3(p+16,i?~0u:2);
                put3(p+36,0x03444830+i);put3(p+140,16);put3(p+148,32);
                put3(p+164,i?8192:8);put3(p+168,i?40959:8191);
                put3(p+192,0x444f5307);fix6(p);
            }
            if(corrupt==2)b[512+8]^=1;
        }
    }else if(l==START5+166){
        if(corrupt==3)b[511]=1;
    }else if(l==START5+LENGTH5){
        put3(b,0x53465302);put3(b+32,2);put3(b+36,2147483648u);
        put3(b+40,119);put3(b+44,874774528);put3(b+48,978981376);put3(b+52,512);
        if(corrupt==4)b[47]^=1;
    }else return 0;
    return 1;
}
static int receipt(unsigned op,unsigned a,unsigned n,uint8_t *b){
    assert(op==READ3 && a==MARK3 && n==1);
    memset(b,0,512);put3(b,0x41504e33);put3(b+4,corrupt==5?1:2);
    put3(b+8,SOURCE5);put3(b+12,START5);put3(b+16,LENGTH5);
    put3(b+508,hash3(2166136261u,b,508));
    if(corrupt==6)b[511]^=1;
    return 1;
}
int main(void){
    struct block0 disk={1000215216,512,8,0,readback};
    struct block0 clone={1000215216,512,8,0,media};
    for(corrupt=0;corrupt<=6;corrupt++)assert(boot4_check(&clone,receipt)==(corrupt==0));
    uint8_t src[4096]={42};
    present6(0,1,src);assert(get3(src+64)==1953033);
    assert(!boot4_range(4095,2) && !boot4_range(4194303,2));
    assert(!boot4_range(LENGTH5-1,2) && boot4_range(LENGTH5,1));
    assert(boot4_range(SPAN5-8,8) && !boot4_range(SPAN5-7,8));
    assert(!boot4_range(~0u,2) && !boot4_range(4096,9));
    assert(!boot4_store(&disk,0,1,src,store,flush) && !calls);
    for(bad=0;bad<=4;bad++){
        calls=0;
        assert(boot4_store(&disk,4096,8,src,store,flush)==(bad==0));
        assert(calls==(bad==1?1u:bad==2?2u:3u));
    }
}
