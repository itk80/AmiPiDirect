/* SPDX-License-Identifier: MPL-2.0
 * Fail closed on missing RAM, unsupported FDT geometry or reserved ranges.
 * Only for the BCM2712 boot profile (root cells 2 + 2). */
#pragma once
#include <stdint.h>
#if defined(D22) || defined(CM4_MESA)
#define LOW_START 0x00400000
#define HIGH_LIMIT 0x7f800000
#elif defined(CM4_RUN)
#define LOW_START 0x00400000
#define HIGH_LIMIT 0x7c200000
#else
#define LOW_START 0x04000000
#define HIGH_LIMIT 0x7c200000
#endif
static uint32_t cell(const uint8_t *p){
    return ((uint32_t)p[0]<<24)|(p[1]<<16)|(p[2]<<8)|p[3];
}
static uint64_t pair64(const uint8_t *p){
    return ((uint64_t)cell(p)<<32)|cell(p+4);
}
static int label(const uint8_t *p,const uint8_t *end,const char *s,int node){
    while(*s && p<end && *p==*s){++p;++s;}
    return !*s && p<end && (!*p || (node && *p=='@'));
}
static int overlap(const uint8_t *p,uint64_t limit){
    uint64_t a=pair64(p),n=pair64(p+8);
#ifdef D20
    (void)limit;
    if(n>UINT64_MAX-a)return 1;
    return n && ((a<0x3c000000 && a+n>LOW_START) ||
                 (a<HIGH_LIMIT && a+n>0x40000000));
#else
    return n && a<limit && (a>=0x44000000 || n>0x44000000-a);
#endif
}
static inline int board_memory(const uint8_t *b,unsigned available,unsigned pages){
    if(available<40 || cell(b)!=0xd00dfeed || pages>0x16400)return 0;
    uint64_t limit=0x69400000ull+pages*4096ull;
    unsigned len=cell(b+4),st=cell(b+8),str=cell(b+12),res=cell(b+16);
    unsigned names=cell(b+32),size=cell(b+36);
    if(len<40 || len>available || st>len || str>len || names>len-str || size>len-st)return 0;
    for(;;res+=16){
        if(res>len-16 || overlap(b+res,limit))return 0;
        if(!pair64(b+res) && !pair64(b+res+8))break;
    }
    const uint8_t *end=b+st+size;
    int depth=0,mem=0,reserved=0,ac=0,sc=0,ram=0,model=0;
    for(unsigned i=st;i+4<=st+size;){
        unsigned op=cell(b+i);i+=4;
        if(op==1){
            if(++depth==2){
                mem=label(b+i,end,"memory",1);
                reserved=label(b+i,end,"reserved-memory",0);
            }
            while(i<st+size && b[i])++i;
            i=(i+4)&~3u;
        }else if(op==2){
            if(--depth<0)return 0;
        }else if(op==3){
            if(i+8>st+size)return 0;
            unsigned n=cell(b+i),key=cell(b+i+4);i+=8;
            if(n>st+size-i || key>=names)return 0;
            const uint8_t *p=b+i,*k=b+str+key,*last=b+str+names;
            if(depth==1 && n==4){
                if(label(k,last,"#address-cells",0))ac=cell(p);
                if(label(k,last,"#size-cells",0))sc=cell(p);
            }
            if(depth==1 && label(k,last,"compatible",0))
                for(unsigned j=0;j<n;j++)if(!j||!p[j-1])
                    model|=label(p+j,p+n,"brcm,bcm2712",0);
            if(depth==2 && reserved && (label(k,last,"#address-cells",0)||
               label(k,last,"#size-cells",0)) && (n!=4||cell(p)!=2))return 0;
            if(((depth==2 && mem)||(depth==3 && reserved)) && label(k,last,"reg",0)){
                if(n%16)return 0;
                for(unsigned j=0;j<n;j+=16){
                    if(depth==3 && overlap(p+j,limit))return 0;
                    uint64_t a=pair64(p+j);
#ifdef D20
                    if(depth==2 && a<=LOW_START && pair64(p+j+8)>=0x3c000000-a)ram|=1;
                    if(depth==2 && a<=0x40000000 && pair64(p+j+8)>=HIGH_LIMIT-a)ram|=2;
#else
                    if(depth==2 && a<=0x44000000 && pair64(p+j+8)>=limit-a)ram=1;
#endif
                }
            }
            i+=(n+3)&~3u;
        }else if(op==9)return !depth && ac==2 && sc==2 && ram && model
#ifdef D20
            && ram==3
#endif
            ;
        else if(op!=4)return 0;
    }
    return 0;
}
