/* SPDX-License-Identifier: MPL-2.0
 * Adapted from fork/emu68-pi5/src/bcm2712/support_bcm2712.c and
 * bcm2712_rp1.h (local checkout 574d08af). LE polling, no MSI or GPIO. */
#define BCM2712_PA_TO_KVA(x) (x)
#define BCM2712_BCM2712_RESCAL_VA       BCM2712_PA_TO_KVA(0x1000119500ULL)
#define BCM2712_BCM2712_PCIE2_VA        BCM2712_PA_TO_KVA(0x1000120000ULL)
#define BCM2712_BCM2712_MIP0_PHYS       0x1000130000ULL
#define BCM2712_BCM2712_RESET_VA        BCM2712_PA_TO_KVA(0x1001504318ULL)
#define BCM2712_BCM2712_MBOX_VA         BCM2712_PA_TO_KVA(0x107C013880ULL)

/* RP1 PCIe2 Outbound Window (`0x1F_0000_0000`) */
#define BCM2712_RP1_WIN_CPU_PHYS        0x1F00000000ULL
#define BCM2712_RP1_BAR1_VA             BCM2712_PA_TO_KVA(0x1F00000000ULL)
#define BCM2712_RP1_BAR2_VA             BCM2712_PA_TO_KVA(0x1F00400000ULL)
#define BCM2712_RP1_BAR0_VA             BCM2712_PA_TO_KVA(0x1F00410000ULL)

#define BCM2712_RP1_SYSINFO_VA          (BCM2712_RP1_BAR1_VA + 0x000000ULL)
#define BCM2712_RP1_SYSCFG_VA           (BCM2712_RP1_BAR1_VA + 0x008000ULL)
#define BCM2712_RP1_CLOCKS_VA           (BCM2712_RP1_BAR1_VA + 0x018000ULL)
#define BCM2712_RP1_PWM1_VA             (BCM2712_RP1_BAR1_VA + 0x09C000ULL)
#define BCM2712_RP1_IO_BANK0_VA         (BCM2712_RP1_BAR1_VA + 0x0D0000ULL)
#define BCM2712_RP1_SYS_RIO0_VA         (BCM2712_RP1_BAR1_VA + 0x0E0000ULL)
#define BCM2712_RP1_PADS_BANK0_VA       (BCM2712_RP1_BAR1_VA + 0x0F0000ULL)
#define BCM2712_RP1_PIO0_FIFO_VA        (BCM2712_RP1_BAR1_VA + 0x178000ULL)
#define BCM2712_RP1_DMAC_VA             (BCM2712_RP1_BAR1_VA + 0x188000ULL)
#define BCM2712_RP1_FW_MBOX_VA          (BCM2712_RP1_BAR2_VA + 0x00FF00ULL)

#define BCM2712_RP1_C0_CHIP_ID          0x20001927u

/* RP1 Internal 64-bit AXI Addresses (seen by RP1 DW-AXI-DMAC Master) */
#define BCM2712_RP1_AXI_HOST_DRAM_BASE  0x1000000000ULL
#define BCM2712_RP1_AXI_RIO0_SYNC_IN    0xC0400E0008ULL
#define BCM2712_RP1_AXI_PIO0_TXF(sm)    (0xC040178000ULL + (uint64_t)(sm) * 4ULL)
#define BCM2712_RP1_AXI_PIO0_RXF(sm)    (0xC040178010ULL + (uint64_t)(sm) * 4ULL)
#define BCM2712_RP1_DREQ_PIO_RX(sm)     (0x39u + 2u * (uint32_t)(sm))

static inline void wr_fld_le(uintptr_t va, uint32_t mask, int shift, uint32_t val) {
    uint32_t r = rd32le(va);
    r = (r & ~mask) | ((val << shift) & mask);
    wr32le(va, r);
}

