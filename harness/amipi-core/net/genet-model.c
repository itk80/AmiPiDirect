/* SPDX-License-Identifier: MPL-2.0
 * RAM registers in place of GENET v5: the start, the link, both rings with their wraps, and the faults. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#define HW_MODEL
#define CORE_2711
static uint8_t mac[6];
static uint32_t reg[0x10000/4],phy[32];
static int phy_at=1;            /* -1: no PHY */
static bool board_mac,hang;
static uint64_t ticks;
static uint64_t bcm2712_cntpct(void){return ++ticks;}
static uint64_t bcm2712_cntfrq(void){return 1000000;}
static void bcm2712_udelay(unsigned us){ticks+=us;}
static bool firmware_mac(void){
    if(board_mac)memcpy(mac,"\xdc\xa6\x32\x01\x02\x03",6);
    return board_mac;
}
#define fence() __atomic_thread_fence(__ATOMIC_SEQ_CST)
static uint32_t rd32le(uintptr_t);
static void wr32le(uintptr_t,uint32_t);
#include "hardware.inc"
#define R(a) reg[(a)/4]
static uint32_t rd32le(uintptr_t a){
    assert(a>=GENET_BASE && a-GENET_BASE<sizeof reg && !(a&3));
    return R(a-GENET_BASE);
}
static void wr32le(uintptr_t a,uint32_t v){
    assert(a>=GENET_BASE && a-GENET_BASE<sizeof reg && !(a&3));
    a-=GENET_BASE;
    assert(a!=SYS_REV && a!=RX_RING+RX_PROD && a!=TX_RING+TX_CONS); /* the controller's own */
    if(a==UMAC_MDIO && v>>29&1){
        unsigned i=v>>16&31,there=(int)(v>>21&31)==phy_at;
        assert((v>>26&3)==1 || (v>>26&3)==2);
        if(there && (v>>26&1))phy[i]=v&65535;
        if(!hang)v&=~(1u<<29);
        if(v>>27&1)v=(v&~65535u)|(there?phy[i]:0x1000ffff);
    }
    R(a)=v;
}
static void link(unsigned bmsr,unsigned aux){phy[1]=bmsr;phy[0x19]=aux<<8;ticks+=300000;poll_link();}
/* A frame from the wire into the next descriptor */
static void arrive(unsigned n,unsigned flags,uint8_t first){
    unsigned at=R(RX_RING+RX_PROD)%NDESC;
    rx_data[at][2]=first;
    R(RX_DESC+12*at)=(n+2)<<16|flags;
    R(RX_RING+RX_PROD)=(R(RX_RING+RX_PROD)+1)&0xffff;
}
int main(void){
    uint8_t data[1514]={0};
    assert(!genet_init() && stage==1);
    R(SYS_REV)=6u<<24;
    assert(!genet_init() && stage==2);                              /* no address from anywhere */
    R(UMAC_MAC0)=0x02112233;R(UMAC_MAC1)=0x4455;phy_at=-1;
    assert(!genet_init() && stage==3 && !memcmp(mac,"\2\x11\x22\x33\x44\x55",6));
    hang=true;assert(!genet_init() && stage==3);hang=false;
    assert(!(R(RX_DMA+DMA_CTRL)|R(TX_DMA+DMA_CTRL)));               /* a failed start leaves DMA off */
    board_mac=true;phy[2]=0x600d;
    for(phy_at=0;phy_at<2;phy_at++){
        R(RX_RING+RX_PROD)=65530;R(TX_RING+TX_CONS)=65533;          /* as TFTP may leave them */
        assert(genet_init() && stage==5 && (int)phy_addr==phy_at && !mode && !speed);
        assert(R(UMAC_MAC0)==0xdca63201 && R(UMAC_MAC1)==0x0203);
        assert(R(RX_DMA+DMA_CTRL)==DMA_ON && R(TX_DMA+DMA_CTRL)==DMA_ON);
        assert(R(RX_DESC+12*255+4)==(uint32_t)(uintptr_t)rx_data[255] && R(RX_DESC+12*255)==((2048u<<16)|OWN));
        assert(phy[4]==0x1e1 && phy[9]==0x200 && phy[0]==0x1200 && !gem_send(data,64) && !gem_receive(data));
    }
    phy_at=1;
    static const struct {unsigned aux,speed,bits;} modes[]={{7,1000,8},{6,1000,8|HALF},{5,100,4},{3,100,4|HALF},{2,10,0},{1,10,HALF}};
    for(unsigned i=0;i<6;i++){
        link(0x24,modes[i].aux);
        assert(speed==modes[i].speed && (R(UMAC_CMD)&(12|HALF|TX_ON|RX_ON))==(modes[i].bits|TX_ON|RX_ON));
    }
    link(0x20,7);assert(!mode && !speed && !(R(UMAC_CMD)&(TX_ON|RX_ON)) && !gem_send(data,64));
    link(0xffff,7);assert(!mode);
    link(0x24,4);assert(!mode);
    link(0x24,7);assert(speed==1000 && (R(RGMII)&0x10050)==0x50);
    /* Both rings around their 256 descriptors and the 16-bit indices */
    for(unsigned i=0;i<66000;i++){
        arrive(64,SOP|EOP,i);
        assert(gem_receive(data)==64 && data[0]==(uint8_t)i && R(RX_RING+RX_CONS)==R(RX_RING+RX_PROD));
        unsigned slot=tx%NDESC;
        assert(gem_send(data,20) && tx_data[slot][0]==(uint8_t)i && R(TX_DESC+12*slot)>>16==60);
        assert(R(TX_RING+TX_PROD)==tx);
        R(TX_RING+TX_CONS)=tx;
    }
    for(unsigned i=0;i<NDESC;i++)assert(gem_send(data,1514));
    assert(!gem_send(data,64));                                     /* all descriptors still with the controller */
    R(TX_RING+TX_CONS)=(R(TX_RING+TX_CONS)+1)&0xffff;assert(gem_send(data,64) && !gem_send(data,64));
    assert(!gem_send(data,13) && !gem_send(data,1515));
    /* Broken frames are consumed and give nothing */
    static const struct {unsigned n,flags;} bad[]={{64,SOP},{64,EOP},{64,SOP|EOP|2},{13,SOP|EOP},{1515,SOP|EOP},{2045,SOP|EOP}};
    for(unsigned i=0;i<6;i++){
        arrive(bad[i].n,bad[i].flags,0);
        assert(!gem_receive(data) && R(RX_RING+RX_CONS)==R(RX_RING+RX_PROD));
    }
    arrive(1514,SOP|EOP,7);assert(gem_receive(data)==1514 && data[0]==7 && !gem_receive(data));
    genet_stop();
    assert(!(R(RX_DMA+DMA_CTRL)|R(TX_DMA+DMA_CTRL)) && !(R(UMAC_CMD)&(TX_ON|RX_ON)));
    puts("PASS GENET start, MAC and PHY 0/1/none, six speeds, both rings over 65536 frames, full TX, six bad RX, stop");
}
