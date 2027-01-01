/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "../d41/bitmap.h"
#include "art.h"
#ifndef BOOT_VERSION
#define BOOT_VERSION "dev"
#endif
/* Overlay the build version in the three planes. No second framebuffer. */
static inline unsigned aga_word(unsigned n){
    static const char v[]="IMG " BOOT_VERSION;
    unsigned plane=n/16000,y=n%16000/40,x=n%40*16;
    unsigned data=bits40[n],left=576-(sizeof v-1)*9;
    _Static_assert(sizeof v<=58,"image version too long");
    if(y<337 || y>=353 || x+16<=left || x>=576)return data;
    for(unsigned j=0;j<16;j++){
        unsigned dx=x+j-left;
        if(dx>=(sizeof v-1)*9 || dx%9==8)continue;
        unsigned c=v[dx/9];
        if(c<32 || c>126)continue;
        unsigned pos=(c-32)*240+(y-337)*16+dx%9;
        if(y<352 && ((boot_alpha[pos]>>4)+(boot_alpha[pos]&15))>=10)
            data|=((1u>>plane)&1)<<(15-j);
    }
    return data;
}
