/* SPDX-License-Identifier: MPL-2.0 */
#ifndef HW_MODEL
#define rd32le(a) IO(a)
#define wr32le(a,v) (IO(a)=(v))
#define rd16le(a) (*(volatile uint16_t*)(uintptr_t)(a))
#define wr16le(a,v) (rd16le(a)=(v))
#define rd8(a) (*(volatile uint8_t*)(uintptr_t)(a))
#define wr8(a,v) (rd8(a)=(v))
#define fence() asm volatile("dsb sy":::"memory")
#define dmb() fence()
#define dsb() fence()
#define bcm2712_cntpct() counter()
#define bcm2712_cntfrq() GET(cntfrq_el0)
static void bcm2712_udelay(unsigned us){
    uint64_t start=counter(),ticks=bcm2712_cntfrq()*us/1000000;
    while(counter()-start<ticks){}
}
/* Get the firmware station address if the bootloader cleared GEM SA1.
 * Keep the property buffer separate from a timed-out display transaction. */
static bool firmware_mac(void){
#if defined(D15) || defined(CM4_RUN)
    __attribute__((section(".dma")))
#endif
    static volatile uint32_t m[8] __attribute__((aligned(64)));
    volatile uint32_t *mb=(void*)MAILBOX_PA;
    uint32_t token=(uint32_t)(uintptr_t)m|0xc0000008u;
    m[0]=32;m[1]=0;m[2]=0x10003;m[3]=8;
    m[4]=m[5]=m[6]=m[7]=0;
    fence();
    uint64_t start=counter(),limit=bcm2712_cntfrq()/3;
    while(mb[14]>>31)if(counter()-start>limit)return false;
    mb[8]=token;
    while(counter()-start<limit){
        if((mb[6]&0x40000000) || mb[0]!=token)continue;
        fence();
        if(m[1]!=0x80000000u || m[4]!=0x80000006u)return false;
        for(unsigned i=0;i<6;i++)mac[i]=((volatile uint8_t*)&m[5])[i];
        return !(mac[0]&1) && (m[5] || (m[6]&65535));
    }
    return false;
}
#endif
#define kprintf(...) ((void)0)
#ifdef CORE_2711
#include "genet.inc"
#else
#include "pcie.inc"
#include "gem.inc"
static bool gem_send(const uint8_t *frame,unsigned n){
    if(!mode || n>MAX_FRAME || n<14 || !(load(storage.tx[tx].ctl)&TX_FREE))return false;
    fence();
    for(unsigned i=0;i<n;i++)storage.output[tx][i]=frame[i];
    while(n<60)storage.output[tx][n++]=0;
    fence();
    store(storage.tx[tx].ctl,n|TX_LAST|(tx==NTX-1?TX_WRAP:0));
    fence();
    put(NCR,RUN|KICK);
    tx=(tx+1)%NTX;
    return true;
}
static unsigned gem_receive(uint8_t *frame){
    struct desc *d=&storage.rx[rx];
    unsigned a=load(d->addr);
    if(!(a&RX_READY))return 0;
    fence();
    unsigned ctl=load(d->ctl),n=ctl&8191;
    if((ctl&RX_COMPLETE)!=RX_COMPLETE || n<14 || n>MAX_FRAME)n=0;
    unsigned i=0;
#ifdef D15
    for(;i+8<=n;i+=8){
        uint64_t word;
        __builtin_memcpy(&word,&storage.input[rx][i],8);
        __builtin_memcpy(frame+i,&word,8);
    }
#endif
    for(;i<n;i++)frame[i]=storage.input[rx][i];
    fence();
    store(d->addr,a&~RX_READY);
    rx=(rx+1)%NRX;
    return n;
}
#undef get
#undef put
#undef load
#undef store
#endif
