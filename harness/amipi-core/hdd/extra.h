/* SPDX-License-Identifier: MPL-2.0
 * Only the contiguous unused tail of the Direct builder layout.
 * Never reinterpret a GPT, EBR, different card geometry or unknown slot.
 * Unit 2 is published only on the NEXT boot. */
#pragma once
#include "../../direct-os4/jit/emmc.h"
#include <stdint.h>
struct dm_tail {
    unsigned base,capacity,free,created;
    uint8_t mbr[512];
    int (*raw)(unsigned,unsigned,uint8_t *,int);
};
static unsigned tail_le(const uint8_t *p){
    return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;
}
static void tail_init(struct dm_tail *t,unsigned total,unsigned start,unsigned length,
                      int (*raw)(unsigned,unsigned,uint8_t *,int)){
    t->base=t->capacity=t->free=t->created=0;t->raw=raw;
    if(!direct_area(start,length) ||
       total<start+length+8192 || !raw(0,1,t->mbr,0))return;
    uint8_t *m=t->mbr+446;
    if(m[64]!=85||m[65]!=170||m[4]!=12||tail_le(m+8)!=2048||tail_le(m+12)!=258048||
       m[20]!=0x76||tail_le(m+24)!=start||tail_le(m+28)!=length)return;
    for(unsigned i=48;i<64;i++)if(m[i])return;
    unsigned n=(total-start-length)&~2047u;
    t->base=start+length;
    if(m[36]==0x76 && tail_le(m+40)==t->base && tail_le(m+44)==n){
        t->capacity=n;return;
    }
    for(unsigned i=32;i<48;i++)if(m[i])return;
    t->free=n;
}
static int tail_match(struct dm_tail *t,uint8_t *data){
    if(!t->raw(0,1,data,0))return 0;
    for(unsigned i=0;i<512;i++)if(data[i]!=t->mbr[i])return 0;
    return 1;
}
static unsigned tail_create(struct dm_tail *t){
    uint8_t data[4096],zero[4096];
    if(!t->free||t->created||t->capacity||!tail_match(t,data))return 0;
    t->created=1;
    unsigned n=t->free;t->free=0;
    for(unsigned j=0;j<4096;j++)zero[j]=0;
    for(unsigned i=0;i<4096;i+=8){
        if(!t->raw(t->base+i,8,zero,1)||!t->raw(t->base+i,8,data,0))return 0;
        for(unsigned j=0;j<4096;j++)if(data[j])return 0;
    }
    if(!tail_match(t,data))return 0;
    uint8_t *p=t->mbr+478;
    p[4]=0x76;
    for(unsigned i=0;i<4;i++){p[8+i]=t->base>>(8*i);p[12+i]=n>>(8*i);}
    return t->raw(0,1,t->mbr,1)&&tail_match(t,data);
}
static int tail_io(struct dm_tail *t,unsigned a,unsigned n,uint8_t *p,unsigned op){
    if(!n||n>8||n>t->capacity||a>t->capacity-n||op>2)return 0;
    if(!op)return t->raw(t->base+a,n,p,0)!=0;
    /* 1: filesystem data. 2: one sector from a validated journal. */
    if(op==1?a<4096:(a>=4096||n!=1))return 0;
    uint8_t data[4096];
    if(!t->raw(t->base+a,n,p,1)||!t->raw(t->base+a,n,data,0))return 0;
    for(unsigned i=0;i<n*512;i++)if(data[i]!=p[i])return 0;
    return 1;
}
