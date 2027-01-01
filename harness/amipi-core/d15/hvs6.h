/* SPDX-License-Identifier: MPL-2.0
 * CM5 HVS6D channel 0, observed firmware list only. Unlike HVS5,
 * PTR1 contains a physical address without a VideoCore bus alias.
 * Register reference and measurements in docs/results/cm5-f17. */
struct Hvs6 { unsigned head,src,orig,epoch,stable,field,stuck; };
static int match6(volatile unsigned *h,unsigned head,unsigned ptr){
    if(head>4096-8 || (h[0x11c/4]&4095)!=head)return 0;
    volatile unsigned *l=h+4096+head;
    return l[0]==0x600cc004 &&
        !l[1] && l[2]==0xfff0 && l[3]==0x437077f && !l[5] &&
        l[6]==ptr && l[7]==3840;
}
static unsigned address6(struct Video *v){
    unsigned off=v->reg[6],i=off>>12,first=v->page[i]+(off&4095);
    if(!first || first>0x80000000u-FRAME4 || (first&31))return 0;
    for(unsigned j=i;j<=(off+FRAME4-1)>>12;j++)
        if(v->page[j]!=v->page[i]+4096*(j-i))return 0;
    return first;
}
#ifndef HVS6_MODEL
static int edge6(volatile unsigned *h,uint64_t hz){
    unsigned f=(h[70]>>16)&63;
    uint64_t start,now;
    asm volatile("mrs %0,cntpct_el0":"=r"(start));
    do{
#ifdef D30
        service30();
#endif
        if(((h[70]>>16)&63)!=f)return 1;
        asm volatile("mrs %0,cntpct_el0":"=r"(now));
    }while(now-start<hz/50);
    return 0;
}
#endif
static void leave6(struct Hvs6 *s,volatile unsigned *h,volatile unsigned *t,uint64_t hz){
    s->stable=0;
    if(!s->src)return;
    volatile unsigned *ptr=h+4096+s->head+6;
    if(*ptr==s->src){
        if(!match6(h,s->head,s->src))return; /* retain lease until safe to detach */
        (void)edge6(h,hz);
        if(!match6(h,s->head,s->src))return;
        *ptr=s->orig;
        asm volatile("dsb sy":::"memory");
    }
    if(*ptr==s->src || !edge6(h,hz))return;
    s->src=0;t[9]=0;t[11]++;
    __atomic_store_n(t+62,0,__ATOMIC_RELEASE);
}
static int enter6(struct Hvs6 *s,struct Video *v,unsigned orig,unsigned epoch,
                  volatile unsigned *seq,volatile unsigned *h,volatile unsigned *t,uint64_t hz){
    unsigned st=h[70],field=(st>>16)&63;
    if(((st>>13)&3)!=2)return 0;
    if(s->src){
        if(s->epoch!=epoch || !match6(h,s->head,s->src))return 0;
        s->stuck=s->field==field?s->stuck+1:0;
        if(s->stuck>=4)return 0;
    }else{
        if(s->epoch!=epoch){s->epoch=epoch;s->stable=0;}
        s->head=h[0x11c/4]&4095;
        if(++s->stable<3 || !match6(h,s->head,orig))return 0;
        unsigned addr=address6(v);
        if(!addr || addr==orig)return 0;
        s->orig=orig;s->src=addr;s->stuck=0;
        t[62]=1;
        asm volatile("dmb ish":::"memory");
    }
    if(__atomic_load_n(seq,__ATOMIC_ACQUIRE)!=epoch)return 0;
#ifndef HVS6_MODEL
    /* P96 also returns 32-byte offsets. Clean both boundary cache
     * lines without discarding adjacent data owned by another bitmap. */
    for(uintptr_t a=s->src&~(uintptr_t)63;a<s->src+FRAME4;a+=64){
#ifdef D30
        if(!(a&8191))service30();
#endif
        asm volatile("dc cvac,%0"::"r"(a):"memory");
    }
    asm volatile("dsb sy":::"memory");
#endif
    if(!t[9]){
        if(!edge6(h,hz) || !match6(h,s->head,orig) ||
           __atomic_load_n(seq,__ATOMIC_ACQUIRE)!=epoch)return 0;
        h[4096+s->head+6]=s->src;
        asm volatile("dsb sy":::"memory");
        if(!match6(h,s->head,s->src))return 0;
        t[9]=s->src;
    }
    s->field=field;t[10]++;
    return 1;
}

