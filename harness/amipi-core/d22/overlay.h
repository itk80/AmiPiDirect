/* SPDX-License-Identifier: MPL-2.0
 * CPU2 reads the little-endian Mesa surface, clipped to the current mode.
 * Pitch of the private surface is fixed, independent of the Workbench pitch. */
#pragma once
#include <stdint.h>
static inline int gl_scan(volatile uint8_t *base,const unsigned *info,unsigned mode,
                          unsigned pos,unsigned size,const volatile uint32_t *source){
    unsigned cols=mode>>16,rows=mode&65535,x=pos>>16,y=pos&65535;
    unsigned w=size>>16,h=size&65535,b=info[4];
    if(!base || !w || !h || cols>1920 || rows>1080 || info[1]>4096 || info[2]>2160 ||
       cols>info[1] || rows>info[2] || w>cols || h>rows || x>cols-w || y>rows-h ||
       (b!=2 && b!=4) || info[3]<info[1]*b || info[3]>32768 || info[3]%b)return 0;
    for(unsigned i=y;i<y+h;i++){
#ifdef PUMP30
        PUMP30(i);
#endif
        volatile uint8_t *d=base+((info[2]-rows)/2+i)*info[3]+((info[1]-cols)/2+x)*b;
        for(unsigned j=0;j<w;j++){
            uint32_t c=source[i*1920+x+j];
            if(b==4)((volatile uint32_t*)d)[j]=c;
            else ((volatile uint16_t*)d)[j]=((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);
        }
    }
    return 1;
}
static inline int gl_full(volatile uint8_t *base,const unsigned *info,unsigned size,
                          const volatile uint32_t *source){
    unsigned w=size>>16,h=size&65535,b=info[4],width=info[1],height=info[2];
    if(!base || !w || !h || w>1920 || h>1080 || !width || !height || width>4096 ||
       height>2160 || (b!=2 && b!=4) || info[3]<width*b || info[3]>32768 || info[3]%b)return 0;
    unsigned rows=width*h<=height*w?width*h/w:height,cols=rows*w/h;
    if(!cols || !rows)return 0;
    unsigned dx=(width-cols)/2,dy=(height-rows)/2;
    uint32_t step=(w<<16)/cols;
    for(unsigned y=0;y<height;y++){
#ifdef PUMP30
        PUMP30(y);
#endif
        volatile uint8_t *d=base+y*info[3];
        const volatile uint32_t *row=y-dy<rows?source+1920*((y-dy)*h/rows):0;
        for(unsigned x=0;x<width;x++){
            unsigned c=row && x-dx<cols?row[((x-dx)*step)>>16]:0;
            if(b==4)((volatile uint32_t*)d)[x]=c;
            else ((volatile uint16_t*)d)[x]=((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31);
        }
    }
    return 1;
}
