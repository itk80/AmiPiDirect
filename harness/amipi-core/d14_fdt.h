/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
static uint32_t be(const uint8_t *p){
    return (uint32_t)p[0]<<24 | p[1]<<16 | p[2]<<8 | p[3];
}
static int eq(const uint8_t *p,unsigned n,const char *s){
    for(unsigned i=0;i<n;i++){
        if(p[i]!=s[i])return 0;
        if(!s[i])return 1;
    }
    return 0;
}
/* Only inspect root properties, before the first child. */
static int compatible(const uint8_t *p,unsigned available,const char *target){
    if(available<40 || be(p)!=0xd00dfeed)return 0;
    unsigned len=be(p+4),start=be(p+8),str=be(p+12),ns=be(p+32),sz=be(p+36);
    if(len<40 || len>available || start>len || str>len || ns>len-str ||
       sz>len-start || sz<8 || be(p+start)!=1 || p[start+4])return 0;
    unsigned end=start+sz;
    for(unsigned i=start+8;i+4<=end;){
        unsigned op=be(p+i);i+=4;
        if(op==4)continue;
        if(op!=3 || i+8>end)return 0;
        unsigned n=be(p+i),key=be(p+i+4);i+=8;
        if(n>end-i || key>=ns)return 0;
        if(eq(p+str+key,ns-key,"compatible"))
            for(unsigned k=0;k<n;k++)
                if((!k || !p[i+k-1]) && eq(p+i+k,n-k,target))return 1;
        i+=(n+3)&~3u;
    }
    return 0;
}
