/* SPDX-License-Identifier: MPL-2.0
 * N1: external BCM2712 PCIe1 only, polling, no RP1 reset or MSI.
 * Register definitions/PLL from ../net/pcie.inc. See README for provenance. */
#ifdef CM5_DATA
#pragma GCC push_options
#pragma GCC optimize ("Os")
#endif
#define RC1 0x1000110000ull
#define WIN1 0x1b00000000ull
#define BAR1 (WIN1+0x1000000)
#define DMA1 0x1000000000ull
static unsigned bar_bytes1;
#define BAR_BYTES1 bar_bytes1
#include "read.inc"
#define R1N(off) IO(RC1+(off))
static int link1(void){
    if((R1N(PCIE_MISC_PCIE_STATUS)&0x30)!=0x30){
        bcm2712_reset_line(43,true);
        bcm2712_udelay(150);
        bcm2712_reset_line(43,false);
        R1N(PCIE_MISC_PCIE_CTRL)&=~4u;
        R1N(PCIE_MISC_HARD_DEBUG)&=~PCIE_HARD_DEBUG_SERDES_IDDQ;
        bcm2712_udelay(200);
        if(!pcie_pll_54mhz(RC1)){report("N1 PLL FAIL");return 0;}
        wr_fld_le(RC1+PCIE_RC_PL_PHY_CTL_15,255,0,0x12);
        wr_fld_le(RC1+PCIE_RC_CFG_PRIV1_LINK_CAP,15,0,2);
        wr_fld_le(RC1+PCIE_CAP_REGS+PCI_EXP_LNKCAP,15,0,2);
        uintptr_t ctl=RC1+PCIE_CAP_REGS+PCI_EXP_LNKCTL2;
        wr16le(ctl,(rd16le(ctl)&~15u)|2);
        R1N(PCIE_MISC_HARD_DEBUG)&=~PCIE_HARD_DEBUG_CLKREQ_MASK;
        bcm2712_udelay(100000);
        R1N(PCIE_MISC_PCIE_CTRL)=(R1N(PCIE_MISC_PCIE_CTRL)&~1u)|4;
        bcm2712_udelay(100000);
        for(unsigned i=0;i<100 && (R1N(PCIE_MISC_PCIE_STATUS)&0x30)!=0x30;i++)
            bcm2712_udelay(5000);
    }
    metric1("N1 LINK",R1N(PCIE_MISC_PCIE_STATUS));
    if((R1N(PCIE_MISC_PCIE_STATUS)&0x30)!=0x30)return 0;
    metric1("N1 SPEED",rd16le(RC1+PCIE_CAP_REGS+PCI_EXP_LNKSTA));
    wr8(RC1+PCI_SECONDARY_BUS,1);wr8(RC1+PCI_SUBORDINATE_BUS,1);
    R1N(PCIE_EXT_CFG_INDEX)=1u<<20;
    fence();
    return 1;
}
#ifdef CM5_DATA
static unsigned data_probe_stage;
#endif
static void n1_probe(void){
#ifdef CM5_DATA
    report("CM5 NVME PROBE");
    data_probe_stage=1;
#elif defined(N3)
    report("N3 PCI1");
#elif defined(N2_WRITE)
    report("N2 PCI1");
#else
    report("N1 PCI1 RO");
#endif
    if(!link1())return;
    uintptr_t ep=RC1+PCIE_EXT_CFG_DATA;
    unsigned id=IO(ep),cls=IO(ep+8)>>8;
    metric1("N1 ID",id);metric1("N1 CLASS",cls);
    if(!id || id==~0u || cls!=0x010802)return;
#ifdef CM5_DATA
    data_probe_stage=2;
#endif
    wr16le(ep+PCI_COMMAND,0x400);
    unsigned type=IO(ep+16)&15;
    if((type&7)!=4){report("N1 BAR TYPE");return;}
    IO(ep+16)=~0u;IO(ep+20)=~0u;
    unsigned mask=IO(ep+16)&~15u,high=IO(ep+20);
    bar_bytes1=0u-mask;
    metric1("N1 BAR",bar_bytes1);
    IO(ep+16)=0x1000000;IO(ep+20)=0;
    if(high!=~0u || bar_bytes1<8192 || bar_bytes1>0x1000000 ||
       (bar_bytes1&(bar_bytes1-1)) || (IO(ep+16)&~15u)!=0x1000000 || IO(ep+20))return;
    /* CPU 1b01000000..1b01ffffff -> PCI 01000000..01ffffff */
    R1N(PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LO)=0x1000000;
    R1N(PCIE_MISC_CPU_2_PCIE_MEM_WIN0_HI)=0;
    R1N(PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_LIMIT)=(31u<<20)|(16u<<4);
    R1N(PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_HI)=27;
    R1N(PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LIMIT_HI)=27;
    wr16le(RC1+PCI_MEMORY_BASE,0x0100);wr16le(RC1+PCI_MEMORY_LIMIT,0x01f0);
    /* 4 MiB inbound window, covers the noncacheable .dma pool at 2-4 MiB. */
    R1N(PCIE_MISC_MISC_CTRL)=(R1N(PCIE_MISC_MISC_CTRL)&~0xf8300000u)|
                              (7u<<27)|(2u<<20)|0x3480u;
    R1N(PCIE_MISC_RC_BAR1_CONFIG_LO)=0;
    R1N(PCIE_MISC_RC_BAR3_CONFIG_LO)=0;
    R1N(PCIE_MISC_RC_BAR2_CONFIG_LO)=7;
    R1N(PCIE_MISC_RC_BAR2_CONFIG_HI)=16;
    R1N(PCIE_MISC_UBUS_BAR2_CONFIG_REMAP)=1;
    R1N(PCIE_MISC_UBUS_BAR2_CONFIG_REMAP_HI)=0;
    R1N(PCIE_MISC_UBUS_CTRL)|=(1u<<13)|(1u<<19);
    R1N(PCIE_MISC_AXI_READ_ERROR_DATA)=~0u;
    wr_fld_le(RC1+PCIE_RC_CFG_VENDOR_REG1,12,2,0);
    wr16le(RC1+PCI_COMMAND,6);
    wr16le(ep+PCI_COMMAND,0x402);
    fence();
    if((rd16le(ep+PCI_COMMAND)&6)!=2)return;
    IO(BAR1+20)=0;
    if(!ready1(0)){wr16le(ep+PCI_COMMAND,0x400);return;}
    wr16le(ep+PCI_COMMAND,0x406);
    fence();
    int ok=probe1();
#ifdef CM5_DATA
    data_probe_stage=ok?DATA_READY:3;
    if(ok){report("CM5 NVME DATA RW");return;}
    report("NVME DATA REJECTED");
#endif
#ifdef N3
    if(ok){report("N3 MEDIA READY");return;}
#endif
    IO(BAR1+20)=0;
    int stopped=ready1(0);
    wr16le(ep+PCI_COMMAND,0x400);
    fence();
#ifdef N2_WRITE
    report(ok && stopped && !(rd16le(ep+PCI_COMMAND)&6)?"N2 PASS":"N2 FAIL");
#else
    report(ok && stopped && !(rd16le(ep+PCI_COMMAND)&6)?"N1 RO PASS":"N1 RO FAIL");
#endif
}
#ifdef CM5_DATA
#pragma GCC pop_options
#endif
