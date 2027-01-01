/* SPDX-License-Identifier: MPL-2.0
 * APF1. Raw access belongs exclusively to the boot CPU, before APSD opens.
 * All wire fields BE except the MBR. Never derive write LBAs from guest data. */
#pragma once
#include "../../direct-os4/jit/emmc.h"
#define FB_BASE 262144u
#define FB_MAGIC 0x41504631u
typedef int (*fb_io)(unsigned,unsigned,uint8_t *,int);
static unsigned fb_get(const uint8_t *p,unsigned word){
    p+=4*word;
    return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|(p[2]<<8)|p[3];
}
static void fb_put(uint8_t *p,unsigned word,unsigned x){
    p+=4*word;p[0]=x>>24;p[1]=x>>16;p[2]=x>>8;p[3]=x;
}
static unsigned fb_crc(const uint8_t *p,unsigned n){
    unsigned v=~0u;
    while(n--){
        v^=*p++;
        for(unsigned i=0;i<8;i++)v=(v>>1)^(0xedb88320u & (0u-(v&1)));
    }
    return ~v;
}
static void fb_zero(uint8_t *p){
    for(unsigned i=0;i<512;i++)p[i]=0;
}
static void fb_sum(uint8_t *p,unsigned count,unsigned pos){
    fb_put(p,pos,0);
    unsigned s=0;
    for(unsigned i=0;i<count;i++)s+=fb_get(p,i);
    fb_put(p,pos,0u-s);
}
static int fb_write(fb_io io,unsigned lba,unsigned n,uint8_t *data){
    static uint8_t check[4096] __attribute__((aligned(64)));
    if(!n||n>8||!io(lba,n,data,1)||!io(lba,n,check,0))return 0;
    for(unsigned i=0;i<n*512;i++)if(check[i]!=data[i])return 0;
    return 1;
}
/* Empty DOS7. Reserve the two boot blocks. Root at midpoint followed by
 * bitmap extensions (127 pointers each) and bitmap pages (4064 bits each). */
static int fb_format(fb_io io,unsigned first,unsigned size,const uint8_t *name){
    static uint8_t buf[4096] __attribute__((aligned(64)));
    unsigned mid=size/2,maps=(size-2+4063)/4064,ext=maps>25?(maps-25+126)/127:0;
    unsigned used=1+ext+maps,base=mid+1+ext;
    if(size<32768 || used>=mid || !name[0] || name[0]>30)return 0;
    for(unsigned at=0;at<ext+maps;){
        unsigned n=ext+maps-at;
        if(n>8)n=8;
        for(unsigned i=0;i<n;i++){
            uint8_t *p=buf+i*512;
            unsigned idx=at+i;
            fb_zero(p);
            if(idx<ext){
                for(unsigned j=0,k=25+idx*127;j<127 && k+j<maps;j++)fb_put(p,j,base+k+j);
                if(idx+1<ext)fb_put(p,127,mid+idx+2);
            }else{
                unsigned start=2+(idx-ext)*4064;
                for(unsigned j=0;j<127;j++){
                    unsigned a=start+j*32,v=~0u;
                    if(a>=size)v=0;
                    else if(a+32>size || (a<mid+used && a+32>mid)){
                        for(unsigned k=0;k<32;k++)
                            if(a+k>=size || (a+k>=mid && a+k<mid+used))v&=~(1u<<k);
                    }
                    fb_put(p,1+j,v);
                }
                fb_sum(p,128,0);
            }
        }
        if(!fb_write(io,first+mid+1+at,n,buf))return 0;
        at+=n;
    }
    fb_zero(buf);fb_put(buf,0,2);fb_put(buf,3,72);fb_put(buf,78,~0u);
    for(unsigned i=0;i<25 && i<maps;i++)fb_put(buf,79+i,base+i);
    if(ext)fb_put(buf,104,mid+1);
    for(unsigned i=0;i<=name[0];i++)buf[432+i]=name[i];
    fb_put(buf,117,used);fb_put(buf,124,0x444f5307);fb_put(buf,127,1);
    fb_sum(buf,128,5);
    if(!fb_write(io,first+mid,1,buf))return 0;
    fb_zero(buf);fb_zero(buf+512);fb_put(buf,0,0x444f5307);fb_put(buf,2,mid);
    return fb_write(io,first,2,buf);
}
static int fb_mark(fb_io io,unsigned lba,unsigned id,unsigned size,int write){
    uint8_t b[512] __attribute__((aligned(64)));
    if(write){
        fb_zero(b);fb_put(b,0,FB_MAGIC+lba);fb_put(b,1,id);fb_put(b,2,size);
        fb_put(b,127,fb_crc(b,508));
        return fb_write(io,lba,1,b);
    }
    if(!io(lba,1,b,0))return -1;
    if(fb_get(b,0)==FB_MAGIC+lba && fb_get(b,1)==id && fb_get(b,127)==fb_crc(b,508))
        return fb_get(b,2)==size?1:-1;
    for(unsigned i=0;i<512;i++)if(b[i])return 2; /* torn record */
    return 0;
}
static void fb_length(uint8_t *m,unsigned n){
    for(unsigned i=0;i<4;i++)m[474+i]=n>>(8*i);
}
/* 24 intent, 32 data durable, 40 complete. An interrupted write of a
 * record is retried only from the preceding verified phase. */
