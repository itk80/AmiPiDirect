/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "ppc_screen.h"
#ifndef MAILBOX_PA
#define MAILBOX_PA 0x107c013880ull
#endif
static volatile uint32_t msg[21] __attribute__((aligned(64)));
static uint64_t counter(void){
    uint64_t v;
    asm volatile("mrs %0,cntpct_el0":"=r"(v));
    return v;
}
static uint32_t request(struct Pi5Screen *s){
    volatile uint32_t *mb=(void*)MAILBOX_PA;
    uint64_t freq;
    asm volatile("mrs %0,cntfrq_el0":"=r"(freq));
    for(unsigned i=0;i<21;i++)msg[i]=pi5_fb_request[i];
    uint32_t token=(uint32_t)(uintptr_t)msg|0xc0000008u;
    asm volatile("dsb sy":::"memory");
    uint64_t start=counter();
    while(mb[14]>>31)if(counter()-start>freq/10)return 0;
    mb[8]=token;
    while(counter()-start<freq/3){
        if((mb[6]&0x40000000)||mb[0]!=token)continue;
        asm volatile("dsb sy":::"memory");
        uint32_t r[21];
        for(unsigned i=0;i<21;i++)r[i]=msg[i];
        return pi5_fb_layout(s,r);
    }
    return 0;
}