#define PCIE_CAP_REGS                           0x00ACu
#define PCIE_RC_CFG_VENDOR_REG1                 0x0188u
#define PCIE_RC_CFG_PRIV1_ID_VAL3               0x043Cu
#define PCIE_RC_CFG_PRIV1_LINK_CAP              0x04DCu
#define PCIE_RC_TL_VDM_CTL1                     0x0A0Cu
#define PCIE_RC_TL_VDM_CTL0                     0x0A20u
#define PCIE_RC_DL_MDIO_ADDR                    0x1100u
#define PCIE_RC_DL_MDIO_WR_DATA                 0x1104u
#define PCIE_RC_DL_MDIO_RD_DATA                 0x1108u
#define PCIE_RC_PL_PHY_CTL_15                   0x184Cu
#define PCIE_MISC_MISC_CTRL                     0x4008u
#define PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LO        0x400Cu
#define PCIE_MISC_CPU_2_PCIE_MEM_WIN0_HI        0x4010u
#define PCIE_MISC_RC_BAR1_CONFIG_LO             0x402Cu
#define PCIE_MISC_RC_BAR1_CONFIG_HI             0x4030u
#define PCIE_MISC_RC_BAR2_CONFIG_LO             0x4034u
#define PCIE_MISC_RC_BAR2_CONFIG_HI             0x4038u
#define PCIE_MISC_RC_BAR3_CONFIG_LO             0x403Cu
#define PCIE_MISC_RC_CONFIG_RETRY_TIMEOUT       0x405Cu
#define PCIE_MISC_PCIE_CTRL                     0x4064u
#define PCIE_MISC_PCIE_STATUS                   0x4068u
#define PCIE_MISC_REVISION                      0x406Cu
#define PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_LIMIT 0x4070u
#define PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_HI   0x4080u
#define PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LIMIT_HI  0x4084u
#define PCIE_MISC_CTRL_1                        0x40A0u
#define PCIE_MISC_UBUS_CTRL                     0x40A4u
#define PCIE_MISC_UBUS_TIMEOUT                  0x40A8u
#define PCIE_MISC_UBUS_BAR1_CONFIG_REMAP        0x40ACu
#define PCIE_MISC_UBUS_BAR1_CONFIG_REMAP_HI     0x40B0u
#define PCIE_MISC_UBUS_BAR2_CONFIG_REMAP        0x40B4u
#define PCIE_MISC_UBUS_BAR2_CONFIG_REMAP_HI     0x40B8u
#define PCIE_MISC_VDM_PRIORITY_TO_QOS_MAP_HI    0x4164u
#define PCIE_MISC_VDM_PRIORITY_TO_QOS_MAP_LO    0x4168u
#define PCIE_MISC_AXI_INTF_CTRL                 0x416Cu
#define PCIE_MISC_AXI_READ_ERROR_DATA           0x4170u
#define PCIE_MISC_HARD_DEBUG                    0x4304u
#define  PCIE_HARD_DEBUG_CLKREQ_MASK            (0x2u | 0x10000u | 0x100000u | 0x200000u)
#define  PCIE_HARD_DEBUG_SERDES_IDDQ            0x08000000u
#define PCIE_EXT_CFG_DATA                       0x8000u
#define PCIE_EXT_CFG_INDEX                      0x9000u

#define PCI_COMMAND                             0x04u
#define  PCI_COMMAND_MEMORY                     0x0002u
#define  PCI_COMMAND_MASTER                     0x0004u
#define  PCI_COMMAND_PARITY                     0x0040u
#define  PCI_COMMAND_SERR                       0x0100u
#define PCI_CACHE_LINE_SIZE                     0x0Cu
#define PCI_BASE_ADDRESS_0                      0x10u
#define PCI_BASE_ADDRESS_1                      0x14u
#define PCI_BASE_ADDRESS_2                      0x18u
#define PCI_SECONDARY_BUS                       0x19u
#define PCI_SUBORDINATE_BUS                     0x1Au
#define PCI_MEMORY_BASE                         0x20u
#define PCI_MEMORY_LIMIT                        0x22u
#define PCI_INTERRUPT_PIN                       0x3Du
#define PCI_BRIDGE_CONTROL                      0x3Eu
#define  PCI_BRIDGE_CTL_PARITY                  0x01u
#define PCI_EXP_LNKCAP                          0x0Cu
#define PCI_EXP_LNKSTA                          0x12u
#define PCI_EXP_RTCTL                           0x1Cu
#define  PCI_EXP_RTCTL_CRSSVE                   0x10u
#define PCI_EXP_LNKCTL2                         0x30u

static int bcm2712_rescal_deassert(void) {
    uint32_t start = rd32le(BCM2712_BCM2712_RESCAL_VA + 0x00u);
    wr32le(BCM2712_BCM2712_RESCAL_VA + 0x00u, start | 1u);
    (void)rd32le(BCM2712_BCM2712_RESCAL_VA + 0x00u);
    for (uint32_t i = 0; i < 2000u; i++) {
        if (rd32le(BCM2712_BCM2712_RESCAL_VA + 0x08u) & 1u) {
            uint32_t r = rd32le(BCM2712_BCM2712_RESCAL_VA + 0x00u);
            wr32le(BCM2712_BCM2712_RESCAL_VA + 0x00u, r & ~1u);
            return 0;
        }
        bcm2712_udelay(10);
    }
    return -1;
}

