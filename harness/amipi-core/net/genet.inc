/* SPDX-License-Identifier: MPL-2.0
 * Adapted from fork/emu68/src/raspi/genet.c (a0c11786), the cable of AmiPi603 on the Pi 4 and CM4.
 * GENET v5, default rings (16), polled. RAM is mapped non-cacheable here and DMA addresses are physical ones. */
#ifndef GENET_BASE
#define GENET_BASE 0xfd580000ul
#endif
enum {
    SYS_REV=0, SYS_PORT=4, SYS_FLUSH=8, RGMII=0x8c, RBUF_CTRL=0x300, RBUF_EEE=0x39c, TBUF_SIZE=0x3b4,
    TBUF_EEE=0x694, UMAC_CMD=0x808, UMAC_MAC0=0x80c, UMAC_MAC1=0x810, UMAC_MAX=0x814, UMAC_EEE=0x864,
    UMAC_FLUSH=0xb34, UMAC_MIB=0xd80, UMAC_MDIO=0xe14,
    RX_DESC=0x2000, RX_RING=0x3000, RX_DMA=0x3040, TX_DESC=0x4000, TX_RING=0x5000, TX_DMA=0x5040,
    /* ring registers. PTR0 and PTR1 are the write and read pointer of RX, the read and write pointer of TX */
    PTR0=0, RX_PROD=8, RX_CONS=12, TX_CONS=8, TX_PROD=12, BUF_SIZE=16, START=20, END=28, DONE=0x24, XON=0x28, PTR1=0x2c,
    RING_CFG=0, DMA_CTRL=4, BURST=12, RX_TIMEOUT=0x6c,
    NDESC=256, STRIDE=2048, RING=16, DMA_ON=(1<<(RING+1))|1, MAX_FRAME=1514,
    TX_ON=1, RX_ON=2, HALF=1<<10, PAUSE_OFF=(1<<8)|(1<<28), RESET=(1<<13)|(1<<15),
    SOP=1<<13, EOP=1<<14, OWN=1<<15,
};
#if defined(D15) || !defined(HW_MODEL)
__attribute__((section(".dma")))
#endif
static uint8_t rx_data[NDESC][STRIDE] __attribute__((aligned(4096)));
#if defined(D15) || !defined(HW_MODEL)
__attribute__((section(".dma")))
#endif
static uint8_t tx_data[NDESC][STRIDE] __attribute__((aligned(4096)));
static uint32_t rx,tx,mode,stage,speed;
static uint64_t next_poll;
static unsigned phy_addr;
#define get(reg) rd32le(GENET_BASE+(reg))
#define put(reg,val) wr32le(GENET_BASE+(reg),(val))

