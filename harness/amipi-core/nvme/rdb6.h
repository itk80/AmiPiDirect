/* SPDX-License-Identifier: MPL-2.0
 * N6: present a larger RDB to APSD only. Keep the N3 MBR, physical
 * RDB, original partitions and last-sector receipt intact for rollback. */
#pragma once
#include "n5.h"
static int valid6(const uint8_t *p,unsigned id){
    if(get3(p)!=id || get3(p+4)!=64)return 0;
    unsigned sum=0;
    for(unsigned i=0;i<256;i+=4)sum+=get3(p+i);
    return !sum;
}
static void fix6(uint8_t *p){
    put3(p+8,0);
    unsigned sum=0;
    for(unsigned i=0;i<256;i+=4)sum+=get3(p+i);
    put3(p+8,0-sum);
}

static int prepare6(const uint8_t *r,const uint8_t *freeblock){
    const uint8_t *a=r+512,*w=r+1024;
    if(!valid6(r,0x5244534b)||get3(r+28)!=1||get3(r+64)!=40960||
       get3(r+132)!=4095||get3(r+144)!=512||get3(r+152)!=165||
       !valid6(a,0x50415254)||get3(a+16)!=2||get3(a+36)!=0x03444830||
       get3(a+164)!=8||get3(a+168)!=8191||
       !valid6(w,0x50415254)||get3(w+16)!=~0u||get3(w+36)!=0x03444831||
       get3(w+140)!=16||get3(w+148)!=32||get3(w+164)!=8192||
       get3(w+168)!=40959||get3(w+192)!=0x444f5307)return 0;
    for(unsigned i=0;i<512;i++)if(freeblock[i])return 0;
    return 1;
}
/* Only advertise geometry. Early boot stalls with an SFS2 PART.
 * Mount Data after DOS startup via DEVS:DOSDrivers/NV0. */
static void present6(unsigned first,unsigned n,uint8_t *p){
    if(first || !n)return;
    put3(p+64,SPAN5/512);
    put3(p+80,SPAN5/512);
    put3(p+96,SPAN5/512);
    put3(p+100,SPAN5/512);
    put3(p+140,SPAN5/512-1);
    fix6(p);
}
