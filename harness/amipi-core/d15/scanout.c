/* SPDX-License-Identifier: MPL-2.0
 * D18. The display core owns a local snapshot of the BE page table.
 * Publish on RTG mode changes, not on every rectangle or frame. */
#include <stdint.h>
#ifdef CM4_RUN
#include "../c2/activity.h"
#endif
#ifdef D30
extern void init30(void),service30(void);
#define PUMP30(y) do{if(!((y)&7))service30();}while(0)
#endif
#ifdef DIRECT_W4
#ifdef CORE_2711
extern void service_pcm4(void);
#define PUMP30(y) do{if(!((y)&7))service_pcm4();}while(0)
#endif
#include "../../whdload/w4/media.h"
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
#if defined(CM4_RUN) || defined(CORE_2712)
/* One display core owns dst. The BE producer publishes a little-endian
 * sequence around writes to the mode, page table and enable register. */
static int snapshot4(struct Video *dst,const volatile struct Video *src,
                     const volatile unsigned *epoch,unsigned *cached){
    unsigned seq=__atomic_load_n(epoch,__ATOMIC_ACQUIRE);
    if(seq&1)return 0;
    if(seq==*cached)return 1;
    *cached=1; /* odd is never reusable, including after a failed rebuild */
    if(!snapshot(dst,src,epoch) || __atomic_load_n(epoch,__ATOMIC_ACQUIRE)!=seq)return 0;
    *cached=seq;
    return 1;
}
#endif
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
#if defined(CM4_RUN) || defined(CORE_2712)
#include "delta4.h"
#ifdef CM5_HVS
#include "hvs6.h"
#endif
#ifdef CM4_HVS
#include "hvs4.h"
#endif
#endif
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
#if defined(CM4_RUN) || defined(CORE_2712)
    unsigned cached=1;
#endif
#ifdef CM4_HVS
    struct Hvs4 h4={0};
    volatile unsigned *hvs=AT(0xfe400000),*diag=AT(0x68201e00);
    for(unsigned i=0;i<64;i++)diag[i]=0;
#endif
#ifdef CM5_HVS
    struct Hvs6 h6={0};
#ifdef DIRECT_W4
    struct Play6 game={0};
#endif
    volatile unsigned *hv6=AT(0x107c580000ul),*t6=AT(0x68201e00);
    for(unsigned i=0;i<64;i++)t6[i]=0;
#endif
#ifdef DIRECT_W4
    struct Media4 *media=AT(PLAY_PA);
    mput(&media->magic,0);
    media->session=media->shown=media->posted=media->head=media->tail=0;
    media->reading=media->usbpad=media->in=media->out=media->x=media->y=media->buttons=media->stick=0;
    mput(&media->magic,PLAY_READY);
