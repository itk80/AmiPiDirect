/* SPDX-License-Identifier: MPL-2.0
 * Register windows and AC64 checks adapted from AmiPi603 emu68-pi5
 * bcm2712/ppc_usb{.c,_layout.h}. Direct runs LE with identity-mapped,
 * uncached .dma arenas and uses the same inbound alias as GEM. */
#pragma once
#include "usb_xhci.h"
static struct UsbHost rp_hosts[2] __attribute__((section(".dma"),aligned(65536)));
static unsigned rp_offset(void *ctx,uint32_t reg){
    if((reg&3) || reg>=65536)return 0;
    if(ctx==&rp_hosts[0])return 0x200000+reg;
    if(ctx==&rp_hosts[1])return 0x300000+reg;
    return 0;
}
static uint32_t rp_usb_read(void *ctx,uint32_t reg){
    unsigned off=rp_offset(ctx,reg);
    return off?getreg(off):~0u;
}
static void rp_usb_write(void *ctx,uint32_t reg,uint32_t value){
    unsigned off=rp_offset(ctx,reg);
    if(off)putreg(off,value);
}
static uint64_t rp_usb_dma(void *ctx,const void *ptr,size_t n){
    if(!rp_offset(ctx,0) || !n || n>sizeof(struct UsbHost) ||
       (uintptr_t)ptr-(uintptr_t)ctx>sizeof(struct UsbHost)-n)return 0;
    return 0x1000000000ull+(uintptr_t)ptr;
}
static void rp_usb_wait(void *ctx){(void)ctx;asm volatile("yield");}
static int rp_usb_init(struct UsbHost *h){
    unsigned cap=rp_usb_read(h,0),hcs=rp_usb_read(h,8);
    unsigned scratch=(hcs>>27)|(((hcs>>21)&31)<<5);
    if(!cap || cap==~0u || !(rp_usb_read(h,16)&1) || scratch>USB_SCRATCHPADS)
        return USB_UNSUPPORTED;
    struct UsbPlatform io={h,rp_usb_read,rp_usb_write,rp_usb_dma,
        otg_barrier,otg_barrier,otg_us,rp_usb_wait,65536};
    int rc=usbHostInit(h,&io);
    if(!rc && (rc=usbHostCheckRings(h)))usbHostStop(h);
    return rc;
}
/* Three rows fit even at the largest splash text size. P and C are
 * root port power and connection masks. E is the last enum step in error. */
static inline void rp_usb_line(char line[36],unsigned i,unsigned rc,struct UsbHost *h){
    const char hex[]="0123456789ABCDEF";
    unsigned power=0,connected=0,hid=0,disks=0,error=0;
    if(!rc){
        for(unsigned j=0;j<h->ports && j<USB_PORTS;j++){
            unsigned s=rp_usb_read(h,h->op+0x400+j*16);
            power|=((s>>9)&1)<<j;
            connected|=(s&1)<<j;
        }
        for(unsigned j=0;j<USB_PORTS;j++){
            const struct UsbDevice *d=&h->device[j];
            if(d->connected){hid+=d->hid_count;disks+=!!d->configured;}
            if(h->port_state[j].reason)error=h->port_state[j].step;
        }
        if(h->failed)rc=0x80|h->last_error;
    }
    const char *fmt="USB0 RC00 P0 C0 HID0 DISK0 E00";
    unsigned n=0;
    do{line[n]=fmt[n];}while(fmt[n++]);
    line[3]=hex[i&1];line[7]=hex[(rc>>4)&15];line[8]=hex[rc&15];
    line[11]=hex[power&15];line[14]=hex[connected&15];
    line[19]=hex[hid>15?15:hid];line[25]=hex[disks&15];
    line[28]=hex[(error>>4)&15];line[29]=hex[error&15];
}
