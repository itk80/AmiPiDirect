/* SPDX-License-Identifier: MPL-2.0
 * Two independent RP1 controllers, identical root port numbers. */
#include <assert.h>
#include <sys/mman.h>
#include "../../usb-host/model.h"
#include "wire.h"
#include "usb_input.h"
struct AmigaInput amiga_input;
extern void start31(struct UsbHost *),second31(struct UsbHost *),step31(uint64_t);
static struct Model m[2];
static unsigned addr;
static unsigned getreg(unsigned off){addr=off;return 0;}
static void putreg(unsigned off,unsigned val){addr=off;}
static uint64_t otg_us(void *ctx){return 0;}
static void otg_barrier(void *ctx,void *ptr,size_t n){}
#include "../d15/rp1_usb.h"
#define BE __builtin_bswap32
static struct Wire31 *wire;
static void check_read(unsigned i,unsigned unit){
    unsigned before=m[i].dev[1].reads;
    wire->unit=BE(unit);
    wire->count=BE(1);
    wire->change=wire->media[unit].change;
    wire->state=1;
    step31(2);
    assert(wire->state==2 && !wire->rc && wire->actual==BE(1));
    assert(m[i].dev[1].reads==before+1 && !m[i].dev[1].writes);
    wire->state=0;
}
int main(int argc,char **argv){
    unsigned first=argc>1;
    wire=mmap((void*)USB31_PA,sizeof(*wire),PROT_READ|PROT_WRITE,
              MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(wire==(void*)USB31_PA);
    for(unsigned i=0;i<2;i++){
        struct UsbHost *h=&rp_hosts[i];
        unsigned base=(2+i)<<20;
        assert(rp_usb_init(h)==USB_UNSUPPORTED);
        rp_usb_write(h,65532,0);assert(addr==base+65532);
        assert(!rp_offset(h,65536) && !rp_offset(h,3));
        assert(rp_usb_dma(h,h,sizeof *h)==0x1000000000ull+(uintptr_t)h);
        assert(!rp_usb_dma(h,&rp_hosts[1-i],1) && !rp_usb_dma(h,h,sizeof(*h)+1));
        if(i<first)continue;
        modelInit(&m[i],h);
        struct UsbPlatform io=modelPlatform(&m[i]);
        assert(!usbHostInit(h,&io) && !usbHostCheckRings(h));
        m[i].dev[0].is_hub=1;
        m[i].dev[2].hid=3;m[i].dev[2].speed=1;
        for(unsigned j=0;j<3;j++)modelConnect(&m[i],j,1);
    }
    start31(first?NULL:&rp_hosts[0]);
    second31(&rp_hosts[1]);
    step31(1);
    assert(BE(wire->n)==2-first);
    for(unsigned i=first;i<2;i++){
        check_read(i,i-first);
        uint8_t key[8]={0,0,4},move[4]={1,8,4};
        modelHidReport(&m[i],2,0,key,8,0);
        modelHidReport(&m[i],2,1,move,4,0);
        usbInputPoll(&rp_hosts[i],i);
        usbInputFlow(10000*(i+1));
        assert(amiga_input.head==i-first+1 && amiga_input.buttons==1);
        assert(amiga_input.x==4*(i-first+1) && amiga_input.y==2*(i-first+1));
    }
    modelConnect(&m[first],1,0);step31(300000);
    assert(!wire->media[0].present);
    if(!first){assert(wire->media[1].present);check_read(1,1);}
    for(unsigned i=first;i<2;i++){
        assert(!usbHostStop(&rp_hosts[i]));modelDestroy(&m[i]);
    }
    puts(first?"PASS xHCI1 alone":"PASS two xHCI, two hubs, HID, storage routing and unplug");
}
