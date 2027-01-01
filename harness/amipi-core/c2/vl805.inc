/* SPDX-License-Identifier: MPL-2.0
 * Raspberry Pi 4B only. BCM2711 USB PCIe setup from AmiPi603 aef28b15
 * src/usb/usb_pcie.c. The CM4 NVMe path owns the same port on other boards.
 */
#include "../../../Hardware/usb/usb_pcie.h"
static struct UsbPcie root4;
static uint32_t pci_read4(void *c,unsigned off){return IO(0xfd500000ull+off);}
static void pci_write4(void *c,unsigned off,uint32_t v){IO(0xfd500000ull+off)=v;}
static int notify4(void *c,void *buf,unsigned bytes,uint64_t pa){
    volatile unsigned *mb=(void*)MAILBOX_PA;
    unsigned token=(unsigned)pa|0xc0000008u;
    uint64_t end=counter()+GET(cntfrq_el0);
    fence();
    while(mb[14]>>31)if(counter()>end)return USB_TIMEOUT;
    mb[8]=token;
    while((mb[6]&0x40000000)||mb[0]!=token)if(counter()>end)return USB_TIMEOUT;
    fence();
    return USB_OK;
}
static uint32_t xread4(void *c,unsigned off){
    return off<=root4.xhci_bytes-4 ? IO(root4.xhci_physical+off) : ~0u;
}
static void xwrite4(void *c,unsigned off,uint32_t v){
    if(off<=root4.xhci_bytes-4)IO(root4.xhci_physical+off)=v;
}
static uint64_t xdma4(void *c,const void *p,size_t n){
    uint64_t bus;
    if(!dma4(c,p,n) || usbDmaTranslate(&root4.inbound,(uintptr_t)p,n,&bus))return 0;
    return bus;
}
static int prepare_vl4(void){
    static unsigned request[8] __attribute__((section(".dma"),aligned(64)));
    struct UsbPcieIo pci={0,pci_read4,pci_write4,micros4,relax4,notify4};
    const struct UsbRange in={0,0,0x400000},out={0x1000000,0x601000000ull,0x1000000};
    int rc=usbPcieInit(&root4,&pci,&in,&out,request,(uintptr_t)request);
    value("VL805 PCI",rc);
    return rc;
}
static int start_vl4(void){
    struct UsbPlatform io={0,xread4,xwrite4,xdma4,sync4,sync4,micros4,relax4,root4.xhci_bytes};
    int rc=usbHostInit(&host4,&io);
    value("VL805 XHCI",rc);
    return rc;
}
