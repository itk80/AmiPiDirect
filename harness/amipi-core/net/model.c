/* SPDX-License-Identifier: MPL-2.0
 * RAM register replay for the exact PCIe and GEM initialization in D14.2. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#define HW_MODEL
static uint8_t mac[6];
static uint32_t rc[0x10000/4],gem[1024],phy[32],sysid;
static unsigned reset_writes,expected_phy=1;
static bool rescal,train,pll;
static uint64_t ticks;
static uint64_t bcm2712_cntpct(void){return ++ticks;}
static uint64_t bcm2712_cntfrq(void){return 1000000;}
static void bcm2712_udelay(unsigned us){ticks+=us;}
static bool firmware_mac(void){return false;}
#define fence() __atomic_thread_fence(__ATOMIC_SEQ_CST)
#define dsb() fence()
#define dmb() fence()
static uint32_t rd32le(uintptr_t);
static void wr32le(uintptr_t,uint32_t);
static uint16_t rd16le(uintptr_t a){return rd32le(a&~3ul)>>((a&2)*8);}
static uint8_t rd8(uintptr_t a){return rd32le(a&~3ul)>>((a&3)*8);}
static void wr16le(uintptr_t a,uint16_t v){
    unsigned shift=(a&2)*8;a&=~3ul;
    wr32le(a,(rd32le(a)&~(65535u<<shift))|((unsigned)v<<shift));
}
static void wr8(uintptr_t a,uint8_t v){
    unsigned shift=(a&3)*8;a&=~3ul;
    wr32le(a,(rd32le(a)&~(255u<<shift))|((unsigned)v<<shift));
}
#include "hardware.inc"
#define ROOT BCM2712_BCM2712_PCIE2_VA
static uint32_t *slot(uintptr_t a){
    assert(!(a&3));
    if(a>=ROOT && a-ROOT<sizeof rc)return rc+(a-ROOT)/4;
    if(a>=GEM_BASE && a-GEM_BASE<sizeof gem)return gem+(a-GEM_BASE)/4;
    assert(a>=(uintptr_t)&storage && a<=(uintptr_t)&storage+sizeof storage-4);
    return (uint32_t*)a;
}
static uint32_t rd32le(uintptr_t a){
    if(a==BCM2712_RP1_SYSINFO_VA)return sysid;
    if(a==BCM2712_BCM2712_RESCAL_VA+8)return rescal;
    if(a==BCM2712_BCM2712_RESCAL_VA || a==BCM2712_BCM2712_RESET_VA+32)return 0;
    return *slot(a);
}
static void wr32le(uintptr_t a,uint32_t v){
    if(a==BCM2712_BCM2712_RESCAL_VA)return;
    if(a==BCM2712_BCM2712_RESET_VA+24 || a==BCM2712_BCM2712_RESET_VA+28){
        assert(v==4096);reset_writes++;return;
    }
    if(a==ROOT+0x1104 && pll)v=0;
    if(a==ROOT+0x4064 && train)rc[0x4068/4]=48;
    if(a==GEM_BASE+TSR)v=0;
    if(a==GEM_BASE+MAN){
        unsigned i=(v>>18)&31;
        assert(((v>>23)&31)==expected_phy);
        if((v>>28)==5)phy[i]=v&65535;
        v=phy[i];
    }
    *slot(a)=v;
}
int main(void){
    assert(rp_attach_hw()==-1);rescal=true;
    assert(rp_attach_hw()==-5);pll=true;
    assert(rp_attach_hw()==-2);train=true;
    assert(rp_attach_hw()==-3);
    sysid=0x20001927;
    unsigned resets=reset_writes;
    assert(!rp_attach_hw() && resets==reset_writes);
    rc[0x4038/4]=0;assert(rp_attach_hw()==-4);
    memset(rc,0,sizeof rc);
    assert(!rp_attach_hw() && reset_writes==resets+3);
    assert(!pi5_eth_init() && stage==1);
    gem[MID/4]=0x70109;gem[DCFG6/4]=0x802080;
    assert(!pi5_eth_init() && stage==2);
    gem[SA1/4]=0x33221102;
    assert(!pi5_eth_init() && stage==4);
    gem[NSR/4]=4;phy[2]=1;phy[1]=0x24;phy[9]=512;phy[10]=2048;
    assert(pi5_eth_init() && stage==5 && speed==1000);
    assert(gem[RXHIGH/4]==16 && gem[TXHIGH/4]==16);
    uint8_t data[1514]={0};
    for(unsigned i=0;i<2*NRX;i++){
        struct desc *d=&storage.rx[rx];
        d->addr|=1;d->ctl=RX_COMPLETE|64;storage.input[rx][0]=i;
        assert(gem_receive(data)==64 && data[0]==(uint8_t)i && !(d->addr&1));
        unsigned at=tx;
        assert(gem_send(data,64) && storage.output[at][0]==(uint8_t)i);
        storage.tx[at].ctl|=TX_FREE;
    }
    assert(!rx && !tx);
    storage.rx[0].addr|=1;storage.rx[0].ctl=RX_COMPLETE|1515;
    assert(!gem_receive(data) && rx==1);
    storage.tx[0].ctl=0;assert(!gem_send(data,64));
    ticks+=300000;phy[1]=0;poll_link();assert(!speed);
    ticks+=300000;phy[1]=0x24;phy[9]=0;phy[4]=phy[5]=256;
    poll_link();assert(speed==100);
    expected_phy=phy_addr=0;
    assert(pi5_eth_init() && speed==100);
    puts("PASS CM5 MDIO 0 + PCIe cold/warm + 5 faults, GEM PHY 1000/down/100, two ring wraps, bad RX, busy TX");
}