#if defined(DIRECT_W4) || defined(HVS6_MODEL)
/* W21. Register layout: Broadcom HVS6D as documented by rpi-6.12.y
 * drivers/gpu/drm/vc4/{vc4_regs.h,vc4_plane.c}. Reuse the boot firmware's
 * symmetric PPF kernel at word 1. Only drive the known single-screen mode.
 * Two game slots fit inside the original HDMI allocation. Neither points
 * into Mesa's arena, so releasing an emulator session cannot race DMA. */
struct Play6 { unsigned saved,active,disabled,ctrl; };
enum { GAME_A=0x380,GAME_B=0x3a0 };
static int game6_list(unsigned *l,unsigned w,unsigned height,unsigned addr){
    /* PUAE PAL switches from 287 to 574 lines for interlace.
     * Keep the original bounds on each XRGB slot and PPF upscaling. */
    if(w<160 || w>960 || (w&15) || height<100 || height>576 ||
       w*height*4>FRAME4-0x200000 || (addr&63))return 0;
    l[0]=0x520c4007; /* 18 words, opaque linear XRGB8888, H+V PPF */
    l[1]=240;l[2]=0xfff0;l[3]=(1079u<<16)|1439;
    l[4]=((height-1)<<16)|(w-1);
    l[5]=l[6]=0;l[7]=addr;l[8]=w*4;l[9]=0;
    l[10]=0x40000060|(((w<<16)/1440&~1u)<<8);
    l[11]=0x40000060|(((height<<16)/1080&~1u)<<8);
    l[12]=0;
    for(unsigned i=13;i<=16;i++)l[i]=1;
    l[17]=0x80000000;
    return 1;
}
static int switch6(volatile unsigned *h,unsigned head,uint64_t hz){
    asm volatile("dsb sy":::"memory");
    h[68]=head;
    for(unsigned i=0;i<2;i++){
        if(!edge6(h,hz))return 0;
        if((h[71]&4095)==head)return 1;
    }
    return 0;
}
static int back6(struct Play6 *g,volatile unsigned *h,uint64_t hz){
    if(!g->active)return 1;
    if(!switch6(h,g->saved,hz))return 0;
    h[65]=g->ctrl;
    g->active=0;
    return 1;
}
#ifndef HVS6_MODEL
static int game6(struct Play6 *g,struct Media4 *m,const unsigned *fb,
                 volatile unsigned *h,volatile unsigned *t,uint64_t hz){
    if(g->disabled)return 0;
    unsigned post=mget(&m->posted);
    if(post==mget(&m->shown))return -1;
    unsigned w=m->width,y=m->height,head=h[71]&4095;
    unsigned next=g->active==GAME_B?GAME_A:GAME_B;
    unsigned addr=fb[0]+(next==GAME_A?0:0x200000);
    unsigned l[18];
    unsigned reason=1;
    if(fb[1]!=1920 || fb[2]!=1080 || fb[3]!=3840 || fb[4]!=2 ||
       !game6_list(l,w,y,addr))goto fallback;
    reason=2;
    if(((h[70]>>13)&3)!=2 ||
       (g->active && head!=g->active))goto fallback;
    if(!g->active){
        reason=3;
        if((head!=32 && head!=0x2a0) || !match6(h,head,fb[0]) ||
           h[4097]!=132905984 || h[4102]!=116451 || h[4107]!=h[4097] ||
           (h[87]&4095) || (h[103]&4095))goto fallback;
        g->saved=head;g->ctrl=h[65];
        h[65]=g->ctrl|256; /* background for the side bars */
    }
    const uint32_t *src=(const uint32_t*)(uintptr_t)PLAY_SURFACE;
    volatile uint32_t *dst=(volatile uint32_t*)(uintptr_t)addr;
    for(unsigned i=0;i<w*y;i++){
        if(!(i&1023))service30();
        dst[i]=src[i];
    }
    for(unsigned i=0;i<18;i++)h[4096+next+i]=l[i];
    g->active=next;
    reason=4;
    if(!switch6(h,next,hz))goto fallback;
    t[12]++;t[13]=(w<<16)|y;
    return 1;
fallback:
    t[16]=reason;t[17]=w;t[18]=y;t[19]=head;t[20]=post;
    g->disabled=1;t[14]++;
    back6(g,h,hz);
    return 0;
}
#endif
#endif