static unsigned fb_setup(fb_io io,uint64_t total,uint8_t *m,int writable){
    static uint8_t plan[512],t[9][512],b[512];
    unsigned current=direct_le32(m+474);
    if(fb_get(m,100)!=FB_MAGIC)return current;
    unsigned id=fb_get(m,101);
    int done=fb_mark(io,40,id,current,0);
    if(done==1)return current;
    if(done<0 || !writable || total<=FB_BASE || !io(8,1,plan,0) ||
       fb_get(plan,0)!=FB_MAGIC || fb_crc(plan,508)!=id || fb_get(plan,127)!=id)return 0;
    unsigned seed=fb_get(plan,1),n=fb_get(plan,2),grow=fb_get(plan,3);
    if(n<2||n>8||grow>1||!direct_area(FB_BASE,seed)||seed>total-FB_BASE||
       fb_get(plan,4)!=seed/2048-2)return 0;
    fb_length(m,seed);fb_put(m,101,0);
    if(fb_crc(m,512)!=fb_get(plan,85)||!direct_mbr(m,total,seed)||m[482]||m[498])return 0;
    fb_put(m,101,id);
    unsigned end=seed,offset[9];offset[2]=seed;
    for(unsigned i=0;i<=n;i++){
        if(!io(9+i,1,t[i],0)||fb_crc(t[i],512)!=fb_get(plan,76+i))return 0;
        if(i==0){if(!valid_rdb(t[0])||fb_get(t[0],7)!=1)return 0;continue;}
        if(fb_get(t[i],0)!=0x50415254||fb_get(t[i],1)!=64||
           fb_get(t[i],4)!=(i==n?~0u:i+1)||fb_get(t[i],48)!=0x444f5307)return 0;
        if(i==1){
            if(fb_get(t[i],41)!=8||fb_get(t[i],42)!=seed/512-1)return 0;
            continue;
        }
        uint64_t mb=fb_get(plan,3+i);
        if(i==n&&grow)mb=(total-FB_BASE-end)/2048;
        if(mb<16||mb>0xfffffu-end/2048||!plan[16+32*i]||plan[16+32*i]>30)return 0;
        offset[i]=end;
        fb_put(t[i],41,end/512);
        end+=(unsigned)mb*2048;
        if(end>total-FB_BASE)return 0;
        fb_put(t[i],42,end/512-1);fb_sum(t[i],64,2);
    }
    if(!io(FB_BASE+4096,1,b,0)||fb_crc(b,512)!=fb_get(plan,88))return 0;
    int intent=fb_mark(io,24,id,end,0),ready=fb_mark(io,32,id,end,0);
    if(intent<0||ready<0||(done && ready!=1)||(ready && intent!=1))return 0;
    if(ready!=1){
        if(current!=seed)return 0;
        for(unsigned i=0;i<2;i++)
            if(!io(FB_BASE+i,1,b,0)||fb_crc(b,512)!=fb_get(plan,86+i))return 0;
        if(intent!=1 && !fb_mark(io,24,id,end,1))return 0;
        for(unsigned i=2;i<=n;i++){
            unsigned stop=i==n?end:offset[i+1];
            if(!fb_format(io,FB_BASE+offset[i],stop-offset[i],plan+16+32*i))return 0;
        }
        if(!fb_mark(io,32,id,end,1))return 0;
    }
    /* Publishing metadata never formats a data volume again. */
    for(unsigned i=2;i<=n;i++)if(!fb_write(io,FB_BASE+i,1,t[i]))return 0;
    unsigned cyl=end/512;
    fb_put(t[0],16,cyl);fb_put(t[0],20,cyl);fb_put(t[0],24,cyl);
    fb_put(t[0],25,cyl);fb_put(t[0],35,cyl-1);fb_sum(t[0],64,2);
    if(!fb_write(io,FB_BASE+1,1,t[1])||!fb_write(io,FB_BASE,1,t[0]))return 0;
    fb_length(m,end);
    if(current!=end && !fb_write(io,0,1,m))return 0;
    return fb_mark(io,40,id,end,1)?end:0;
}
