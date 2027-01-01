/* SPDX-License-Identifier: MPL-2.0
 * Replay the Pi 5 register layout captured in AmiPi603 hw13.log through
 * Direct's real address, capability, ring and transfer callbacks. */
#include <assert.h>
#include <string.h>
#include "../../usb-host/model.h"
#include <sys/mman.h>
#include <stdbool.h>
#include "wire.h"
#include "../d15/input.h"
static struct Model m[2];
static struct UsbPlatform io[2];
static const unsigned caps[]={0x01100020,0x03000440,0x140000f1,0,0x0240fe6d,0x500,0x460};
static unsigned reg(unsigned r){
    if(r>=0x500)return r-0x500+0x800;
    if(r>=0x460)return r-0x460+0x600;
    return r+0x20;
}
static unsigned getreg(unsigned off){
    unsigned i=(off>>20)-2,r=off&0xfffff;
    assert(i<2);
    if(r<sizeof caps)return caps[r/4];
    if(r==0x440)return 0x2a0;
    return io[i].read(&m[i],reg(r));
}
static void putreg(unsigned off,unsigned val){
    unsigned i=(off>>20)-2,r=off&0xfffff;
    assert(i<2);
    if(r!=0x440)io[i].write(&m[i],reg(r),val);
}
static uint64_t ticks,freq=1000000;
static uint64_t now_ticks(void){return ticks+=5;}
static void pause_us(unsigned us){ticks+=us;}
static unsigned lines;
static void logline(const char *s){
    puts(s);
    if(!strncmp(s,"USB",3)){
        assert(!strcmp(s+4," RC00 P7 C3 HID2 DISK1 E00"));
        lines++;
    }
}
static void value_log(const char *label,unsigned value,unsigned digits){}
static struct Pad pad;
static bool simulated;
static struct {bool active;} ps;
bool use_rp1_usb(void){return true;}
static unsigned icr,serial,cra,writes,reads;
static uint64_t rise;
static int rp_cycle(void *link,unsigned addr,unsigned width,bool write,unsigned *data){
    assert(link==&ps && ps.active && width==1);
    if(write){
        assert(addr==0xbfee01);
        if(*data&64)rise=ticks;
        else assert(ticks-rise>=90);
        cra=*data;writes++;
    }else if(addr==0xbfed01){*data=icr;icr=0;reads++;}
    else if(addr==0xbfec01)*data=serial;
    else {assert(addr==0xbfee01);*data=cra;}
    return 0;
}
#include "../d15/cia-key.inc"
#include "../d15/hid.inc"
int main(void){
    struct Wire31 *wire=mmap((void*)USB31_PA,sizeof(*wire),PROT_READ|PROT_WRITE,
                             MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(wire==(void*)USB31_PA);
    uint8_t *saved[2];
    for(unsigned i=0;i<2;i++){
        struct UsbHost *h=&rp_hosts[i];
        modelInit(&m[i],h);io[i]=modelPlatform(&m[i]);
        /* Model uses coherent DMA into the actual uncached buffer.
         * Its slot allocator is limited to the configured eight slots. */
        saved[i]=m[i].memory;m[i].memory=(void*)h;
        m[i].registers[4]=caps[4];
        m[i].dev[0].hid=3;m[i].dev[0].speed=1;
        modelConnect(&m[i],0,1);modelConnect(&m[i],1,1);
    }
    p2_probe();
    assert(lines==2 && __builtin_bswap32(wire->n)==2 && ticks>=5300000);
    assert(!reads && !writes);
    ps.active=true;
    unsigned acked=0;
    icr=8;serial=0x3f;cra=1;
    assert(p2_wait(5000000,&acked));
    assert(acked==1 && !pad.in && writes==2 && cra==1 && reads>4900);
    icr=255;assert(!cia_key(NULL) && writes==2);
    icr=8;cra=255;assert(!cia_key(NULL) && writes==2);
    icr=8;cra=1;assert(cia_key(NULL) && writes==4 && pad.in==1 && pad.fifo[0]==0x60);
    pad=(struct Pad){0};
    puts("PASS CIA Shift, handshake during USB pause, no replay, floating bus, offline");
    uint8_t key[8]={0,0,4},move[4]={1,8,4};
    modelHidReport(&m[0],0,0,key,8,0);
    modelHidReport(&m[1],0,1,move,4,0);
    poll_hid();
    assert(pad.in==1 && amiga_input.x==4 && amiga_input.buttons==1);
    for(unsigned i=0;i<2;i++){
        struct UsbHost *h=&rp_hosts[i];
        assert(h->commands>=129 && h->ports==3 && h->context_bytes==64);
        char line[36];
        rp_usb_line(line,i,USB_UNSUPPORTED,h);
        assert(!strcmp(line+4," RC08 P0 C0 HID0 DISK0 E00"));
        assert(!usbHostStop(h));
        m[i].memory=saved[i];modelDestroy(&m[i]);
    }
    puts("PASS Pi 5 hw13 capabilities, both real RP1 MMIO and DMA adapters, keyboard, mouse, storage");
}
