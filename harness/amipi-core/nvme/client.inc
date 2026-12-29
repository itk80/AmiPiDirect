/* SPDX-License-Identifier: MPL-2.0 */
#include "clone.h"
#if !defined(N3_CLONE) && !defined(N5)
#include "fat4.h"
#endif
extern void loader_log(const char*,unsigned);
static int selected3,broken3;
static unsigned served3;
unsigned sectors3(void){return served3;}
static inline void copy3(uint8_t *dst,const uint8_t *src,unsigned n){
#ifdef N7
    for(unsigned i=0;i<512*n;i+=16)__builtin_memcpy(dst+i,src+i,16);
#else
    for(unsigned i=0;i<512*n;i++)dst[i]=src[i];
#endif
}
static int io3(unsigned op,unsigned a,unsigned n,uint8_t *b){
    struct port3 *p=(void*)(0xffffff9000000000ull+PORT3);
    if(broken3||n>128||__atomic_load_n(&p->state,__ATOMIC_ACQUIRE))return 0;
    p->op=op;put3(p->first,a);put3(p->count,n);
    if(op==WRITE3)copy3(p->data,b,n);
    uint64_t end=now_us()+3000000;
    __atomic_store_n(&p->state,1,__ATOMIC_RELEASE);
    unsigned state;
    while((state=__atomic_load_n(&p->state,__ATOMIC_ACQUIRE))==1)
        if(now_us()>end){broken3=1;return 0;}
    if(state!=2){broken3=1;return 0;}
    if(op==READ3)copy3(b,p->data,n);
    if(selected3 && op==READ3)served3+=n;
    __atomic_store_n(&p->state,0,__ATOMIC_RELEASE);
    return 1;
}
#ifndef N5
static int raw3(unsigned a,unsigned n,uint8_t *b){
    return n && n<=128 && a<total3 && n<=total3-a && transfer(a,n,b,0);
}
#ifdef N3_CLONE
static uint64_t begin3;
static void progress3(const char *msg,unsigned value){
    loader_log(msg,value);
    loader_log("N3 ms",(now_us()-begin3)/1000);
}
#endif
int select3(void){
    struct source3 s={total3,drive_start,drive_size,raw3,io3,loader_log};
    loader_log("N3 total",total3);
#ifndef N3_CLONE
    int choice=boot4(total3,raw3);
    loader_log("N4 FAT choice",choice);
    if(choice==EMMC4)return 0;
#endif
    if(eligible3(&s))return selected3=1;
#ifdef N3_CLONE
    begin3=now_us();s.log=progress3;
#ifdef N3_RESUME
    int done=!broken3 && migrate3(&s,1);
#else
    int done=!broken3 && clone3(&s);
#endif
    if(done && eligible3(&s)){
        loader_log("N3 VERIFIED",total3);return selected3=1;
    }
#endif
    loader_log("N4 eMMC fallback",broken3);return 0;
}
void fallback3(void){selected3=0;}
#endif
