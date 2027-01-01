/* SPDX-License-Identifier: MPL-2.0
 * D32 C565 on Cortex-A72. See Hardware/boards/rtg_composite.h.
 * Validate ALL mappings first, keep a private snapshot for potential aliasing. Even disjoint guest addresses can alias the same physical page. */
#pragma once
#include "../d32/comp.h"
#include "../../../Hardware/boards/rtg_mask565.h"
#include "mask17.h"
struct surface4 { uint8_t *page[4096]; unsigned offset,pitch,count; };
static unsigned comp4stats[11];
static int pin4(struct surface4 *s,unsigned a,unsigned pitch,unsigned bytes,unsigned h,int vram){
    uint64_t len=(uint64_t)(h-1)*pitch+bytes;
    s->offset=a&4095;s->pitch=pitch;
    if(pitch<bytes || pitch>65535 || len+s->offset>VR_BYTES ||
       len+a>(vram?VR_BYTES:0x100000000ull))return 1;
    s->count=(len+s->offset+4095)>>12;
    for(unsigned i=0;i<s->count;i++){
        unsigned va=(a&~4095u)+4096*i;
        if(vram)s->page[i]=gpu_pages[va>>12];
        else{
            unsigned pa=video_translate(va);
            if(!pa)return 2;
            s->page[i]=(uint8_t*)AT(pa);
        }
        if(!s->page[i])return 1;
    }
    return 0;
}
static void rows4(struct surface4 *s,uint8_t *temp,unsigned bytes,unsigned h,int commit){
    for(unsigned y=0;y<h;y++){
        unsigned pos=s->offset+y*s->pitch;
        for(unsigned left=bytes;left;){
            unsigned n=4096-(pos&4095);
            if(n>left)n=left;
            uint8_t *p=s->page[pos>>12]+(pos&4095);
            if(commit)stream4(p,temp,n,3);else stream4(temp,p,n,3);
            pos+=n;temp+=n;left-=n;
        }
    }
}
/* Serialized on CPU1. Page tags may collide, in which case we keep the
 * snapshot path. Repeated destination pages also require a snapshot. */
static int separate4(struct surface4 *dst,struct surface4 *src,struct surface4 *mask){
    static uint64_t seen[1024];
    struct surface4 *all[]={dst,src,mask};
    /* Avoid clearing 8 KiB per operation. An old generation denotes
     * an empty bucket. Reset all generation tags on wrap. */
    static unsigned stamp[1024],generation;
    if(!++generation){
        for(unsigned i=0;i<1024;i++)stamp[i]=0;
        generation=1;
    }
    for(unsigned k=0;k<3 && all[k];k++){
        for(unsigned i=0;i<all[k]->count;i++){
            unsigned tag=((uintptr_t)all[k]->page[i]>>12)&65535;
            uint64_t bit=1ull<<(tag&63);
            if(stamp[tag>>6]!=generation){
                if(k)continue;
                stamp[tag>>6]=generation;
                seen[tag>>6]=0;
            }
            if(seen[tag>>6]&bit)return 0;
            if(!k)seen[tag>>6]|=bit;
        }
    }
    return 1;
}
static unsigned submit4(const unsigned *a){
    static struct surface4 src,dst,mask;
    static uint8_t opaque[1920];
    static int initialized;
    unsigned w=a[6]>>16,h=a[6]&65535,alpha=a[7],flags=a[8];
    if(!w || w>1920 || !h || h>1080 || alpha>255 || !(flags&1) ||
       flags>31 || ((a[0]|a[1]|a[3]|a[4])&1))return 0;
    int err=pin4(&dst,a[1],a[4],2*w,h,1);
    if(!err)err=pin4(&src,a[0],a[3],2*w,h,flags&4);
    if(!err && (flags&2))err=pin4(&mask,a[2],a[5],w,h,flags&8);
    if(err){
        if(err==2 && (flags&16)){comp4stats[10]++;return 2;}
        comp4stats[3]++;return 0;
    }
    uint8_t *temp=(uint8_t*)AT(0x68900000u);
    int direct=w*h>=4096 && separate4(&dst,&src,(flags&2)?&mask:0);
    int copy=alpha==255 && !(flags&2);
    if(copy && !direct){
        rows4(&src,temp,w*2,h,0);comp4stats[0]++;
    }else{
        if(!initialized){for(unsigned x=0;x<1920;x++)opaque[x]=255;initialized=1;}
        if(!direct)rows4(&dst,temp,w*2,h,0);
        for(unsigned y=0;y<h;y++){
            unsigned s=src.offset+y*src.pitch,m=mask.offset+y*mask.pitch,d=dst.offset+y*dst.pitch;
            for(unsigned x=0;x<w;){
                unsigned n=(4096-(s&4095))/2;
                if(n>w-x)n=w-x;
                if((flags&2) && n>4096-(m&4095))n=4096-(m&4095);
                if(direct && n>(4096-(d&4095))/2)n=(4096-(d&4095))/2;
                uint8_t *to=direct?dst.page[d>>12]+(d&4095):temp+2*(y*w+x);
                const uint8_t *from=src.page[s>>12]+(s&4095);
                if(copy)stream4(to,from,n*2,3);
                else {
                    const uint8_t *cov=(flags&2)?mask.page[m>>12]+(m&4095):opaque;
                    if(n>=8){
                        if(alpha==255)mask17(to,from,cov,n&~7u);
                        else pi5MaskSpan(to,from,cov,alpha,n&~7u);
                    }
                    for(unsigned j=n&~7u;j<n;j++)mask565Pixel(to+j*2,from+j*2,cov[j],alpha);
                }
                d+=2*n;x+=n;s+=2*n;m+=n;
            }
        }
        if(copy)comp4stats[0]++;
        else if(flags&2){comp4stats[2]++;comp4stats[9]++;}else comp4stats[1]++;
    }
    if(!direct)rows4(&dst,temp,w*2,h,1);
    return 1;
}
