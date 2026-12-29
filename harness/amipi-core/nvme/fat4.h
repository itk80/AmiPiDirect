/* SPDX-License-Identifier: MPL-2.0
 * Read just AMIPIBT.CFG in FAT16/32 root. No FAT writes. */
#pragma once
#include <stdint.h>
enum { EMMC4, AUTO4, NVME4 };
static unsigned word4(const uint8_t *p){return p[0]+256u*p[1];}
static unsigned long4(const uint8_t *p){return word4(p)|(word4(p+2)<<16);}
static int choice4(const uint8_t *p,unsigned n){
    while(n && (p[n-1]=='\n'||p[n-1]=='\r'))n--;
    if(n!=4)return EMMC4;
    if(p[0]=='a' && p[1]=='u' && p[2]=='t' && p[3]=='o')return AUTO4;
    if(p[0]=='n' && p[1]=='v' && p[2]=='m' && p[3]=='e')return NVME4;
    return EMMC4;
}
static int boot4(unsigned total,int (*read)(unsigned,unsigned,uint8_t*)){
    uint8_t b[512];
    if(!total || !read(0,1,b) || word4(b+510)!=0xaa55)return EMMC4;
    unsigned base=0,len=0;
    for(unsigned i=446;i<510;i+=16){
        unsigned type=b[i+4];
        if(type==4||type==6||type==11||type==12||type==14){
            base=long4(b+i+8);len=long4(b+i+12);break;
        }
    }
    if(!len)return AUTO4;
    if(!base || base>=total || len>total-base || !read(base,1,b))return EMMC4;
    if(word4(b+510)!=0xaa55 || word4(b+11)!=512)return EMMC4;
    unsigned spc=b[13],reserved=word4(b+14),nf=b[16],root=(word4(b+17)+15)/16;
    unsigned fat=word4(b+22),big=!fat;
    if(big)fat=long4(b+36);
    unsigned limit=word4(b+19);
    if(!limit)limit=long4(b+32);
    if(!limit || limit>len || !reserved || !spc || (spc&(spc-1)) || spc>128 ||
       !nf || nf>2 || !fat || (uint64_t)reserved+nf*(uint64_t)fat+root>=limit ||
       (big && root) || (!big && !root))return EMMC4;
    unsigned first=reserved+nf*fat, data=first+root, clusters=(limit-data)/spc;
    unsigned cluster=big?long4(b+44):0;
    for(unsigned hop=0;hop<32;hop++){
        if(big && (cluster<2 || cluster-2>=clusters))return EMMC4;
        unsigned lba=big?data+(cluster-2)*spc:first;
        for(unsigned j=0;j<(big?spc:root);j++){
            if(!read(base+lba+j,1,b))return EMMC4;
            for(unsigned k=0;k<512;k+=32){
                uint8_t *p=b+k;
                if(!p[0])return AUTO4;
                if(p[11]&24)continue;
                unsigned i=0;
                while(i<11 && p[i]=="AMIPIBT CFG"[i])i++;
                if(i!=11)continue;
                unsigned c=word4(p+26),size=long4(p+28);
                if(big)c|=word4(p+20)<<16;
                if(c<2||c-2>=clusters||size>6||!read(base+data+(c-2)*spc,1,b))return EMMC4;
                return choice4(b,size);
            }
        }
        if(!big)return AUTO4;
        if(cluster/128>=fat || !read(base+reserved+cluster/128,1,b))return EMMC4;
        cluster=long4(b+4*(cluster%128))&0x0fffffff;
        if(cluster>=0x0ffffff8)return AUTO4;
    }
    return EMMC4;
}
