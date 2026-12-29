#ifdef DIRECT_HID
/* SPDX-License-Identifier: MPL-2.0
 * CM5 OTG mapping as in fork/emu68/src/bcm2712/ppc_usb.c, LE EL1.
 * DWC2 accesses uncached physical RAM, not the PCIe DMA alias. */
#include "usb_dwc2.h"
#define usbHidNext usbDwc2HidNext
#include "usb_input.h"
#undef usbHidNext
struct AmigaInput amiga_input;
static struct UsbHost otg __attribute__((section(".dma"),aligned(65536)));
static int otg_state;
static uint32_t otg_read(void *ctx,uint32_t r){
    (void)ctx;return r<4096?*(volatile uint32_t*)(0x1000480000ull+r):~0u;
}
static void otg_write(void *ctx,uint32_t r,uint32_t v){
    (void)ctx;if(r<4096)*(volatile uint32_t*)(0x1000480000ull+r)=v;
}
static uint64_t otg_dma(void *ctx,const void *ptr,size_t n){
    (void)ctx;
    uintptr_t a=(uintptr_t)ptr;
    return n && n<=sizeof otg && a-(uintptr_t)&otg<=sizeof otg-n?a:0;
}
static void otg_barrier(void *ctx,void *ptr,size_t n){
    (void)ctx;(void)ptr;(void)n;asm volatile("dsb sy":::"memory");
}
static uint64_t otg_us(void *ctx){
    (void)ctx;uint64_t t=now_ticks();
    return t/freq*1000000+t%freq*1000000/freq;
}
static void poll_hid(void){
    if(!otg_state){
        struct UsbPlatform io={0,otg_read,otg_write,otg_dma,otg_barrier,otg_barrier,otg_us,0,4096};
#ifdef D31
        extern void start31(struct UsbHost*);
        start31(&otg);
#endif
        int rc=usbDwc2Init(&otg,&io);
        otg_state=rc?-1:1;
        logline(rc?"DWC FAIL":"DWC OK");
    }
    if(otg_state<0)return;
    usbDwc2Poll(&otg);
#ifdef D31
    extern void step31(uint64_t);
    step31(otg_us(0));
#endif
    usbInputPoll(&otg,0);
    usbInputFlow(otg_us(0));
    while(amiga_input.tail!=amiga_input.head){
        unsigned raw=amiga_input.keys[amiga_input.tail++%64];
        enqueue_raw(&pad,raw);
    }
    static unsigned seen[USB_PORTS];
    for(unsigned i=0;i<USB_PORTS;i++){
        struct UsbDevice *d=&otg.device[i];
        if(d->connected && seen[i]!=d->generation){
            seen[i]=d->generation;
            value_log("USB",((unsigned)d->vendor<<16)|d->product,8);
            value_log("HID",d->hid_count,2);
        }
    }
}
#endif
