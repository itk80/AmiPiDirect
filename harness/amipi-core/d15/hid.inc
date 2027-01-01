#ifdef DIRECT_HID
/* SPDX-License-Identifier: MPL-2.0
 * CM5 OTG mapping as in fork/emu68/src/bcm2712/ppc_usb.c, LE EL1.
 * DWC2 accesses uncached physical RAM, not the PCIe DMA alias. */
#include "usb_dwc2.h"
#ifndef P2_RP1
#define usbHidNext usbDwc2HidNext
#define usbHostPoll usbDwc2Poll
#endif
#include "usb_input.h"
#undef usbHidNext
struct AmigaInput amiga_input;
#ifdef P2_RP1
#define otg rp_hosts[0]
#else
static struct UsbHost otg __attribute__((section(".dma"),aligned(65536)));
#endif
static int otg_state;
static struct UsbHost *active_usb[2];
static uint32_t otg_read(void *ctx,uint32_t r){
    (void)ctx;return r<4096?*(volatile uint32_t*)(0x1000480000ull+r):~0u;
}
static void otg_write(void *ctx,uint32_t r,uint32_t v){
    (void)ctx;if(r<4096)*(volatile uint32_t*)(0x1000480000ull+r)=v;
}
static void otg_barrier(void *ctx,void *ptr,size_t n){
    (void)ctx;(void)ptr;(void)n;asm volatile("dsb sy":::"memory");
}
static uint64_t otg_us(void *ctx){
    (void)ctx;uint64_t t=now_ticks();
    return t/freq*1000000+t%freq*1000000/freq;
}
#ifdef P2_RP1
#include "rp1_usb.h"
extern bool use_rp1_usb(void);
static unsigned rp_rc[2];
#endif
static uint64_t otg_dma(void *ctx,const void *ptr,size_t n){
    (void)ctx;
    uintptr_t a=(uintptr_t)ptr;
    return n && n<=sizeof otg && a-(uintptr_t)&otg<=sizeof otg-n?a:0;
}
static void poll_hid(void){
    if(!otg_state){
        extern void start31(struct UsbHost*);
#ifdef P2_RP1
        if(use_rp1_usb()){
            extern void second31(struct UsbHost*);
            for(unsigned i=0;i<2;i++){
                logline(i?"P2A INIT USB1":"P2A INIT USB0");
                int rc=rp_usb_init(&rp_hosts[i]);
                rp_rc[i]=rc;
                value_log(i?"XHCI1 RC":"XHCI0 RC",rc,2);
                if(!rc)active_usb[i]=&rp_hosts[i];
            }
            start31(active_usb[0]);
            second31(active_usb[1]);
        }else
#endif
        {
            struct UsbPlatform io={0,otg_read,otg_write,otg_dma,otg_barrier,otg_barrier,otg_us,0,4096};
#ifdef D31
            start31(&otg);
#endif
            int rc=usbDwc2Init(&otg,&io);
            if(!rc)active_usb[0]=&otg;
            logline(rc?"DWC FAIL":"DWC OK");
        }
        otg_state=(active_usb[0] || active_usb[1])?1:-1;
    }
    if(otg_state<0)return;
    for(unsigned i=0;i<2;i++)if(active_usb[i])usbHostPoll(active_usb[i]);
#ifdef D31
    extern void step31(uint64_t);
    step31(otg_us(0));
#endif
    for(unsigned i=0;i<2;i++)if(active_usb[i])usbInputPoll(active_usb[i],i);
    usbInputFlow(otg_us(0));
    while(amiga_input.tail!=amiga_input.head){
        unsigned raw=amiga_input.keys[amiga_input.tail++%64];
        enqueue_raw(&pad,raw);
    }
    static unsigned seen[2][USB_PORTS];
    for(unsigned h=0;h<2;h++)if(active_usb[h])
    for(unsigned i=0;i<USB_PORTS;i++){
        struct UsbDevice *d=&active_usb[h]->device[i];
        if(d->connected && seen[h][i]!=d->generation){
            seen[h][i]=d->generation;
            value_log(h?"USB1":"USB",((unsigned)d->vendor<<16)|d->product,8);
            value_log("HID",d->hid_count,2);
        }
    }
}

#ifdef P2_RP1
/* After clearing the shared wire, before the PPC can access it. Give
 * both hosts time for power-good and debounce before OS4 scans units. */
/* Drain pre-boot keystrokes without replaying them into the desktop.
 * A long pause without a CIA handshake can stall the physical keyboard. */
static bool p2_wait(unsigned us,unsigned *acked){
    uint64_t start=now_ticks(),duration=freq*us/1000000;
    bool ok=ps.active;
    while(now_ticks()-start<duration){
        if(ok && !cia_key(acked))ok=false;
        pause_us(1000);
    }
    return ok;
}
void p2_probe(void){
    if(simulated || !use_rp1_usb())return;
    poll_hid();
    unsigned acked=0;
    bool cia=p2_wait(300000,&acked);
    poll_hid();
    logline(ps.active?"P2A RP1 USB   BUS OK":"P2A RP1 USB   BUS OFF");
    for(unsigned i=0;i<2;i++){
        char line[36];
        rp_usb_line(line,i,rp_rc[i],&rp_hosts[i]);
        logline(line);
    }
    logline(cia?"P2C CIA READY  TAP SHIFT":"P2C CIA OFF");
    bool live=p2_wait(4000000,&acked);
    value_log("CIA ACK",acked,4);
    logline(live?"P2C CIA LIVE":"P2C CIA FAIL");
    (void)p2_wait(1000000,&acked);
}
#endif
#endif
