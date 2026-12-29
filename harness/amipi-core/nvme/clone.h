/* SPDX-License-Identifier: MPL-2.0
 * N3: cold source, one-shot clone, second full pass. No eMMC write callback.
 * Last NVMe sector is outside the cloned extent. 1 = incomplete, 2 = verified.
 */
#pragma once
#include "port.h"
#define MARK3 1000215215u
struct source3 {
    unsigned total,first,size;
    int (*read)(unsigned,unsigned,uint8_t *);
    int (*io)(unsigned,unsigned,unsigned,uint8_t *);
    void (*log)(const char*,unsigned);
};
static uint8_t src3[65536] __attribute__((aligned(64),unused)),dst3[65536] __attribute__((aligned(64)));
static inline int same3(const uint8_t *a,const uint8_t *b,unsigned bytes){
    for(unsigned i=0;i<bytes;i++)if(a[i]!=b[i])return 0;
    return 1;
}
static unsigned hash3(unsigned h,const uint8_t *a,unsigned n){
    for(unsigned i=0;i<n;i++)h=(h^a[i])*16777619u;
    return h;
}
static int geometry3(const struct source3 *s){
    return s->total>16 && s->total<MARK3 && s->first && s->first<s->total &&
        s->size && s->size<=s->total-s->first;
}
static inline int eligible3(const struct source3 *s){
    if(!geometry3(s)||!s->io(READ3,MARK3,1,dst3))return 0;
    return get3(dst3)==0x41504e33 && get3(dst3+4)==2 && get3(dst3+8)==s->total &&
        get3(dst3+12)==s->first && get3(dst3+16)==s->size &&
        get3(dst3+508)==hash3(2166136261u,dst3,508);
}
#ifdef N3_CLONE
static int seal3(const struct source3 *s,unsigned state,unsigned hash){
    for(unsigned i=0;i<512;i++)src3[i]=0;
    put3(src3,0x41504e33);put3(src3+4,state);put3(src3+8,s->total);
    put3(src3+12,s->first);put3(src3+16,s->size);put3(src3+20,hash);
    put3(src3+508,hash3(2166136261u,src3,508));
    return s->io(WRITE3,MARK3,1,src3)&&s->io(FLUSH3,0,0,0)&&
        s->io(READ3,MARK3,1,dst3)&&same3(src3,dst3,512);
}
static int migrate3(const struct source3 *s,int resume){
    if(resume){
        if(!geometry3(s)||!s->io(READ3,MARK3,1,dst3)||
            get3(dst3)!=0x41504e33 || get3(dst3+4)!=1 ||
            get3(dst3+8)!=s->total || get3(dst3+12)!=s->first ||
            get3(dst3+16)!=s->size || get3(dst3+508)!=hash3(2166136261u,dst3,508))return 0;
        s->log("N3 resume compare",s->total);
    }else{
    if(!geometry3(s))return 0;
    unsigned locations[]={MARK3,0,s->first};
    for(unsigned k=0;k<3;k++){
        unsigned n=k?16:1;
        if(!s->io(READ3,locations[k],n,dst3))return 0;
        for(unsigned j=0;j<n*512;j++)if(dst3[j])return 0;
    }
    if(!seal3(s,1,0))return 0;
    }
    unsigned sum=2166136261u;
    for(unsigned pass=0;pass<2;pass++){
        unsigned h=2166136261u;
        for(unsigned i=0;i<s->total;){
            unsigned n=s->total-i>128?128:s->total-i;
            if(i==0x4000 || !(i&0x7ffff))s->log(pass?"N3 verify LBA":"N3 copy LBA",i);
            if(!s->read(i,n,src3)){s->log("N3 source error",i);return 0;}
            h=hash3(h,src3,n*512);
            if(!pass){
                int identical=0;
                if(resume){
                    if(!s->io(READ3,i,n,dst3))return 0;
                    identical=same3(src3,dst3,n*512);
                }
                if(!identical && !s->io(WRITE3,i,n,src3)){s->log("N3 write error",i);return 0;}
            }else if(!s->io(READ3,i,n,dst3)||!same3(src3,dst3,n*512)){
                s->log("N3 compare error",i);return 0;
            }
            i+=n;
        }
        if(!pass){sum=h;if(!s->io(FLUSH3,0,0,0))return 0;}
        else if(h!=sum)return 0;
    }
    s->log("N3 FNV1a",sum);
    return seal3(s,2,sum);
}
static inline int clone3(const struct source3 *s){return migrate3(s,0);}
#endif