static void bcm2712_reset_line(uint32_t id, bool assert_rst) {
    const uintptr_t bank_va = BCM2712_BCM2712_RESET_VA + (uintptr_t)((id >> 5) * 0x18u);
    const uint32_t  bit     = (1u << (id & 31u));
    if (assert_rst) {
        wr32le(bank_va + 0x00u, bit);
        (void)rd32le(bank_va + 0x08u);
    } else {
        wr32le(bank_va + 0x04u, bit);
        (void)rd32le(bank_va + 0x08u);
        bcm2712_udelay(150);
    }
}

/* Keep D50 single-root code generation unchanged. */
#ifdef N1
static bool pcie_mdio_write(uintptr_t root,uint8_t port, uint8_t regad, uint16_t wrdata) {
    uint32_t pkt = ((uint32_t)port << 16) | (uint32_t)regad;
    wr32le(root + PCIE_RC_DL_MDIO_ADDR, pkt);
    (void)rd32le(root + PCIE_RC_DL_MDIO_ADDR);
    wr32le(root + PCIE_RC_DL_MDIO_WR_DATA, 0x80000000u | wrdata);
    for (int tries = 0; tries < 20; tries++) {
        if ((rd32le(root + PCIE_RC_DL_MDIO_WR_DATA) & 0x80000000u) == 0u) return true;
        bcm2712_udelay(10);
    }
    return false;
}

static bool pcie_pll_54mhz(uintptr_t root) {
    static const uint8_t  regs[7] = { 0x16,   0x17,   0x18,   0x19,   0x1B,   0x1C,   0x1E   };
    static const uint16_t vals[7] = { 0x50B9, 0xBDA1, 0x0094, 0x97B4, 0x5030, 0x5030, 0x0007 };
    if(!pcie_mdio_write(root,0, 0x1F, 0x1600))return false;
    for (int i = 0; i < 7; i++) if(!pcie_mdio_write(root,0, regs[i], vals[i]))return false;
    bcm2712_udelay(150);
    return true;
}
#else
static bool pcie2_mdio_write(uint8_t port, uint8_t regad, uint16_t wrdata) {
    uint32_t pkt = ((uint32_t)port << 16) | (uint32_t)regad;
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_DL_MDIO_ADDR, pkt);
    (void)rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_DL_MDIO_ADDR);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_DL_MDIO_WR_DATA, 0x80000000u | wrdata);
    for (int tries = 0; tries < 20; tries++) {
        if ((rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_DL_MDIO_WR_DATA) & 0x80000000u) == 0u) return true;
        bcm2712_udelay(10);
    }
    return false;
}

static bool pcie2_munge_pll_54mhz(void) {
    static const uint8_t  regs[7] = { 0x16,   0x17,   0x18,   0x19,   0x1B,   0x1C,   0x1E   };
    static const uint16_t vals[7] = { 0x50B9, 0xBDA1, 0x0094, 0x97B4, 0x5030, 0x5030, 0x0007 };
    if(!pcie2_mdio_write(0, 0x1F, 0x1600))return false;
    for (int i = 0; i < 7; i++) if(!pcie2_mdio_write(0, regs[i], vals[i]))return false;
    bcm2712_udelay(150);
    return true;
}
#endif

static uintptr_t pcie2_map_conf(uint32_t bus, uint32_t slot, uint32_t func) {
    if (bus == 0u) return (slot == 0u && func == 0u) ? BCM2712_BCM2712_PCIE2_VA : 0u;
    uint32_t idx = (bus << 20) | ((slot & 0x1Fu) << 15) | ((func & 0x7u) << 12);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_EXT_CFG_INDEX, idx);
    dmb();
    return BCM2712_BCM2712_PCIE2_VA + PCIE_EXT_CFG_DATA;
}

static bool pcie2_link_is_up(void) {
    return ((rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_PCIE_STATUS) & 0x30u) == 0x30u);
}

static int pcie_init(void) {
    if (pcie2_link_is_up()) {
        if (!(rd16le(BCM2712_BCM2712_PCIE2_VA+PCI_COMMAND)&PCI_COMMAND_MEMORY)) return -4;
        return 0;
    }
    /* Cold-boot BCM2712 PCIe2 -> RP1 without ever asserting PERST# (preserves RP1 SRAM firmware!) */
    bcm2712_reset_line(44u, false);
    if (bcm2712_rescal_deassert() != 0) {
        kprintf("[PCIe2] ERROR: RESCAL timeout!\n");
        return -1;
    }
    bcm2712_reset_line(44u, true);
    bcm2712_udelay(150);
    bcm2712_reset_line(44u, false);

    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_HARD_DEBUG, PCIE_HARD_DEBUG_SERDES_IDDQ, 27, 0);
    (void)rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_HARD_DEBUG);
    bcm2712_udelay(200);

