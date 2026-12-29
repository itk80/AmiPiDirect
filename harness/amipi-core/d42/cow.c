/* SPDX-License-Identifier: MPL-2.0
 * Single owner CPU1. No fall-through to the real eMMC writer. */
#include <stdint.h>
#include "emmc.h"
#ifndef LIMIT
#define LIMIT 16384
#endif
struct overlay {
    unsigned used, tag[2*LIMIT], index[2*LIMIT];
    uint8_t bytes[LIMIT][512];
};
_Static_assert((LIMIT&(LIMIT-1))==0 && sizeof(struct overlay)<=0xc00000,"COW bounds");
#ifdef TEST
static struct overlay test;
#define c (&test)
#else
#define c ((struct overlay*)0xffffff905b400000ull)
#endif
extern int __real_direct_emmc_read(unsigned,unsigned,uint8_t *);
extern unsigned loader_open42(unsigned *);
static unsigned sectors;
unsigned __wrap_direct_emmc_open(unsigned *info){
    c->used=0;
    for(unsigned i=0;i<2*LIMIT;i++)c->index[i]=0;
    return sectors=loader_open42(info);
}
static unsigned slot(unsigned k){
    unsigned i=(k*2654435761u)&(2*LIMIT-1);
    while(c->index[i] && c->tag[i]!=k)i=(i+1)&(2*LIMIT-1);
    return i;
}
static void copy(uint8_t *dst,const uint8_t *src){
    for(unsigned j=0;j<512;j++)dst[j]=src[j];
}
int __wrap_direct_emmc_write(unsigned first,unsigned n,uint8_t *p){
    if(!in_drive(sectors,first,n))return 0;
    unsigned extra=0;
    for(unsigned j=0;j<n;j++)extra+=!c->index[slot(first+j)];
    if(extra>LIMIT-c->used)return 0;
    for(unsigned j=0;j<n;j++){
        unsigned i=slot(first+j);
        if(!c->index[i]){c->tag[i]=first+j;c->index[i]=++c->used;}
        copy(c->bytes[c->index[i]-1],p+512*j);
    }
    return 1;
}
int __wrap_direct_emmc_read(unsigned first,unsigned n,uint8_t *p){
    /* Loader reads during open, before any guest write. */
    if(!__real_direct_emmc_read(first,n,p))return 0;
    for(unsigned j=0;j<n;j++){
        unsigned idx=c->index[slot(first+j)];
        if(idx)copy(p+512*j,c->bytes[idx-1]);
    }
    return 1;
}
#ifdef TEST
#include <assert.h>
#include <string.h>
static unsigned mock=256;
unsigned loader_open42(unsigned *info){(void)info;return mock;}
int __real_direct_emmc_read(unsigned a,unsigned n,uint8_t *p){
    if(!in_drive(mock,a,n))return 0;
    memset(p,42,n*512);return 1;
}
int main(void){
    uint8_t b[4096]={7};
    __wrap_direct_emmc_open(0);
    assert(!__wrap_direct_emmc_write(255,2,b));
    assert(!__wrap_direct_emmc_write(~0u,1,b));
    for(unsigned i=0;i<LIMIT;i++)assert(__wrap_direct_emmc_write(i*2*LIMIT,1,b));
    b[0]=9;
    assert(!__wrap_direct_emmc_write(0,2,b));
    assert(__wrap_direct_emmc_read(0,2,b)&&b[0]==7&&b[512]==42);
    b[0]=8;assert(__wrap_direct_emmc_write(0,1,b));
    assert(__wrap_direct_emmc_read(0,1,b)&&b[0]==8);
    __wrap_direct_emmc_open(0);assert(__wrap_direct_emmc_read(0,1,b)&&b[0]==42);
    mock=1u<<30;
    assert(__wrap_direct_emmc_open(0)==mock);
    b[0]=23;assert(__wrap_direct_emmc_write(mock-1,1,b));
    assert(!__wrap_direct_emmc_write(mock-1,2,b));
    assert(__wrap_direct_emmc_read(0,1,b)&&b[0]==42);
    assert(__wrap_direct_emmc_read(mock-1,1,b)&&b[0]==23);
    assert(!__wrap_direct_emmc_read(mock,1,b));
}
#endif
