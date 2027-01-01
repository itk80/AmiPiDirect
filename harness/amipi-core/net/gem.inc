/* SPDX-License-Identifier: MPL-2.0
 * Adapted from fork/emu68-pi5/src/bcm2712/ppc_ethernet.c (574d08af).
 * Private DMA storage in the diagnostic image. No PPC/guest access. */
#define GEM_BASE (BCM2712_RP1_BAR1_VA+0x100000)
enum {
    NCR = 0, NCFGR = 4, NSR = 8, USRIO = 12, DMACFG = 16, TSR = 20,
    RBQP = 24, TBQP = 28, RSR = 32, ISR = 36, IDR = 44, MAN = 52,
    SA1 = 0x88, MID = 0xfc, DCFG6 = 0x294, TXHIGH = 0x4c8, RXHIGH = 0x4d4,
    MPE = 16, RUN = MPE | 12, KICK = 1 << 9,
    CONFIG = (2 << 21) | (5 << 18) | (1 << 17), /* 128-bit, MDC /96, strip CRC */
#ifdef D22
    NRX = 256, NTX = 32,
#else
    NRX = 16, NTX = 8,
#endif
    STRIDE = 2048, MAX_FRAME = 1514,
    RX_READY = 1, RX_WRAP = 2, RX_COMPLETE = 3 << 14,
    TX_LAST = 1 << 15, TX_WRAP = 1 << 30, TX_FREE = 1u << 31
};


struct desc { uint32_t addr, ctl, high, reserved; };
struct pool {
    struct desc rx[NRX], tx[NTX], parked[2];
    uint8_t input[NRX][STRIDE] __attribute__((aligned(128)));
    uint8_t output[NTX][STRIDE];
};
#ifdef D15
__attribute__((section(".dma")))
#endif
static struct pool storage __attribute__((aligned(4096)));
#define pool_va (&storage)
#define DMA(member) (BCM2712_RP1_AXI_HOST_DRAM_BASE+(uintptr_t)&storage.member)
#define get(reg) rd32le(GEM_BASE + (reg))
#define put(reg, val) wr32le(GEM_BASE + (reg), (val))
#define load(field) rd32le((uintptr_t)&(field))
#define store(field, val) wr32le((uintptr_t)&(field), (val))

static uint32_t rx,tx,mode,stage,speed;
static uint64_t next_poll;
#define publish(field,val) ((field)=(val))
static bool address(void){
    unsigned lo=get(SA1),hi=get(SA1+4);
    if((lo&1) || !(lo || (hi&65535)))return firmware_mac();
    for(unsigned i=0;i<6;i++)mac[i]=(i<4?lo:hi)>>(8*(i%4));
    return !(mac[0]&1) && (lo || (hi&65535));
}
static bool wait_bit(unsigned reg, unsigned mask, unsigned want)
{
    uint64_t start = bcm2712_cntpct();
    do {
        if ((get(reg) & mask) == want) return true;
    } while (bcm2712_cntpct() - start < bcm2712_cntfrq() / 500);
    return false;
}

/* CM5 routes its PHY to address 0, Pi 5 B to address 1. */
static unsigned phy_addr=1;
static int mdio(unsigned reg, int data)
{
    if (!wait_bit(NSR, 4, 4)) return -1;
    put(MAN, (data < 0 ? 0x60000000u : 0x50000000u | (unsigned)data) |
             (phy_addr << 23) | (reg << 18) | (2 << 16));
    if (!wait_bit(NSR, 4, 4)) return -1;
    return get(MAN) & 0xffff;
}

static unsigned negotiate(void)
{
    int status = mdio(1, -1); /* clear latched link loss */
    if (status < 0 || (status = mdio(1, -1)) < 0 || status == 0xffff ||
        (status & 0x24) != 0x24) return 0;
    int a = mdio(9, -1), b = mdio(10, -1);
    if (a < 0 || b < 0 || a == 0xffff || b == 0xffff) return 0;
    if ((a << 2) & b & 0xc00) return 1024 | (((a << 2) & b & 0x800) ? 2 : 0);
    a = mdio(4, -1);
    b = mdio(5, -1);
    if (a < 0 || b < 0 || a == 0xffff || b == 0xffff) return 0;
    unsigned common = a & b;
    /* Internal bit 16 distinguishes 10-half from a disconnected cable. */
    return common & 256 ? 3 : common & 128 ? 1 : common & 64 ? 2 : common & 32 ? 65536 : 0;
}

static void poll_link(void)
{
    uint64_t now = bcm2712_cntpct();
    if (now < next_poll) return;
    next_poll = now + bcm2712_cntfrq() / 4;
    unsigned m = negotiate();
    if (mode == m) return;

    mode = m;
    put(NCFGR, CONFIG | (m & 1027));
    publish(speed, !m ? 0 : (m & 1024) ? 1000 : (m & 1) ? 100 : 10);
}

static void descriptor(struct desc *d, uint64_t address, uint32_t control)
{
    store(d->high, address >> 32);
    store(d->reserved, 0);
    store(d->ctl, control);
    store(d->addr, (uint32_t)address);
}

