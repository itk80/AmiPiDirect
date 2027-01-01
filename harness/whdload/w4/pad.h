/* SPDX-License-Identifier: MPL-2.0
 * Small HID subset: one gamepad/joystick application collection, one
 * report ID, unsigned byte X/Y, hat and up to seven one-bit buttons.
 * Ignore unsupported descriptors, never reinterpret them as boot mice. */
#pragma once
#include <stdint.h>
struct W4Pad {unsigned id,bits,x,y,hat,hat_base,button[7],value;};
static inline int pad_desc(struct W4Pad *p,const uint8_t *b,unsigned n){
    *p=(struct W4Pad){0};
    unsigned page=0,usage[32],count=0,first=0,last=0,depth=0,sz=0,num=0,min=0,max=0;
    for(unsigned i=0;i<n;){
        unsigned tag=b[i++],len=tag&3,val=0;
        if(len==3)len=4;
        if(tag==254 || len>n-i)return 0;
        for(unsigned j=0;j<len;j++)val|=(unsigned)b[i++]<<(8*j);
        switch(tag&252){
        case 0x04:page=val;break;
        case 0x14:min=val;break;
        case 0x24:max=val;break;
        case 0x74:sz=val;break;
        case 0x94:num=val;break;
        case 0x84:if(!val || val>255 || p->id || p->bits)return 0;p->id=val;break;
        case 0xa4:case 0xb4:return 0;
        case 0x08:if(count==32)return 0;usage[count++]=val;break;
        case 0x18:first=val;break;
        case 0x28:last=val;break;
        case 0xa0:
            if(!depth && (val!=1 || page!=1 || count!=1 || (usage[0]!=4 && usage[0]!=5)))return 0;
            depth++;break;
        case 0xc0:if(!depth)return 0;depth--;break;
        case 0x80:
            if(!depth || !sz || sz>32 || !num || num>512 || p->bits+sz*num>512)return 0;
            for(unsigned j=0;j<num;j++,p->bits+=sz){
                unsigned u=j<count?usage[j]:first && first<=last && j<=last-first?first+j:0;
                if((val&7)!=2)continue;
                unsigned at=p->bits+1;
                if(page==1 && sz==8 && min==0 && max==255){
                    if(u==48)p->x=at;
                    if(u==49)p->y=at;
                }
                if(page==1 && u==57 && sz==4 && min<=1 && max==min+7){
                    p->hat=at;p->hat_base=min;
                }
                if(page==9 && sz==1 && u>=1 && u<=7)p->button[u-1]=at;
            }
        }
        if(!(tag&12))first=last=count=0;
    }
    return !depth && p->button[0] && (p->hat || (p->x && p->y));
}
static inline unsigned pad_bits(const uint8_t *r,unsigned off,unsigned n){
    unsigned v=0;
    for(unsigned i=0;i<n;i++,off++)v|=((r[off/8]>>(off%8))&1u)<<i;
    return v;
}
static inline void pad_report(struct W4Pad *p,const uint8_t *r,unsigned bytes){
    if(p->id){if(!bytes || *r++!=p->id)return;bytes--;}
    if(bytes*8<p->bits || !p->bits)return;
    unsigned v=0;
    if(p->hat){
        static const uint8_t dir[]={1,9,8,10,2,6,4,5};
        unsigned a=pad_bits(r,p->hat-1,4)-p->hat_base;
        if(a<8)v=dir[a];
    }
    if(!v && p->x && p->y){
        unsigned x=pad_bits(r,p->x-1,8),y=pad_bits(r,p->y-1,8);
        v=(x<64?4:x>=192?8:0)|(y<64?1:y>=192?2:0);
    }
    for(unsigned i=0;i<7;i++)if(p->button[i])v|=pad_bits(r,p->button[i]-1,1)<<(4+i);
    p->value=v;
}
