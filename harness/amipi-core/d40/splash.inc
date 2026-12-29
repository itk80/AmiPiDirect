/* SPDX-License-Identifier: MPL-2.0 */
#include "video.h"
#ifdef D41
#include "../d41/bitmap.h"
#else
#include "bitmap.h"
#endif
static struct {unsigned pos,verified,live,err,fields;uint64_t deadline;} splash40;
static bool display40(unsigned a,unsigned v){
    return video40(a,v)&&!rp_cycle(&ps,a,2,true,&v);
}
static void paint40(uint64_t t){
    unsigned v;
    if(splash40.live||splash40.err)return;
    for(unsigned j=0;j<4;j++){
        unsigned i=splash40.pos;
        if(i<96080){
            unsigned n=i%48040;
            unsigned a=n<40?LIST40+2*n:PIX40+2*(n-40);
            unsigned value=n<40?list40(n):bits40[n-40];
            if(i<48040){
                if(!display40(a,value))goto failed;
            }else{
                if(!rd35(a,&v)||v!=value)goto failed;
                splash40.verified+=2;
            }
        }else if(i<96100){
            unsigned n=i-96080;
            if(n<2){
                if(!display40(n?0xdff104:0xdff100,n?0x24:0x201))goto failed;
            }else if((n-2)%9==0){
                if(!display40(0xdff106,n==2?0xc00:0xe00))goto failed;
            }else{
                unsigned k=(n-3)%9;
                if(!display40(0xdff180+2*k,colors40[k]))goto failed;
            }
        }else if(i==96100){
            static const unsigned short regs[][2]={
                {0x106,0xc00},{0x1fc,0},{0x8e,0x2c81},{0x90,0xf4c1},
                {0x92,0x3c},{0x94,0xd4},{0x102,0},{0x108,80},{0x10a,80},
                {0x9a,16},{0x9c,16},{0x80,30},{0x82,0x8000},{0x88,0},
                {0x100,0xb205},{0x96,0x8380}};
            for(unsigned k=0;k<sizeof regs/sizeof regs[0];k++)
                if(!display40(0xdff000+regs[k][0],regs[k][1]))goto failed;
            a35.master=0x200;
            splash40.deadline=t+freq/4;
        }else{
            if(!rd35(0xdff01e,&v))goto failed;
            if(t>splash40.deadline)goto failed;
            if(!(v&16))return;
            if(!rd35(0xdff006,&v))goto failed;
            unsigned line=v>>8;
            if(line>=190 && line<=210)splash40.fields|=1;
            if(line>=232 && line<=252)splash40.fields|=2;
            if(!display40(0xdff09c,16)||!rd35(0xdff002,&v)||(v&0x380)!=0x380)goto failed;
            if(splash40.fields==3)splash40.live=1;
            return;
        }
        splash40.pos++;
    }
    return;
failed:
    splash40.err=splash40.pos+1;
    if(ps.active)(void)display40(0xdff096,0x180);
}