static int mdio(unsigned reg,int data){
    uint32_t cmd=(data<0?1u<<27:(1u<<26)|(unsigned)data)|(phy_addr<<21)|(reg<<16);
    uint64_t begin=bcm2712_cntpct();
    put(UMAC_MDIO,cmd);
    put(UMAC_MDIO,cmd|(1u<<29));
    while((cmd=get(UMAC_MDIO))&(1u<<29))
        if(bcm2712_cntpct()-begin>bcm2712_cntfrq()/50)return -1;
    return data<0 && cmd&(1u<<28)?-1:(int)(cmd&0xffff); /* bit 28: nobody answered */
}
static void poll_link(void){
    uint64_t now=bcm2712_cntpct();
    if(now<next_poll)return;
    next_poll=now+bcm2712_cntfrq()/4;
    (void)mdio(1,-1); /* clear latched link loss */
    int status=mdio(1,-1),aux=status>0 && status!=0xffff && (status&0x24)==0x24?mdio(0x19,-1):-1;
    /* 1 and 2: 10 half and full, 3 and 5: 100, 6 and 7: 1000 */
    unsigned m=aux<0 || aux==0xffff?0:(unsigned)(aux>>8)&7;
    if(m==4)m=0;
    if(m==mode)return;
    mode=m;
    speed=!m?0:m>=6?1000:m>=3?100:10;
    uint32_t cmd=get(UMAC_CMD)&~((3u<<2)|HALF|TX_ON|RX_ON);
    if(m){
        put(RGMII,(get(RGMII)&~((1u<<5)|(1u<<16)))|(1u<<4)|(1u<<6));
        cmd|=(m>=6?2u<<2:m>=3?1u<<2:0)|(m==1 || m==3 || m==6?HALF:0)|PAUSE_OFF|TX_ON|RX_ON;
    }
    put(UMAC_CMD,cmd);
}
/* Quiet before the image is left: nothing may write to memory afterwards. */
static void genet_stop(void){
    put(UMAC_CMD,get(UMAC_CMD)&~(uint32_t)(TX_ON|RX_ON));
    put(TX_DMA+DMA_CTRL,0);
    put(RX_DMA+DMA_CTRL,0);
    fence();
}
static void ring(unsigned at,unsigned dma){
    put(dma+BURST,8);
    put(at+START,0);put(at+PTR0,0);put(at+PTR1,0);
    put(at+END,NDESC*3-1);
    put(at+BUF_SIZE,(NDESC<<16)|STRIDE);
    put(at+DONE,1); /* a frame is reported when it is in: nothing waits for an interrupt */
    put(dma+RING_CFG,1u<<RING);
}
static int genet_init(void){
    stage=1;
    if(((get(SYS_REV)>>24)&15)!=6)return 0;
    stage=2;
    if(!firmware_mac()){
        unsigned hi=get(UMAC_MAC0),lo=get(UMAC_MAC1);
        for(unsigned i=0;i<4;i++)mac[i]=hi>>(24-8*i);
        mac[4]=lo>>8;mac[5]=lo;
        if((mac[0]&1) || !(hi|(lo&65535)))return 0;
    }
    /* The boot loader may have used the controller for TFTP. */
    genet_stop();
    put(SYS_FLUSH,2);bcm2712_udelay(10);
    put(SYS_FLUSH,0);bcm2712_udelay(10);
    put(UMAC_CMD,RESET);bcm2712_udelay(10);
    put(UMAC_CMD,0);
    put(UMAC_MIB,7);put(UMAC_MIB,0);
    put(UMAC_MAX,1536);
    put(RBUF_CTRL,get(RBUF_CTRL)|2); /* two bytes in front of a frame */
    put(TBUF_SIZE,1);
    put(SYS_PORT,3); /* external gigabit PHY */
    put(UMAC_MAC0,(uint32_t)mac[0]<<24|mac[1]<<16|mac[2]<<8|mac[3]);
    put(UMAC_MAC1,mac[4]<<8|mac[5]);
    put(UMAC_FLUSH,1);bcm2712_udelay(10);
    put(UMAC_FLUSH,0);
    ring(RX_RING,RX_DMA);
    rx=get(RX_RING+RX_PROD)&0xffff;
    put(RX_RING+RX_CONS,rx);
    put(RX_RING+XON,(5<<16)|(NDESC>>4));
    ring(TX_RING,TX_DMA);
    tx=get(TX_RING+TX_CONS)&0xffff;
    put(TX_RING+TX_PROD,tx);
    put(TX_RING+XON,0); /* no flow period */
    for(unsigned i=0;i<NDESC;i++){
        put(RX_DESC+12*i+4,(uint32_t)(uintptr_t)rx_data[i]);
        put(RX_DESC+12*i+8,0);
        put(RX_DESC+12*i,(STRIDE<<16)|OWN);
        put(TX_DESC+12*i+4,(uint32_t)(uintptr_t)tx_data[i]);
        put(TX_DESC+12*i+8,0);
        put(TX_DESC+12*i,0);
    }
    put(RX_DMA+RX_TIMEOUT,0);
    put(UMAC_EEE,0);put(RBUF_EEE,0);put(TBUF_EEE,0);
    fence();
    /* "rgmii-rxid": the PHY delays the receive clock, the controller the transmit clock. Only a boot from the
       network leaves this set up; after a boot from the card frames went out and none came in. */
    put(RGMII,(get(RGMII)&~(1u<<16))|(1u<<6));
    stage=3;
    int id=0;
    for(phy_addr=1;;phy_addr--){ /* 1 on the Pi 4, 0 on the CM4 */
        id=mdio(2,-1);
        if((id>0 && id!=0xffff) || !phy_addr)break;
    }
    if(id<=0 || id==0xffff)return 0;
    stage=4;
    int skew,clock;
    if(mdio(0x18,0x7007)<0 || (skew=mdio(0x18,-1))<0 || mdio(0x18,0x8007|(skew&0x7ff8)|0x100)<0 ||
       mdio(0x1c,3<<10)<0 || (clock=mdio(0x1c,-1))<0 || mdio(0x1c,0x8000|(3<<10)|(clock&0x1ff))<0 ||
       mdio(4,0x1e1)<0 || mdio(9,0x200)<0 || mdio(0,0x1200)<0)return 0;
    put(RX_DMA+DMA_CTRL,DMA_ON);
    put(TX_DMA+DMA_CTRL,DMA_ON);
    mode=speed=0;next_poll=0;
    stage=5;
    poll_link();
    return 1;
}
static bool gem_send(const uint8_t *frame,unsigned n){
    if(!mode || n>MAX_FRAME || n<14 || ((tx-get(TX_RING+TX_CONS))&0xffff)>=NDESC)return false;
    unsigned slot=tx%NDESC;
    fence();
    for(unsigned i=0;i<n;i++)tx_data[slot][i]=frame[i];
    while(n<60)tx_data[slot][n++]=0;
    put(TX_DESC+12*slot,(n<<16)|(0x3f<<7)|0x40|SOP|EOP); /* whole frame, add the CRC */
    fence();
    tx=(tx+1)&0xffff;
    put(TX_RING+TX_PROD,tx);
    return true;
}
static unsigned gem_receive(uint8_t *frame){
    if((get(RX_RING+RX_PROD)&0xffff)==rx)return 0;
    unsigned slot=rx%NDESC;
    uint32_t status=get(RX_DESC+12*slot);
    unsigned n=status>>16;
    fence();
    n=n>=2+14 && n<=2+MAX_FRAME && (status&(SOP|EOP|31))==(SOP|EOP)?n-2:0;
    for(unsigned i=0;i<n;i++)frame[i]=rx_data[slot][i+2];
    fence();
    rx=(rx+1)&0xffff;
    put(RX_RING+RX_CONS,rx);
    return n;
}
#undef get
#undef put
