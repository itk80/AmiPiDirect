/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#include <assert.h>
#include <string.h>
static uint8_t video[16<<20],stage[1920*1080*2],expected[4096];
#define AT(a) ((a)==0x68900000u?stage:video+(a))
#define DIRECT_GPU_PAGES
#define D21
#define CM4_RUN
static unsigned video_translate(unsigned va){return va==0x40000000?4096:0;}
#include "../../direct-os4/jit/rtg.h"
#include "compose.h"
int main(void){
    static struct Video v;
    (void)video_io;
    v.mapped=4096;
    for(unsigned i=0;i<4096;i++){
        v.page[i]=i*4096;gpu_pages[i]=video+i*4096;
    }
    for(unsigned i=0;i<sizeof expected;i++)expected[i]=video[i]=i*23;
    memmove(expected+8,expected,3072);
    v.reg[9]=8;v.reg[10]=v.reg[11]=v.reg[12]=1024;v.reg[13]=3;
    assert(rectangle(&v,1) && !memcmp(video,expected,4096));
    v.reg[14]=0x1234;assert(rectangle(&v,2) && video[8]==0x12 && video[9]==0x34);
    assert(rectangle(&v,4) && video[8]==0xed && video[9]==0xcb);
    for(unsigned unit=2;unit<=4;unit+=2)for(unsigned off=0;off<8;off+=unit){
        memset(video,0xcc,16384);
        v.reg[9]=4088+off;v.reg[11]=4104+unit;v.reg[12]=4096+unit;
        v.reg[13]=2;v.reg[14]=0x1234abcd;
        assert(rectangle(&v,unit==2?2:3));
        for(unsigned i=0;i<16384;i++){
            unsigned rel=i-v.reg[9],x=rel%v.reg[11];
            unsigned want=rel/v.reg[11]<2 && x<v.reg[12]?
                (v.reg[14]>>(8*(unit-1-x%unit)))&255:0xcc;
            assert(video[i]==want);
        }
    }
    unsigned a[]={4088,4090,12287,64,64,32,(31<<16)|2,255,5};
    for(unsigned i=0;i<128;i++)expected[i]=video[4088+i]=i;
    assert(submit4(a)==1 && !memcmp(video+4090,expected,62) && !memcmp(video+4154,expected+64,62));
    a[0]=0x40000ffc;a[8]=17;
    assert(submit4(a)==2 && !memcmp(video+4090,expected,62));
    a[0]=8188;a[8]=15;a[7]=173;
    for(unsigned i=0;i<128;i++){video[8188+i]=i*3;video[12287+i]=i*5;}
    memcpy(expected,video+4090,128);
    for(unsigned y=0;y<2;y++)for(unsigned x=0;x<31;x++)
        mask565Pixel(expected+64*y+2*x,video+8188+64*y+2*x,video[12287+y*32+x],173);
    assert(submit4(a)==1 && !memcmp(expected,video+4090,128));
    a[1]=VR_BYTES-4;assert(!submit4(a));
    a[1]=4090;a[8]=5;a[7]=0;assert(submit4(a)==1 && !memcmp(expected,video+4090,128));
    /* Disjoint, three different pitches and page boundaries. Compare
     * the entire destination, including padding. */
    static uint8_t ref[32768];
    unsigned b[]={4090,65534,131071,534,542,271,(257<<16)|50,255,5};
    for(unsigned flags=5;flags<=15;flags+=10)for(unsigned alpha=173;alpha<=255;alpha+=82){
        b[7]=alpha;b[8]=flags;
        for(unsigned i=0;i<160000;i++)video[i]=(i*73+i/113)&255;
        memcpy(ref,video+b[1],sizeof ref);
        for(unsigned y=0;y<50;y++)for(unsigned x=0;x<257;x++)
            mask565Pixel(ref+y*b[4]+2*x,video+b[0]+y*b[3]+2*x,
                         flags&2?video[b[2]+y*b[5]+x]:255,alpha);
        assert(submit4(b)==1 && !memcmp(ref,video+b[1],sizeof ref));
    }
    /* A disjoint guest range mapped back onto source. */
    b[0]=0;b[1]=65538;b[8]=5;b[3]=b[4]=514;
    for(unsigned i=0;i<7;i++)gpu_pages[16+i]=gpu_pages[i];
    memcpy(ref,video,25700);
    assert(submit4(b)==1 && !memcmp(ref,video+2,25700));
    struct surface4 out={.page={video,video},.count=2},in={.page={video+4096},.count=1};
    assert(!separate4(&out,&in,0));
    out.count=1;
    assert(separate4(&out,&in,0) && !separate4(&out,&in,&out));
    /* E17. A rejected operation must not leave the current generation
     * live for the next transfer, even when both hit the same bucket. */
    for(unsigned i=0;i<256;i++){
        struct surface4 one={.page={video+4096*i},.count=1};
        struct surface4 two={.page={video+4096*(i^1)},.count=1};
        assert(!separate4(&one,&one,0));
        assert(separate4(&two,&one,0));
        assert(!separate4(&one,&two,&one));
        assert(separate4(&one,&two,&two));
    }
    /* Snapshot transfer with short tails, unaligned start and a
     * discontinuous page crossing. Do not touch bytes outside the row. */
    struct surface4 split={.page={video,video+8192},.count=2,.pitch=384,.offset=3966};
    for(unsigned i=0;i<16384;i++)video[i]=(i*29+i/31)&255;
    for(unsigned bytes=2;bytes<=384;bytes+=2){
        memset(ref,0x55,1024);
        rows4(&split,ref+1,bytes,2,0);
        for(unsigned j=0;j<2;j++)for(unsigned k=0;k<bytes;k++){
            unsigned pos=split.offset+j*split.pitch+k;
            assert(ref[1+j*bytes+k]==split.page[pos>>12][pos&4095]);
        }
        assert(ref[0]==0x55 && ref[2*bytes+1]==0x55);
    }
}
