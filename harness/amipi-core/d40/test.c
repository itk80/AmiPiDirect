/* SPDX-License-Identifier: MPL-2.0 */
#define D40 1
#include <stdbool.h>
#include "video.h"
#define main baseline39
#include "../d39/test.c"
#undef main
#include "sync.inc"
static void bindcmd(unsigned cmd40,unsigned rc){
    port(0xc8,1,4096);port(0xcc,1,4096);port(0xd0,1,0);
    assert(!port(0xc4,1,cmd40));
    model39.guest=__builtin_bswap32(model39.guest);
    service40(1);
    assert(model39.state==2 && port(0xc4,1,COLLECT39)==rc);
}
int main(void){
    assert(port(0xd8,0,0)==ID40);
    a35.state=2;
    service40(0);
    chip39[BASE39]=42;irq=16;
    for(unsigned t=0;t<24100;t++){if(t==24050||t==24060){cmd=t==24050?190:232;irq=16;}service40(t);}
    assert(splash40.live && !splash40.err && splash40.verified==96080);
    assert(!video40(LIST40,0xdead)&&!video40(CHIP35,0)&&!video40(END40,0));
    chip39[BASE39]=42;chip39[LIMIT39-1]=7;
    for(unsigned t=0;t<50000;t++)service40(t);
    assert(mirror40.pushed==LIMIT39-BASE39 && ram[BASE39/2]==0x2a00 && ram[LIMIT39/2-1]==7);
    chip39[LIMIT39-1]=12;
    for(unsigned t=0;t<1000;t++)service40(t);
    assert(mirror40.pushed==LIMIT39-BASE39+2&&ram[LIMIT39/2-1]==12);
    bindcmd(BIND40,0);bindcmd(BIND40,BUSY39);
    chip39[4096]=0x55;
    for(unsigned t=0;t<4000;t++)service40(t);
    assert(ram[BASE39/2]==0x5500 && mirror40.exported==4096);
    ram[BASE39/2]=0x1234;chip39[4098]=0xaa;
    for(unsigned t=4000;t<8000;t++)service40(t);
    assert(chip39[4096]==0x12&&chip39[4097]==0x34&&ram[BASE39/2+1]==0xaa00);
    bindcmd(RELEASE40,0);
    for(unsigned t=0;t<1000;t++)service40(t);
    assert(!mirror40.bound&&ram[BASE39/2]==0x2a00);
    bindcmd(BIND40,0);service40(5000002);
    assert(!mirror40.bound && mirror40.expired==1);
    puts("PASS D40 identity, dirty words, duplex, release, lease expiry");
    return 0;
}