static int pi5_eth_init(void)
{
    publish(stage, 1);
    unsigned id = get(MID), caps = get(DCFG6);
    kprintf("[ETH] RP1 GEM MID=%08x DCFG6=%08x\n", id, caps);
    if (id == ~0u || ((id >> 16) & 0xfff) < 2 || !(caps & (1u << 23))) return 0;
    publish(stage, 2);
    if (!address()) return 0;
    publish(stage, 3);
    put(IDR, ~0u);
    put(NCR, get(NCR) | (1u << 10));
    if (!wait_bit(TSR, 8, 0)) return 0;
    put(NCR, 32);
    put(RSR, ~0u);
    put(TSR, ~0u);
    (void)get(ISR);
    put(USRIO, 1);
    put(NCFGR, CONFIG);
    put(NCR, MPE);
    publish(stage, 4);
    int phy = mdio(2, -1);
    if (phy == 0 || phy == 0xffff){phy_addr^=1;phy=mdio(2,-1);}
    if (phy <= 0 || phy == 0xffff) return 0;
    int bmcr = mdio(0, -1);
    if (bmcr < 0 || bmcr == 0xffff) return 0;
    if ((bmcr & 0x1c00) != 0x1000 && mdio(0, 0x1200) < 0) return 0;

    struct pool *p = pool_va;
    for (unsigned i = 0; i < NRX; ++i)
        descriptor(&p->rx[i], DMA(input) + i * STRIDE + (i == NRX-1 ? RX_WRAP : 0), 0);
    for (unsigned i = 0; i < NTX; ++i)
        descriptor(&p->tx[i], DMA(output) + i * STRIDE, TX_FREE | (i == NTX-1 ? TX_WRAP : 0));
    descriptor(&p->parked[0], DMA(input) | RX_READY | RX_WRAP, 0);
    descriptor(&p->parked[1], DMA(output), TX_FREE | TX_WRAP);
    fence();
    put(DMACFG, (1u << 30) | ((STRIDE / 64) << 16) | 0x710);
    put(RXHIGH, DMA(rx) >> 32);
    put(TXHIGH, DMA(tx) >> 32);
    put(RBQP, (uint32_t)DMA(rx));
    put(TBQP, (uint32_t)DMA(tx));
    for (unsigned q = 1; q < 8; q++) {
        if (!(caps & (1u << q))) continue;
        put(0x440 + 4 * (q-1), (uint32_t)DMA(parked[1]));
        put(0x480 + 4 * (q-1), (uint32_t)DMA(parked[0]));
    }
    for (unsigned i = 0; i < 8; i++) put(SA1 + 4*i, 0);
    put(SA1, mac[0] | mac[1] << 8 | mac[2] << 16 | (uint32_t)mac[3] << 24);
    put(SA1 + 4, mac[4] | mac[5] << 8);
    rx = tx = mode = 0;
    next_poll = 0;
    publish(speed, 0);
    poll_link();
    put(NCR, RUN);
    publish(stage, 5);
    return 1;
}


#if defined(D19) || defined(HW_MODEL)
/* Pi 5 B only. RP1 bank 1 pin 4 = ETH_RST_N. The SD bootloader may
 * leave the PHY in reset. Use atomic RIO aliases, never touch bank 0
 * (PiStorm). Sequence from AmiPi603 start.c, PWM from support_bcm2712.c
 * and fan_rp1.h, fork/emu68-pi5, MPL-2.0. */
static bool pi5b;
#ifdef P2_RP1
bool use_rp1_usb(void){return pi5b;}
#endif
static void p1_phy_reset(void){
    uintptr_t rio=BCM2712_RP1_SYS_RIO0_VA+0x4000;
    wr32le(rio+0x3000,16);
    wr32le(BCM2712_RP1_PADS_BANK0_VA+0x4014,0x50);
    wr32le(BCM2712_RP1_IO_BANK0_VA+0x4024,5);
    wr32le(rio+0x2004,16);
    fence();
    bcm2712_udelay(10000);
    wr32le(rio+0x2000,16);
    fence();
    bcm2712_udelay(20000);
}
static int p1_eth(void){
    if(!pi5b)return pi5_eth_init();
    p1_phy_reset();
    for(unsigned i=0;i<3;i++){
        phy_addr=1;
        if(pi5_eth_init())return 1;
        if(stage!=4 || i==2)break;
        bcm2712_udelay(20000);
    }
    return 0;
}
static void p1_fan(unsigned mc){
    static unsigned last;
    unsigned pct=!mc || mc>=70000 ? 100 : mc<=45000 ? 40 : 40+(mc-45000)*60/25000;
    if(!pi5b || last==pct)return;
    uintptr_t pwm=BCM2712_RP1_PWM1_VA;
    if(!last){
        wr32le(BCM2712_RP1_CLOCKS_VA+0x88,1);
        wr32le(BCM2712_RP1_CLOCKS_VA+0x8c,0);
        wr32le(BCM2712_RP1_CLOCKS_VA+0x84,0x840);
        wr32le(BCM2712_RP1_PADS_BANK0_VA+0x8030,0x54);
        wr32le(BCM2712_RP1_IO_BANK0_VA+0x805c,0);
        wr32le(pwm+0x44,0x109);
        wr32le(pwm+0x48,2078);
    }
    wr32le(pwm+0x50,(2078*pct+50)/100);
    wr32le(pwm,rd32le(pwm)|0x80000008u);
    fence();
    last=pct;
}
#endif
