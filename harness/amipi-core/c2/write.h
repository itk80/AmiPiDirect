/* SPDX-License-Identifier: MPL-2.0
 * D54 policy for the 2711 CPU0 mailbox. Only the validated 0x76 slice.
 * A failed transfer or comparison closes writes until cold boot. */
#pragma once
#include "../../direct-os4/jit/emmc.h"
struct media4 { unsigned start,size,enabled,verified; };
static inline int layout4(unsigned start,unsigned size){
    return direct_area(start,size);
}
static inline int store4(struct media4 *d,unsigned first,unsigned n,uint8_t *src,
                         int (*io)(unsigned,unsigned,uint8_t *,int)){
    uint8_t check[DIRECT_MAX*512];
    if(!d->enabled || !layout4(d->start,d->size) || first<4096 ||
       !in_drive(d->size,first,n) || !src)return 0;
    d->enabled=0;
    if(!io(d->start+first,n,src,1) || !io(d->start+first,n,check,0))return 0;
    for(unsigned i=0;i<n*512;i++)if(check[i]!=src[i])return 0;
    d->verified++;d->enabled=1;
    return 1;
}
