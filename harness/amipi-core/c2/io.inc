/* SPDX-License-Identifier: MPL-2.0
 * CM4 carrier USB. CPU0 owns the uncached DWC2 arena and HID producer.
 * Pi 4B also exposes read-only USB storage over D31. */
#include "../../../Hardware/usb/usb_dwc2.h"
#include "../../../Hardware/usb/usb_hid.h"
/* xHCI validates the DMA base before enabling ports. A weaker explicit
 * alignment here overrides the 64 KiB alignment inherited from UsbHost. */
static struct UsbHost host4 __attribute__((section(".dma"),aligned(65536)));
static unsigned mouse4;
#ifdef DIRECT_W4
#include "../../whdload/w4/media.h"
#endif
#include "../d15/input.h"
static struct Pad pad4;
#ifdef CM4_PS32
#include "keyboard.inc"
#include "../d40/splash.inc"
#include "aga.inc"
#endif
static bool usb4;
#ifdef PI4_VL805
static struct UsbHidKeys keys4[USB_PORTS];
#endif
static uint32_t rd4(void *c,uint32_t a){return IO(0xfe980000ul+a);}
static void wr4(void *c,uint32_t a,uint32_t v){IO(0xfe980000ul+a)=v;}
static uint64_t dma4(void *c,const void *p,size_t n){
    uintptr_t offset=(uintptr_t)p-(uintptr_t)&host4;
    if(!n || offset>=sizeof host4 || n>sizeof host4-offset)return 0;
    return (uintptr_t)p|0xc0000000u;
}
static void sync4(void *c,void *p,size_t n){asm volatile("dsb sy":::"memory");}
static uint64_t micros4(void *c){return counter()*1000000/GET(cntfrq_el0);}
static void relax4(void *c){asm volatile("yield");}
#ifdef CM4_MESA
/* Match AmiPi603 0.4.1 platform post-init. CPU0 is the only VC caller
 * until handoff. A timeout blocks handoff to avoid consuming late replies. */
