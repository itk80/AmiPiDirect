/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "ppc_screen.h"
/* With splash disabled the firmware can have a dummy 1 KiB surface.
 * Set both sizes before allocating. Never draw using unvalidated dimensions. */
static const uint32_t fb2711[] = {
    26*4,0,
    0x48003,8,8,1920,1080,
    0x48004,8,8,1920,1080,
    0x48005,4,4,16,
    0x40001,8,4,4096,0,
    0x40008,4,0,0,0
};
static inline uint32_t layout2711(struct Pi5Screen *s,const uint32_t *r){
    if(r[0]!=sizeof(fb2711)||r[1]!=0x80000000u||r[25])return 0;
    for(unsigned i=2;i<25;i+=3+fb2711[i+1]/4){
        if(r[i]!=fb2711[i]||r[i+1]!=fb2711[i+1]||
           r[i+2]!=(0x80000000u|r[i+1]))return 0;
    }
    if(r[5]!=r[10]||r[6]!=r[11]||(r[19]&0x3fffffffu)<0x3c000000)return 0;
    /* Reuse the common bounds, pitch and alias checks. */
    uint32_t surface[]={
        sizeof(pi5_fb_request),r[1],0x40001,8,r[18],r[19],r[20],
        0x40003,8,r[4],r[5],r[6],0x40005,4,r[14],r[15],
        0x40008,4,r[23],r[24],0
    };
    return pi5_fb_layout(s,surface);
}
