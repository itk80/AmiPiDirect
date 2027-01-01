/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "ppc_screen.h"
#ifndef MAILBOX_PA
#define MAILBOX_PA 0x107c013880ull
#endif
#ifdef CORE_2711
#include "c2/video.h"
#define FB_PACKET fb2711
#define FB_PARSE layout2711
#else
#define FB_PACKET pi5_fb_request
#define FB_PARSE pi5_fb_layout
#endif
#define FB_WORDS (sizeof(FB_PACKET)/sizeof(uint32_t))
static volatile uint32_t msg[FB_WORDS] __attribute__((aligned(64)));
static uint64_t counter(void){
    uint64_t v;
    asm volatile("mrs %0,cntpct_el0":"=r"(v));
    return v;
}
static uint32_t request(struct Pi5Screen *s){
    volatile uint32_t *mb=(void*)MAILBOX_PA;
    uint64_t freq;
    asm volatile("mrs %0,cntfrq_el0":"=r"(freq));
    for(unsigned i=0;i<FB_WORDS;i++)msg[i]=FB_PACKET[i];
    uint32_t token=(uint32_t)(uintptr_t)msg|0xc0000008u;
    asm volatile("dsb sy":::"memory");
    uint64_t start=counter();
    while(mb[14]>>31)if(counter()-start>freq/10)return 0;
    mb[8]=token;
    while(counter()-start<freq/3){
        if((mb[6]&0x40000000)||mb[0]!=token)continue;
        asm volatile("dsb sy":::"memory");
        uint32_t r[FB_WORDS];
        for(unsigned i=0;i<FB_WORDS;i++)r[i]=msg[i];
        return FB_PARSE(s,r);
    }
    return 0;
}
