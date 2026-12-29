/* SPDX-License-Identifier: MPL-2.0 */
#define D41 1
#define D40 1
#include <stdbool.h>
#include "../d40/video.h"
#define main baseline39
#include "../d39/test.c"
#undef main
#include "../d40/sync.inc"
static void step(unsigned n){
    static unsigned t=4000000;
    while(n--){
        if(splash40.pos==96101){cmd=splash40.fields?232:190;irq=16;}
        service40(++t);
    }
}
int main(void){
    a35.state=2;
    for(unsigned i=0;i<SIZE41;i++)chip39[i]=(i*103u+(i>>10))&255;
    service40(0);service40(1);service40(3999999);assert(!full41.checked);
    step(262144);
    assert(full41.checked==SIZE41 && mirror40.pushed==SIZE41 && mirror40.passes==1);
    for(unsigned i=0;i<SIZE41;i+=2)
        assert(ram[i/2]==(unsigned)(chip39[i]*256+chip39[i+1]));
    step(30000);
    assert(splash40.live && !splash40.err && !mirror40.errors);
    chip39[0]^=1;chip39[SIZE41-1]^=1;
    step(3000);
    assert(ram[0]==guest41(0)&&ram[SIZE41/2-1]==guest41(SIZE41-2));
    assert(mirror40.pushed==SIZE41+4);
    a35.state=3;ram[CHIP35/2]=999;chip39[CHIP35]^=1;step(3000);
    assert(ram[CHIP35/2]==999);
    a35.state=2;step(1500);
    assert(ram[CHIP35/2]==guest41(CHIP35));
    chip39[LIST40]^=1;step(18000);
    assert(full41.retired&&!splash40.live&&!(dma&0x180)&&!full41.video);
    assert(ram[LIST40/2]==guest41(LIST40)&&ram[PIX40/2]==guest41(PIX40));
    assert(!store41(1,1,false)&&!store41(SIZE41,0,false));
    assert(port(0xdc,0,0)==ID41);
    model39.guest=__builtin_bswap32(4096);
    model39.state=1;model39.op=CHECK41;step(520);
    assert(model39.state==2 && model39.rc==0 && full41.verified==4096);
    ram[2048]^=1;model39.state=1;step(1);
    assert(model39.state==2&&model39.rc==IO39);
    puts("PASS D41 2097152 bytes, edges, audio loan, Copper retirement, compare, mismatch");
    return 0;
}
