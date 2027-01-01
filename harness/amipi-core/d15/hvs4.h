/* SPDX-License-Identifier: MPL-2.0
 * E15 automatic scanout. BCM2711 HVS5 channel 1, the scaled RGB565 list
 * observed on CM4 Lite. See Linux vc4_regs.h and bcm2711.dtsi. */
struct Hvs4 {
    unsigned src,original,epoch,head;
    unsigned stable,miss,stuck;
    uint64_t retry;
};
static unsigned bus4(struct Video *v){
    unsigned off=v->reg[6],first=v->page[off>>12]+(off&4095);
    if(!first || first>0x40000000-FRAME4 || (first&31))return 0;
    for(unsigned i=off>>12;i<=(off+FRAME4-1)>>12;i++)
        if(v->page[i]!=(first&~4095u)+4096*(i-(off>>12)))return 0;
    return first|0xc0000000;
}
static int list4(volatile unsigned *l,unsigned ptr){
    return l[0]==0x50805804 && l[1]==0x300055 && l[2]==0xfff0 &&
           l[3]==0x3d806d5 && l[4]==0x4380780 && l[6]==ptr && l[8]==3840;
}
/* HVS5 channel 1 field counter. Bound waits even if HDMI is unplugged.
 * This is the HVS field boundary, not the HDMI connector's blank IRQ. */
#ifndef HVS4_MODEL
static int edge4(volatile unsigned *h){
    uint64_t start,hz,now;
    asm volatile("mrs %0,cntpct_el0; mrs %1,cntfrq_el0":"=r"(start),"=r"(hz));
    unsigned field=h[22]>>14&63;
    do{
        if((h[22]>>14&63)!=field)return 1;
        asm volatile("mrs %0,cntpct_el0":"=r"(now));
    }while(now-start<hz/50);
    return 0;
}
#endif
static void leave4(struct Hvs4 *s,volatile unsigned *h,volatile unsigned *t){
    volatile unsigned *l=h+4096+s->head;
    if(list4(l,s->src)){
        if(!edge4(h))t[60]++;
        if(list4(l,s->src)){
            l[6]=s->original;
            asm volatile("dsb sy":::"memory");
            if(!edge4(h))t[60]++;
        }
    }
    t[55]=l[6];t[49]=0;t[58]++;
    s->src=0;s->stable=0;
    __atomic_store_n(t+62,0,__ATOMIC_RELEASE);
}
static int enter4(struct Hvs4 *s,struct Video *v,const unsigned *fb,unsigned epoch,
                  volatile unsigned *seq,volatile unsigned *h,volatile unsigned *t,
                  uint64_t now,uint64_t hz){
    if(t[63]){t[63]=0;s->retry=now+hz;t[61]++;}
    if(now<s->retry)return 0;
    unsigned head=h[9],orig=fb[0]|0xc0000000u;
    int first=!s->src;
    if(first){
        if(s->epoch!=epoch){s->epoch=epoch;s->stable=0;}
        if(++s->stable<3)return 0;
        unsigned addr=bus4(v);
        if(!addr || fb[0]>0x40000000-FRAME4 || addr==orig ||
           head>4096-16 || !list4(h+4096+head,orig)){
            t[36]=v->reg[6];t[37]=v->page[v->reg[6]>>12];t[38]=addr;t[39]++;
            t[56]=1;s->retry=now+hz;return 0;
        }
        s->src=addr;s->original=orig;s->head=head;
        s->miss=s->stuck=0;
        t[62]=1;
        asm volatile("dmb ish":::"memory");
    }
    volatile unsigned *l=h+4096+s->head;
    if(s->epoch!=epoch){t[13]++;return 0;}
    /* The list is live. Recheck a transient read during scanline rollover
     * before switching buffers. Never write unless ownership is confirmed. */
    if(head!=s->head || !list4(l,first?orig:s->src)){
        t[14]++;t[15]=head;t[16]=l[0];t[17]=l[6];t[18]=h[22];
        unsigned count=0;
        while(h[9]!=s->head || !list4(l,first?orig:s->src)){
            if(++count==64){t[19]++;return 0;}
        }
    }
    if(__atomic_load_n(seq,__ATOMIC_ACQUIRE)!=epoch){t[20]++;return 0;}
    /* HVS is not snooping ARM write-back caches. Clean, never invalidate. */
    uintptr_t base=s->src&0x3fffffff;
    /* P96 can start a screen halfway into a cache line. Clean both
     * boundary lines without invalidating neighbouring allocations. */
    for(uintptr_t a=base&~(uintptr_t)63;a<base+FRAME4;a+=64)asm volatile("dc cvac,%0"::"r"(a):"memory");
    asm volatile("dsb sy":::"memory");
    if(first){
        if(!edge4(h)){t[60]++;s->retry=now+hz;return 0;}
#ifndef HVS4_MODEL
        /* Keep the periodic cache clean out of the list reload window. */
        uint64_t edge,cur;
        asm volatile("mrs %0,cntpct_el0":"=r"(edge));
        do{asm volatile("mrs %0,cntpct_el0":"=r"(cur));}while(cur-edge<hz/1000);
#endif
        if(head!=h[9]||!list4(l,orig)){t[21]++;return 0;}
    }
    if(__atomic_load_n(seq,__ATOMIC_ACQUIRE)!=epoch){t[20]++;return 0;}
    if(first){
        l[6]=s->src;
        asm volatile("dsb sy":::"memory");
        t[57]++;t[56]=0;
        if(v->reg[6]){t[40]=v->reg[6];t[41]=s->src;}
    }
    /* Just like the admission check, sample the pointer again before
     * declaring loss of ownership. Never repair it by writing a new value. */
    unsigned observed=l[6];
    if(observed!=s->src){
        t[43]++;t[44]=observed;
        for(unsigned n=0;n<64 && observed!=s->src;n++)observed=l[6];
    }
    t[49]=observed;t[50]++;
    if(v->reg[6])t[42]++;
    unsigned context=l[7],field=h[22]>>14&63;
    if(context-s->src<FRAME4){t[51]++;s->miss=0;}else s->miss++;
    s->stuck=field==t[53]?s->stuck+1:0;
    t[52]=context;t[53]=field;t[54]=s->src;
    if(s->miss>=4||s->stuck>=4||t[49]!=s->src){
        if(s->miss>=4)t[45]++;
        if(s->stuck>=4)t[46]++;
        if(observed!=s->src)t[47]++;
        t[59]++;t[56]=2;s->retry=now+hz;return 0;
    }
    return 1;
}
