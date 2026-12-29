/* SPDX-License-Identifier: MPL-2.0
 * D18. The display core owns a local snapshot of the BE page table.
 * Publish on RTG mode changes, not on every rectangle or frame. */
#include <stdint.h>
#ifdef D30
extern void init30(void),service30(void);
#define PUMP30(y) do{if(!((y)&7))service30();}while(0)
#endif
#ifdef D22
#include "../d22/overlay.h"
#define D22_COMPOSE
static unsigned sx,sy,ex,ey;
#endif
#ifdef D20
#include "../d20/map.h"
#endif
#define AT(pa) ((void*)(uintptr_t)(pa))
static unsigned video_translate(unsigned v){(void)v;return 0;}
#include "../../direct-os4/jit/rtg.h"
#include "../../direct-os4/jit/scan.h"
static int snapshot(struct Video *dst,const volatile struct Video *src,const volatile unsigned *epoch){
    unsigned before=__atomic_load_n(epoch,__ATOMIC_ACQUIRE);
    if(before&1 || !src->reg[7])return 0;
    for(unsigned i=3;i<=7;i++)dst->reg[i]=__builtin_bswap32(src->reg[i]);
    dst->mapped=__builtin_bswap32(src->mapped);
    if(dst->mapped!=4096)return 0;
    for(unsigned i=0;i<4096;i++){
        unsigned pa=__builtin_bswap32(src->page[i]);
#ifdef D20
        if(!direct_frame(pa))return 0;
#else
        if(pa<0x44800000 || pa>=0x4bf00000 || (pa&4095))return 0;
#endif
        dst->page[i]=pa;
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return before==*epoch;
}
#ifdef D38
#include "../d38/video.h"
static void mirror38(unsigned *info){
    unsigned w=info[1],h=info[2],pitch=info[3],bytes=info[4];
    if(!info[0]||w<320||h<200||w>4096||h>2160||
       (bytes!=2&&bytes!=4)||pitch<w*bytes||pitch>32768||
       __atomic_load_n(&screen38.ready,__ATOMIC_ACQUIRE))return;
    const volatile uint8_t *base=AT(info[0]);
    for(unsigned y=0;y<200;y++){
        PUMP30(y);
        row38(screen38.data,y,base+((2*y+1)*h/400)*pitch,w,bytes);
    }
    __atomic_store_n(&screen38.ready,1,__ATOMIC_RELEASE);
}
#endif
#ifndef SCAN_TEST
static uint64_t ticks(void){
    uint64_t v;asm volatile("mrs %0,cntpct_el0":"=r"(v));return v;
}
extern uint64_t l1[];
void scan_start(void){
    (void)video_io;
    uint64_t ctl,hz;
    asm volatile("msr mair_el1,%3; msr ttbr0_el1,%1; msr tcr_el1,%2; dsb sy; isb; tlbi vmalle1; dsb sy; isb; mrs %0,sctlr_el1"
        :"=r"(ctl) : "r"((uintptr_t)l1),"r"(0x200803519ull),"r"(0xff0444ull):"memory");
    ctl|=0x1005;
    asm volatile("msr sctlr_el1,%0; isb"::"r"(ctl):"memory");
    asm volatile("mrs %0,cntfrq_el0":"=r"(hz));
    volatile unsigned *p=AT(0x68201000),*epoch=AT(0x68201050);
    unsigned info[5],frames=0;
    for(unsigned i=0;i<5;i++)info[i]=__builtin_bswap32(p[i]);
    struct Video *v=AT(0x68300000);
#ifdef D30
    init30();
#endif
    p[19]=1;
    for(;;){
        uint64_t deadline=ticks()+hz/60;
        int shown=0;
#ifdef D22
        unsigned mode=__builtin_bswap32(__atomic_load_n(p+28,__ATOMIC_ACQUIRE));
        unsigned pos=__builtin_bswap32(p[29]),size=__builtin_bswap32(p[30]);
        if(mode==~0u)shown=gl_full(AT(info[0]),info,size,AT(0x52400000));
        ey=0;
#endif
        if(!shown && snapshot(v,AT(0x68100000),epoch)){
#ifdef D22
            if(mode && mode==v->reg[3] && gl_scan(AT(info[0]),info,mode,pos,size,AT(0x52400000))){
                sx=pos>>16;sy=pos&65535;ex=sx+(size>>16);ey=sy+(size&65535);
            }
#endif
            shown=scan_rows(v,AT(info[0]),info[1],info[2],info[3],info[4],0,1200)==~0u;
        }
        if(shown){
            asm volatile("dsb sy":::"memory");
            p[17]=__builtin_bswap32(++frames);
#ifdef D38
            if(frames%6==1)mirror38(info);
#endif
        }
        while(ticks()<deadline){
#ifdef D30
            service30();
#endif
            asm volatile("yield");
        }
    }
}
#else
#include <assert.h>
int main(void){
    (void)scan_rows;(void)video_io;
    struct Video s={0},out;
    unsigned epoch=0;
    s.reg[7]=s.mapped=__builtin_bswap32(4096);
    for(unsigned i=0;i<4096;i++)s.page[i]=__builtin_bswap32(0x44800000+4096*i);
    assert(snapshot(&out,&s,&epoch) && out.page[4095]==0x457ff000);
    epoch=1;assert(!snapshot(&out,&s,&epoch));
    epoch=2;s.page[35]=__builtin_bswap32(0x4bf00000);assert(!snapshot(&out,&s,&epoch));
}
#endif