static int arm_property4(unsigned tag,unsigned rate,unsigned *out){
    static volatile unsigned m[16] __attribute__((section(".dma"),aligned(64)));
    volatile unsigned *mb=(void*)MAILBOX_PA;
    unsigned token=(uintptr_t)m|0xc0000008u;
    unsigned size=tag==0x38002?12:8;
    m[0]=24+size;m[1]=0;m[2]=tag;m[3]=m[4]=size;m[5]=3;m[6]=rate;m[7]=m[8]=0;
    fence();
    uint64_t end=counter()+GET(cntfrq_el0)/3;
    while(mb[14]>>31)if(counter()>end)return 0;
    mb[8]=token;
    while((mb[6]&0x40000000)||mb[0]!=token)if(counter()>end)return 0;
    fence();
    *out=m[1]==0x80000000 && m[4]==0x80000008 && m[5]==3?m[6]:0;
    return 1;
}
static int arm_clock4(void){
    unsigned rate,maximum,reply;
    if(!arm_property4(0x30002,0,&rate) || !arm_property4(0x30004,0,&maximum))return 0;
    value("ARM BEFORE HZ",rate);
    if(maximum>1500000000u)maximum=1500000000u;
    if(rate && maximum>rate && !arm_property4(0x38002,maximum,&reply))return 0;
    if(!arm_property4(0x30002,0,&rate))return 0;
    value("ARM AFTER HZ",rate);
    return 1;
}
#endif
#ifdef PI4_VL805
#include "vl805.inc"
extern void start31(struct UsbHost *);
extern void step31(uint64_t);
#endif
static void io4_start(void){
#ifdef CM4_PS32
    start_keys4();
#endif
#ifdef PI4_VL805
    if(vl805_4){
        int err=prepare_vl4();
        if(err==USB_TIMEOUT)return;
#ifdef CM4_MESA
        if(!arm_clock4()){report("ARM MAILBOX TIMEOUT");return;}
#endif
        asm volatile("dmb ishst":::"memory");
        *(volatile unsigned *)0x6823003c=1;
        if(!err && !start_vl4()){start31(&host4);usb4=true;}
        return;
    }
#endif
    static volatile unsigned m[8] __attribute__((section(".dma"),aligned(64)));
    volatile unsigned *mb=(void*)MAILBOX_PA;
    unsigned token=(uintptr_t)m|0xc0000008u;
    m[0]=32;m[1]=0;m[2]=0x28001;m[3]=8;m[4]=8;m[5]=3;m[6]=3;m[7]=0;
    fence();
    uint64_t end=counter()+GET(cntfrq_el0)/3;
    while(mb[14]>>31)if(counter()>end)return;
    mb[8]=token;
    while((mb[6]&0x40000000)||mb[0]!=token)if(counter()>end)return;
    fence();
    if(m[1]!=0x80000000 || m[4]!=0x80000008 || m[6]!=1){report("USB POWER FAIL");return;}
#ifdef CM4_MESA
    if(!arm_clock4()){report("ARM MAILBOX TIMEOUT");return;}
#endif
    /* CPU0 has consumed the last VC reply. Hand off to CPU1. */
    asm volatile("dmb ishst":::"memory");
    *(volatile unsigned *)0x6823003c=1;
    struct UsbPlatform io={0,rd4,wr4,dma4,sync4,sync4,micros4,relax4,4096};
    int rc=usbDwc2Init(&host4,&io);
    value("DWC2",rc);usb4=!rc;
}
#include "activity.h"
static void io4_poll(void){
    static uint64_t pulse;
    uint64_t t=counter();
    if(t>=pulse){
        pulse=t+GET(cntfrq_el0)/50;
        struct Activity4 *a=(void*)ACTIVITY4_PA;
#ifdef CM4_PS32
        unsigned words[]={splash40.pos,splash40.verified,splash40.err,
            splash40.fields|(splash40.live<<8),aga4_probe,aga4_pins,aga4_compare,aga4_dma};
        for(unsigned j=0;j<8;j++)
            __atomic_store_n(&a->aga[j],__builtin_bswap32(words[j]),__ATOMIC_RELEASE);
        __atomic_store_n(&a->cycles,__builtin_bswap32(bus_cycles4),__ATOMIC_RELAXED);
#endif
        __atomic_store_n(&a->stamp,__builtin_bswap64(t),__ATOMIC_RELEASE);
#ifdef CM4_MESA
        /* Wake the idle GL worker periodically, even without GL requests. */
        asm volatile("sev":::"memory");
#endif
    }
    static uint64_t next;
    static unsigned seen[USB_PORTS];
    volatile uint8_t *m=(void*)0x68000000;
#ifdef CM4_PS32
    if(reset_keys4())return;
    poll_keys4();
#ifdef DIRECT_W4
    static uint64_t due4;
    struct Media4 *m4=(void*)PLAY_PA;
    if(keyboard4 && mget(&m4->session) && t>=due4){
        due4=t+GET(cntfrq_el0)/200;
        unsigned joy=0,pra=0,pot=0,before=mget(&m4->stick);
        int ok=cycle4(0xdff00c,true,false,&joy) && cia4(0,false,&pra) &&
            cycle4(0xdff016,true,false,&pot);
        mstick(m4,before,ok?mjoy(joy,pra,pot):0);
    }
#endif
    if(keyboard4 && !splash40.live && !splash40.err)step_aga4(counter());
    if(pad4.in!=pad4.out)publish(&pad4,m,0,0);
#endif
    if(!usb4)return;
    uint64_t now=counter();
    if(now>=next){
#ifdef PI4_VL805
        if(vl805_4){
            next=now+GET(cntfrq_el0)/1000;
            usbHostPoll(&host4);
            step31(micros4(0));
        }else
#endif
        {
            next=now+GET(cntfrq_el0)/100;
            usbDwc2Poll(&host4);
        }
        for(unsigned i=0;i<USB_PORTS;i++){
            struct UsbDevice *d=&host4.device[i];
            if(seen[i] && (!d->connected || seen[i]!=d->generation)){
#ifdef PI4_VL805
                if(vl805_4){
                    uint8_t released[8]={0};
                    uint32_t events[HID_KEY_EVENTS];
                    unsigned n=usbHidKeyboard(&keys4[i],released,8,events);
                    for(unsigned j=0;j<n;j++)enqueue_raw(&pad4,events[j]&255);
                }
#endif
                seen[i]=0;
            }
            if(d->connected && !seen[i]){
                seen[i]=d->generation;value("USB ID",(unsigned)d->vendor<<16|d->product);
            }
        }
    }
    if(__atomic_load_n(m,__ATOMIC_ACQUIRE))return;
    unsigned rec,proto,n;
    uint8_t r[64];
#ifdef PI4_VL805
    if(vl805_4){
        if(usbHidNext(&host4,&rec,&proto,r,&n))return;
        if(proto==1 && rec<USB_PORTS){
            uint32_t events[HID_KEY_EVENTS];
            unsigned count=usbHidKeyboard(&keys4[rec],r,n,events);
            for(unsigned i=0;i<count;i++)enqueue_raw(&pad4,events[i]&255);
            return;
        }
    }else
#endif
    if(usbDwc2HidNext(&host4,&rec,&proto,r,&n))return;
    if(proto==2 && n>=3){
        m[1]=0;m[2]=3;m[3]=0;m[4]=r[1];m[5]=r[2];m[6]=r[0]&7;
        __atomic_store_n(m,2,__ATOMIC_RELEASE);mouse4++;
    }
}