#ifdef N1
    if(!pcie_pll_54mhz(BCM2712_BCM2712_PCIE2_VA))return -5;
#else
    if(!pcie2_munge_pll_54mhz())return -5;
#endif
    uint32_t phy15 = rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_PL_PHY_CTL_15);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_PL_PHY_CTL_15, (phy15 & ~0xFFu) | 0x12u);

    uint32_t misc = rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_MISC_CTRL);
    misc |= (1u << 12) | (1u << 13) | (1u << 10) | (1u << 7);
    misc  = (misc & ~0x00300000u) | (2u << 20);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_MISC_CTRL, misc);

    /* QoS / AXI chicken bits */
    uint32_t r = rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_AXI_INTF_CTRL);
    r = (r & ~(1u << 7)) | (1u << 13) | (1u << 12) | (1u << 11);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_AXI_INTF_CTRL, r);
    r = rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_AXI_INTF_CTRL);
    if ((r & (1u << 12)) == 0u) {
        wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_AXI_INTF_CTRL, (r & ~0x3Fu) | 15u);
    }
    r = rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CTRL_1);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CTRL_1, r & ~(1u << 5));
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CTRL_1, r |  (1u << 5));
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_VDM_PRIORITY_TO_QOS_MAP_LO, 0xBBAA9888u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_VDM_PRIORITY_TO_QOS_MAP_HI, 0xBBAA9888u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_TL_VDM_CTL1, 0u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_TL_VDM_CTL0,
           rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_TL_VDM_CTL0) | 0x70000u);

    /* Inbound DMA RC_BAR2: PCIe 0x10_0000_0000 -> CPU DRAM 0x00_0000_0000 (64 GB) */
    const uint64_t rc_bar2_offset = 0x1000000000ULL;
    const uint32_t size_enc_64gb  = 21u;
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_RC_BAR2_CONFIG_LO, (uint32_t)rc_bar2_offset | size_enc_64gb);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_RC_BAR2_CONFIG_HI, (uint32_t)(rc_bar2_offset >> 32));
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_UBUS_BAR2_CONFIG_REMAP,    0x00000001u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_UBUS_BAR2_CONFIG_REMAP_HI, 0x00000000u);
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_MISC_CTRL, 0xF8000000u, 27, size_enc_64gb);

    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_UBUS_CTRL,
           rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_UBUS_CTRL) | (1u << 13) | (1u << 19));
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_AXI_READ_ERROR_DATA, 0xFFFFFFFFu);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_UBUS_TIMEOUT, 0x0B2D0000u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_RC_CONFIG_RETRY_TIMEOUT, 0x0ABA0000u);

    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_RC_BAR3_CONFIG_LO, 0x1Fu, 0, 0u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_RC_BAR1_CONFIG_LO, 0xFFFFF000u | 0x1Cu);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_RC_BAR1_CONFIG_HI, 0x000000FFu);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_UBUS_BAR1_CONFIG_REMAP, (uint32_t)BCM2712_BCM2712_MIP0_PHYS | 1u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_UBUS_BAR1_CONFIG_REMAP_HI, (uint32_t)(BCM2712_BCM2712_MIP0_PHYS >> 32));

    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_CFG_PRIV1_LINK_CAP, 0xC00u, 10, 3u);
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_CFG_PRIV1_LINK_CAP, 0x00Fu, 0,  2u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_CAP_REGS + PCI_EXP_LNKCAP,
           (rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_CAP_REGS + PCI_EXP_LNKCAP) & ~0xFu) | 2u);
    wr16le(BCM2712_BCM2712_PCIE2_VA + PCIE_CAP_REGS + PCI_EXP_LNKCTL2,
           (rd16le(BCM2712_BCM2712_PCIE2_VA + PCIE_CAP_REGS + PCI_EXP_LNKCTL2) & ~0xFu) | 2u);
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_CFG_PRIV1_ID_VAL3, 0xFFFFFFu, 0, 0x060400u);

    /* Outbound Win 0: CPU 0x1F_0000_0000 -> PCIe 0x00_0000_0000 (4 GB) */
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LO, 0u);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_HI, 0u);
    uint64_t base_mb  = BCM2712_RP1_WIN_CPU_PHYS >> 20;
    uint64_t limit_mb = (BCM2712_RP1_WIN_CPU_PHYS + 0xFFFFFFFCULL - 1ULL) >> 20;
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_LIMIT, 0x0000FFF0u, 4,  (uint32_t)base_mb);
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_LIMIT, 0xFFF00000u, 20, (uint32_t)limit_mb);
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_HI,    0x000000FFu, 0,  (uint32_t)(base_mb >> 12));
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LIMIT_HI,   0x000000FFu, 0,  (uint32_t)(limit_mb >> 12));
    wr_fld_le(BCM2712_BCM2712_PCIE2_VA + PCIE_RC_CFG_VENDOR_REG1, 0xCu, 2, 0u);

    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_HARD_DEBUG,
           rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_HARD_DEBUG) & ~PCIE_HARD_DEBUG_CLKREQ_MASK);
    wr32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_PCIE_CTRL,
           (rd32le(BCM2712_BCM2712_PCIE2_VA + PCIE_MISC_PCIE_CTRL) & ~0x1u) | 0x4u);

    bcm2712_udelay(100000);
    for (int ms = 0; ms < 250 && !pcie2_link_is_up(); ms += 5) {
        bcm2712_udelay(5000);
    }
    if (!pcie2_link_is_up()) {
        kprintf("[PCIe2] ERROR: Cold-boot link DOWN!\n");
        return -2;
    }

    uintptr_t rc_cfg = pcie2_map_conf(0, 0, 0);
    wr8(rc_cfg + PCI_CACHE_LINE_SIZE, 16);
    wr8(rc_cfg + PCI_SECONDARY_BUS,   1);
    wr8(rc_cfg + PCI_SUBORDINATE_BUS, 1);
    wr16le(rc_cfg + PCI_MEMORY_BASE,  0x0000u);
    wr16le(rc_cfg + PCI_MEMORY_LIMIT, 0x00F0u);
    wr8(rc_cfg + PCI_BRIDGE_CONTROL,  PCI_BRIDGE_CTL_PARITY);
    wr8(rc_cfg + PCIE_CAP_REGS + PCI_EXP_RTCTL, PCI_EXP_RTCTL_CRSSVE);
    wr16le(rc_cfg + PCI_COMMAND,
           PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER | PCI_COMMAND_PARITY | PCI_COMMAND_SERR);
    dmb();

    uintptr_t ep_cfg = pcie2_map_conf(1, 0, 0);
    wr8(ep_cfg + PCI_CACHE_LINE_SIZE, 16);
    wr32le(ep_cfg + PCI_BASE_ADDRESS_0, 0x00410000u);
    wr32le(ep_cfg + PCI_BASE_ADDRESS_1, 0x00000000u);
    wr32le(ep_cfg + PCI_BASE_ADDRESS_2, 0x00400000u);
    if (rd8(ep_cfg + PCI_INTERRUPT_PIN) != 1u) wr8(ep_cfg + PCI_INTERRUPT_PIN, 1u);
    wr16le(ep_cfg + PCI_COMMAND,
           PCI_COMMAND_MEMORY | PCI_COMMAND_MASTER | PCI_COMMAND_PARITY | PCI_COMMAND_SERR);
    dsb();

    return 0;
}
static int rp_attach_hw(void){
    int rc=pcie_init();
    if(rc)return rc;
    uintptr_t root=pcie2_map_conf(0,0,0),ep=pcie2_map_conf(1,0,0);
    if((rd16le(root+PCI_COMMAND)&6)!=6 || (rd16le(ep+PCI_COMMAND)&6)!=6 ||
       (rd32le(ep+PCI_BASE_ADDRESS_1)&~15u) ||
       rd32le(root+PCIE_MISC_RC_BAR2_CONFIG_HI)!=16 ||
       (rd32le(root+PCIE_MISC_RC_BAR2_CONFIG_LO)&~31u) ||
       rd32le(root+PCIE_MISC_UBUS_BAR2_CONFIG_REMAP)!=1 ||
       rd32le(root+PCIE_MISC_UBUS_BAR2_CONFIG_REMAP_HI) ||
       !(rd32le(root+PCIE_MISC_RC_BAR2_CONFIG_LO)&31) ||
       (rd32le(root+PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_HI)&255)!=31 ||
       (rd32le(root+PCIE_MISC_CPU_2_PCIE_MEM_WIN0_BASE_LIMIT)&0xfff0) ||
       rd32le(root+PCIE_MISC_CPU_2_PCIE_MEM_WIN0_LO) ||
       rd32le(root+PCIE_MISC_CPU_2_PCIE_MEM_WIN0_HI))return -4;
    return rd32le(BCM2712_RP1_SYSINFO_VA)==BCM2712_RP1_C0_CHIP_ID?0:-3;
}
