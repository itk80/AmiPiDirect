/* SPDX-License-Identifier: MPL-2.0 */
#ifdef N2_WRITE
static int store2(const struct block0 *d,uint64_t start,unsigned count,const uint8_t *src){
    if(failed1 || !count || count>d->max_io || start>=d->blocks || count>d->blocks-start)return 0;
#ifdef N7
    for(unsigned i=0;i<count*d->bytes;i+=8){
        uint64_t x;__builtin_memcpy(&x,src+i,8);pool1.words[i/8]=x;
    }
#else
    for(unsigned i=0;i<count*d->bytes;i++)pool1.data[i]=src[i];
#endif
    unsigned cdw12=count-1;
#ifdef N8
    /* Force Unit Access per command, including every MDTS fragment. */
    cdw12|=1u<<30;
#endif
    return command2(1,1,ns1,dma1(pool1.data),start,start>>32,cdw12,count*d->bytes);
}
static int flush2(void){return command2(1,0,ns1,0,0,0,0,0);}
#endif
#ifdef N3
#include "server.inc"
#endif
#if defined(DIRECT_CARD) && defined(N5) && !defined(CM4_NVBOOT)
#include "../hdd/firstboot.h"
static struct block0 fb_nv;
static int fb_raw(unsigned a,unsigned n,uint8_t *p,int wr){
    if(!wr)return read0(&fb_nv,a,n,p,512*n);
#ifdef DIRECT_COW
    return 0;
#else
    return store2(&fb_nv,a,n,p) && flush2();
#endif
}
#endif
#ifdef CM5_DATA
static int test2(struct block0 *d,const char *model){
    (void)model;
    if(ns1!=1 || !nv4_clone(d))return 0;
    media3=*d;media3.context=&media3;
    return 1;
}
#elif !defined(CM4_NVBOOT)
static int test2(struct block0 *d,const char *model){
    static uint8_t page[8192],check[8192];
    unsigned n=d->max_io;
    uint64_t pos=d->blocks-n;
    if(!read0(d,pos,n,page,sizeof page))return 0;
    for(unsigned i=0;i<n;i++)
        if(!read0(d,pos+i,1,check+i*d->bytes,d->bytes))return 0;
    for(unsigned i=0;i<sizeof page;i++)if(page[i]!=check[i])return 0;
    uint64_t t=counter();
    for(unsigned i=0;i<128;i++)if(!read0(d,(uint64_t)i*n,n,page,sizeof page))return 0;
    metric1("N2 1MiB us",(counter()-t)*1000000/bcm2712_cntfrq());
#if defined(N2_WRITE) || defined(N3)
    /* Disposable test target only. No filesystem is attached. */
#if !defined(N2_VIRT) || defined(DIRECT_CARD)
#ifdef DIRECT_CARD
    if(d->bytes!=512 || ns1!=1 ||
       !read0(d,0,1,page,sizeof page))return 0;
#if defined(N5) && !defined(CM4_NVBOOT)
    if(fb_get(page,100)==FB_MAGIC){
        if(get3(page+432)!=0x41444e56 || get3(page+436)!=0x4d453031)return 0;
        fb_nv=*d;fb_nv.context=&fb_nv;
#ifdef DIRECT_COW
        if(!fb_setup(fb_raw,d->blocks,page,0))return 0;
#else
        if(!fb_setup(fb_raw,d->blocks,page,1))return 0;
#endif
    }
#endif
    if(!slice5(page) || d->blocks<SOURCE5)return 0;
#else
    static const char expected[]="N1 SSDPR-PX600L-512-80";
    for(unsigned i=0;i<43;i++)
        if(model[i]!=(i<sizeof expected-1?expected[i]:' '))return 0;
    if(d->blocks!=1000215216 || d->bytes!=512 || ns1!=1)return 0;
#ifndef N3
    if(!read0(d,0,n,page,sizeof page))return 0;
    for(unsigned i=0;i<sizeof page;i++)if(page[i] || check[i])return 0;
    report("N2 TARGET OK");
#endif
#endif
#endif
#ifdef N3
    if(d->bytes!=512)return 0;
    media3=*d;media3.context=&media3;
#ifdef N7
    media3.max_io=max7;
#endif
    return 1;
#else
    static uint8_t original[8192];
    if(!read0(d,pos,n,original,sizeof original))return 0;
    for(unsigned i=0;i<sizeof page;i++)page[i]=(uint8_t)(i*71+(i>>8)+31);
    if(!store2(d,pos,n,page)||!flush2()||!read0(d,pos,n,check,sizeof check))return 0;
    for(unsigned i=0;i<sizeof page;i++)if(page[i]!=check[i]){failed1=1;return 0;}
    report("N2 WRITE FLUSH READ OK");
    if(!store2(d,pos,n,original)||!flush2()||!read0(d,pos,n,check,sizeof check))return 0;
    for(unsigned i=0;i<sizeof page;i++)if(original[i]!=check[i]){failed1=1;return 0;}
    report("N2 RESTORED");
#ifdef N2_VIRT
    /* Inject a real LBA range error, then check no more submissions. */
    if(issue1(1,2,ns1,dma1(pool1.data),d->blocks,d->blocks>>32)||!failed1)return 0;
    unsigned before=seq1[1];
    if(store2(d,pos,n,page)||flush2()||seq1[1]!=before)return 0;
    report("N2 LOCK OK");
#endif
#endif
#endif
    return 1;
}

#endif /* !CM4_NVBOOT */