#endif
    p[19]=1;
    for(;;){
        uint64_t deadline=ticks()+hz/60;
#ifdef CM4_RUN
        struct Activity4 *a=AT(ACTIVITY4_PA);
        __atomic_store_n(&a[2].stamp,__builtin_bswap64(deadline-hz/60),__ATOMIC_RELEASE);
#endif
        int shown=0;
#ifdef CM5_HVS
        t6[21]=1;
#endif
#if defined(CM4_HVS) || defined(CM5_HVS)
        int direct=0;
#endif
#ifdef RTG_STATS
        uint64_t began=ticks();
#endif
#ifdef D22
        unsigned mode=__builtin_bswap32(__atomic_load_n(p+28,__ATOMIC_ACQUIRE));
        unsigned pos=__builtin_bswap32(p[29]),size=__builtin_bswap32(p[30]);
#ifdef DIRECT_W4
#ifdef CM5_HVS
        if(!mget(&media->session)){
            if(!back6(&game,hv6,hz))continue;
            game.disabled=0;
        }
        if(mget(&media->session)){
            if(h6.src)leave6(&h6,hv6,t6,hz);
            __atomic_store_n(&media->reading,1,__ATOMIC_SEQ_CST);
            if(mget(&media->session) && !h6.src){
                shown=game6(&game,media,info,hv6,t6,hz);
                if(shown>0)mput(&media->shown,mget(&media->posted));
            }
            mput(&media->reading,0);
            if(!shown)shown=mpresent(media,AT(PLAY_SURFACE),AT(info[0]),info)?1:-1;
        }else
#else
        if(mget(&media->session)){
            if(!mpresent(media,AT(PLAY_SURFACE),AT(info[0]),info))
                shown=-1;
            else shown=1;
        }else
#endif
#endif
        if(mode==~0u)shown=gl_full(AT(info[0]),info,size,AT(0x52400000));
        ey=0;
#endif
#ifdef RTG_STATS
        if(p[34])shown=-1;      /* the guest asked the copy to rest (port 0x68), for measurements */
#endif
#if defined(CM4_RUN) || defined(CORE_2712)
        if(!shown && snapshot4(v,AT(0x68100000),epoch,&cached)){
#else
        if(!shown && snapshot(v,AT(0x68100000),epoch)){
#endif
#ifdef D22
            if(mode && mode==v->reg[3] && gl_scan(AT(info[0]),info,mode,pos,size,AT(0x52400000))){
                sx=pos>>16;sy=pos&65535;ex=sx+(size>>16);ey=sy+(size&65535);
            }
#endif
#if defined(CM4_RUN) || defined(CORE_2712)
            if(native4(v,info)
#ifdef D22
               && !mode
#endif
            ){
                static struct Delta4 state;
                static unsigned last;
                if(last!=frames)state.valid=0;
#ifdef RTG_STATS
                volatile unsigned *t=AT(0x68201e00);
#ifdef CM4_RUN
                if(!t[0]||cached!=t[4]||t[6]!=v->reg[6])inspect4(v,info,cached,t);
#endif
#endif
                unsigned copied=0;
#ifdef CM4_HVS
                direct=enter4(&h4,v,info,cached,epoch,hvs,diag,ticks(),hz);
#elif defined(CM5_HVS)
                direct=enter6(&h6,v,info[0],cached,epoch,hv6,t6,hz);
#endif
#if defined(CM4_HVS) || defined(CM5_HVS)
                if(direct)state.valid=0;
                else
#endif
                    copied=delta4(&state,v,AT(info[0]),cached);
#ifdef CORE_2712
                volatile unsigned *stat=AT(0x68201e00);
                unsigned off=v->reg[6],lo=off>>12,hi=(off+FRAME4-1)>>12;
                if(stat[4]!=cached || !stat[0]){
                    unsigned runs=1;
                    for(unsigned k=lo+1;k<=hi;k++)runs+=v->page[k]!=v->page[k-1]+4096;
                    stat[4]=cached;stat[5]=info[0];stat[6]=off;
                    stat[7]=v->page[lo]+(off&4095);stat[8]=runs;
                }
                stat[0]++;stat[1]=copied;stat[2]+=copied;stat[3]=hz;
#endif
                last=frames+1;
#ifdef RTG_STATS
                t[0]=last;t[1]=copied;t[2]=state.total;t[3]=hz;
#else
                (void)copied;
#endif
                shown=1;
            }else
#endif
            {
                shown=scan_rows(v,AT(info[0]),info[1],info[2],info[3],info[4],0,1200)==~0u;
            }
        }
#ifdef CM4_HVS
        if(!direct){
            if(h4.src){
                if(shown<=0)diag[10]++;
                if(h4.epoch!=cached)diag[11]++;
                if(h4.epoch==cached&&shown>0)diag[12]++;
                leave4(&h4,hvs,diag);
            }
            if(!shown || shown<0)h4.stable=0;
        }
#endif
#ifdef CM5_HVS
        if(!direct && (h6.src || shown<=0 || mode))leave6(&h6,hv6,t6,hz);
#endif
#ifdef BOOT_VERSION
        static unsigned desktop;
        if(shown)desktop=1;
        else if(!desktop){
            extern void boot_poll(void);
#ifdef CM5_HVS
            t6[21]=2;
#endif
            boot_poll();
        }
#endif
        if(shown>0){
            asm volatile("dsb sy":::"memory");
#ifdef RTG_STATS
            /* Ticks one frame took, and the longest of the last 60, for the guest (port 0x68 and 0x6c) */
            static unsigned longest;
            unsigned took=ticks()-began;
            if(took>longest)longest=took;
            p[32]=__builtin_bswap32(took);
            if(frames%60==59){p[33]=__builtin_bswap32(longest);longest=0;}
#endif
            p[17]=__builtin_bswap32(++frames);
#ifdef D38
#if defined(CM5_HVS) && defined(DIRECT_W4)
            if(!game.active)
#endif
            if(frames%6==1)mirror38(info);
#endif
        }
#if defined(CM5_HVS) && defined(D30)
        service30();
        t6[21]=3;
#endif
        while(ticks()<deadline){
#if defined(CM5_HVS) && defined(DIRECT_W4)
            /* HVS already waits for the latch. A second 60 Hz timer here
             * would miss every other slot when PUAE posts after vblank. */
            if(game.active && (!mget(&media->session) ||
                mget(&media->shown)!=mget(&media->posted)))break;
#endif
#ifdef D30
            service30();
#endif
#if defined(DIRECT_W4) && defined(CORE_2711)
            service_pcm4();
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
#if defined(CM4_RUN) || defined(CORE_2712)
    unsigned cached=1;
    assert(snapshot4(&out,&s,&epoch,&cached)&&cached==0);
    s.page[0]=__builtin_bswap32(0x44801000);
    assert(snapshot4(&out,&s,&epoch,&cached)&&out.page[0]==0x44800000);
    epoch=1;assert(!snapshot4(&out,&s,&epoch,&cached));
    epoch=2;assert(snapshot4(&out,&s,&epoch,&cached)&&out.page[0]==0x44801000);
    epoch=4;s.reg[7]=0;assert(!snapshot4(&out,&s,&epoch,&cached)&&cached==1);
    s.reg[7]=1;
#endif
    epoch=1;assert(!snapshot(&out,&s,&epoch));
    epoch=2;s.page[35]=__builtin_bswap32(0x4bf00000);assert(!snapshot(&out,&s,&epoch));
}
#endif
