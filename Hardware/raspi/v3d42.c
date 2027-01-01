/*
    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at http://mozilla.org/MPL/2.0/.

    PM reset release / ASB enable adapted from Random06457, src/device/pm.cpp,
    a4f74ff75963cf387fe5a42b6c6aeb2d67923c5f. The rest is an independent,
    single-owner hardware experiment. No Linux driver code is included.

    Copyright (c) 2022 Random06457
    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:
    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.
    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.
*/
/* Direct CM4 adaptation of AmigaPPC fork aef28b15 src/raspi/v3d.c.
 * After CPU0 completes boot properties, CPU1 owns the mailbox and V3D.
 * Synchronous, private, bounded arena below the first guest RAM bank. */
#include "config.h"
#include "hdmi_audio_yield.h"
#include <stdbool.h>
#include <stdint.h>
#include "v3d_encode.h"
#include "v3d_scene.h"
#include "v3d_job.h"
#include "../boards/rtg3d_v3d.h"
extern void arm_flush_cache(uintptr_t, uint32_t),arm_dcache_invalidate(uintptr_t,uint32_t);
extern void kprintf(const char *,...), *memset(void *,int,unsigned long);
extern void v42_error(const char *);
#define DIRECT_HI 0xffffff9000000000ull
static uintptr_t mmu_virt2phys(uintptr_t p){return p-DIRECT_HI;}

// Hardware facts, not Linux helpers. Sources and bit positions: Drivers/RTG/3D/V3D.md.
enum {
    HUB_IDENT0 = 0x008, HUB_IDENT1 = 0x00c, HUB_IDENT2 = 0x010, HUB_IDENT3 = 0x014,
    INT_STS = 0x050, INT_CLR = 0x058, INT_MSK_SET = 0x060,
    MMUC_CONTROL = 0x1000, MMU_CTL = 0x1200, MMU_PT_PA_BASE = 0x1204,
    MMU_ILLEGAL_ADDR = 0x1230, MMU_VIO_ADDR = 0x1234, MMU_VIO_ID = 0x122c, MMU_DEBUG_INFO = 0x1238,
    CTL_IDENT0 = 0x000, CTL_IDENT1 = 0x004, CTL_IDENT2 = 0x008,
    CTL_SLCACTL = 0x024, CTL_L2TCACTL = 0x030, CTL_L2TFLSTA = 0x034, CTL_L2TFLEND = 0x038,
    CLE_CT1CS = 0x104, CLE_CT1EA = 0x10c, CLE_CT1CA = 0x114, CLE_CT1RA = 0x11c,
    CLE_CT1LC = 0x124, CLE_CT1PC = 0x12c, CLE_RFC = 0x138, CLE_CT1QBA = 0x164, CLE_CT1QEA = 0x16c,
    CLE_CT0CS = 0x100, CLE_CT0EA = 0x108, CLE_CT0CA = 0x110, CLE_BFC = 0x134,
    CLE_CT0QTS = 0x15c, CLE_CT0QBA = 0x160, CLE_CT0QEA = 0x168, CLE_CT0QMA = 0x170, CLE_CT0QMS = 0x174,
    PTB_BPCA = 0x300, PTB_BPCS = 0x304, PTB_BPOA = 0x308, PTB_BPOS = 0x30c,
    ERR_STAT = 0xf20,
    PM_GRAFX = 0x10c, PM_V3DRSTN = 1u << 6, ASB_V3D_S_CTRL = 0x008, ASB_V3D_M_CTRL = 0x00c,
    ASB_REQ_STOP = 1, ASB_ACK = 2,
    MBOX_READ = 0x00, MBOX_PEEK = 0x10, MBOX_RX_STATUS = 0x18, MBOX_WRITE = 0x20, MBOX_TX_STATUS = 0x38,
    GET_CLOCK_STATE = 0x30001, SET_CLOCK_STATE = 0x38001, GET_CLOCK_RATE = 0x30002,
    GET_DOMAIN_STATE = 0x30030, SET_DOMAIN_STATE = 0x38030,
    V3D_CLOCK = 5, V3D_DOMAIN = 11,
    RCL_VA = 0x10000, TILE_VA = 0x11000, TARGET_VA = 0x21000,
    DRAW_VA = 0x30000, TSDA_VA = 0x40000, POOL_VA = 0x100000,
    GUARD_BYTES = 4096, TARGET_ALLOCATION = V3D_IMAGE_BYTES + 2 * GUARD_BYTES,
    MMIO_TIMEOUT_US = 100000, MAILBOX_TIMEOUT_US = 500000, RENDER_TIMEOUT_US = 1000000
};

#define V3D_HUB_PHYS UINT64_C(0xfec00000)
#define V3D_ASB_PHYS UINT64_C(0xfec11000)
#define V3D_PM_PHYS UINT64_C(0xfe100000)
#define V3D_MAP_BASE UINT64_C(0xffffff90fec00000)
#define V3D_CORE (V3D_MAP_BASE + 0x4000)
#define V3D_ASB (DIRECT_HI + V3D_ASB_PHYS)
#define V3D_PM (DIRECT_HI + V3D_PM_PHYS)
#define V3D_MAILBOX UINT64_C(0xffffff90fe00b880)
#define PM_PASSWORD UINT32_C(0x5a000000)
#define MMU_ERRORS ((1u << 27) | (1u << 20) | (1u << 12))
#define MMU_SETTINGS ((1u << 26) | (1u << 25) | (1u << 19) | (1u << 18) | \
                      (1u << 16) | (1u << 11) | (1u << 10) | 1u)

struct V3dExperiment {
    uint8_t* mailbox;
    uint8_t* page_table;
    uint8_t* scratch;
    uint8_t* rcl;
    uint8_t* tile;
    uint8_t* target;
    uint8_t* draw;
    uint8_t* tile_state;
    uint8_t* tile_pool;
    uint8_t* scene_draw;
    uint8_t* scene_target;
    uint8_t* scene_state;
    uint8_t* scene_pool;
    uint8_t* scene_texture;
    bool scene_ready;
    uint64_t pt_phys;
    uint64_t scratch_phys;
    uint64_t frequency;
    bool mapped;
    bool identified;
    bool mmu_ready;
    bool mailbox_poisoned;
    bool reset_failed;
};

// one owner, one allocation per boot, retained even on failure. No large .bss and no DMA use-after-free.
static struct V3dExperiment experiment;
/* CPU1 is the only writer. Dedicated page after SD request + 8 sectors.
 * Count only verified hardware completions, never submissions. */
struct Trace42 { unsigned version, clock, bins, renders, failed, rejected_domain; };
static volatile struct Trace42 *const trace42=(void*)(DIRECT_HI+0x68232000);

#define audioFlush arm_flush_cache
#define audioInvalidate arm_dcache_invalidate

static void barrier(void)
{
    __asm__ volatile("dsb sy" ::: "memory");
}

static uint64_t ticks(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, CNTPCT_EL0" : "=r"(value));
    return value;
}

static uint64_t deadline(unsigned us)
{
    return ticks() + (experiment.frequency * us + 999999) / 1000000;
}

static uint32_t readRegister(uintptr_t address)
{
    AUDIO_YIELD();
    uint32_t value = v3dLe32(*(volatile uint32_t*)address);
    barrier();
    return value;
}

static void writeRegister(uintptr_t address, uint32_t value)
{
    barrier();
    *(volatile uint32_t*)address = v3dLe32(value);
    barrier();
}

static int fail(const char* reason)
{
    v42_error(reason);
    return -1;
}

static int waitBits(uintptr_t address, uint32_t mask, uint32_t expected, const char* name)
{
    const uint64_t end = deadline(MMIO_TIMEOUT_US);
    do {
        uint32_t value = readRegister(address);
        if ((value & mask) == expected) {
            return 0;
        }
        if (ticks() >= end) {
            kprintf("[V3D] TIMEOUT %s value=%08x mask=%08x expected=%08x\n", name, value, mask, expected);
            return fail(name);
        }
    } while (1);
}


static int prepare(void){
    experiment.mailbox=(void*)(DIRECT_HI+0x00400000);
    return 0;
}
static int exchange4(uint8_t *buffer,unsigned bytes,uint64_t end)
{
    if (experiment.mailbox_poisoned) {
        return fail("mailbox-poisoned-reboot");
    }
    // Own buffer, exact response address, and never consume another user's queued response.
    if (!(readRegister(V3D_MAILBOX + MBOX_RX_STATUS) & (1u << 30))) {
        return fail("mailbox-not-idle");
    }
    audioFlush((uintptr_t)buffer, bytes); // DC CIVAC + DSB SY: firmware owns these cache lines now.
    const uint32_t request = (uint32_t)mmu_virt2phys((uintptr_t)buffer) | 0xc0000008u;
    while (readRegister(V3D_MAILBOX + MBOX_TX_STATUS) & (1u << 31)) {
        if (ticks() >= end) {
            return fail("mailbox-tx-timeout");
        }
    }
    writeRegister(V3D_MAILBOX + MBOX_WRITE, request);
    while (readRegister(V3D_MAILBOX + MBOX_RX_STATUS) & (1u << 30)) {
        if (ticks() >= end) {
            // retain both buffer AND mailbox reservation until reboot; a late reply is unsafe.
            experiment.mailbox_poisoned = true;
            return fail("mailbox-rx-timeout-reboot");
        }
    }
    if (readRegister(V3D_MAILBOX + MBOX_PEEK) != request) {
        experiment.mailbox_poisoned = true;
        return fail("mailbox-foreign-response-reboot");
    }
    (void)readRegister(V3D_MAILBOX + MBOX_READ);
    audioInvalidate((uintptr_t)buffer, bytes);
    return 0;
}

#include "monitor4.h"
/* CPU1 serializes VC requests with V3D after the CPU0 handoff.
 * Sample only on demand, even if several clients read the whole port. */
void cm4_monitor(uint32_t *mon)
{
    static uint64_t next;
    uint64_t now=ticks(),hz;
    if(now<next || experiment.mailbox_poisoned)return;
    __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(hz));
    next=now+hz/2;
    uint8_t *b=(void*)(DIRECT_HI+0x00400080);
    request4(b);
    if(!exchange4(b,MON4_SIZE,now+hz/50))publish4(b,mon);
}

static int property(uint32_t tag, uint32_t id, uint32_t argument, uint32_t* result)
{
    if(experiment.mailbox_poisoned)return fail("mailbox-poisoned-reboot");
    uint8_t* buffer = experiment.mailbox;
    memset(buffer, 0, 64);
    unsigned set_rate = tag == 0x38002;
    v3dStoreLe32(buffer, set_rate ? 36 : 32);
    v3dStoreLe32(buffer + 8, tag);
    v3dStoreLe32(buffer + 12, set_rate ? 12 : 8);
    if(set_rate) v3dStoreLe32(buffer + 16, 12);
    v3dStoreLe32(buffer + 20, id);
    v3dStoreLe32(buffer + 24, argument);
    if(exchange4(buffer,64,deadline(MAILBOX_TIMEOUT_US)))return -1;
    if (v3dLoadLe32(buffer + 4) != 0x80000000u || v3dLoadLe32(buffer + 8) != tag ||
        v3dLoadLe32(buffer + 16) != 0x80000008u || v3dLoadLe32(buffer + 20) != id) {
        kprintf("[V3D] MAILBOX bad tag=%08x status=%08x length=%08x id=%08x\n", tag,
                v3dLoadLe32(buffer + 4), v3dLoadLe32(buffer + 16), v3dLoadLe32(buffer + 20));
        if (tag==GET_DOMAIN_STATE || tag==SET_DOMAIN_STATE) {
            trace42->rejected_domain++;
            return -1; /* Optional probe. PM_GRAFX controls this domain on CM4. */
        }
        return fail("mailbox-rejected");
    }
    *result = v3dLoadLe32(buffer + 24);
    kprintf("[V3D] MBOX tag=%08x id=%u in=%08x out=%08x\n", tag, id, argument, *result);
    return 0;
}

static int clockState(unsigned enabled)
{
    uint32_t state;
    if (property(SET_CLOCK_STATE, V3D_CLOCK, enabled, &state) ||
        property(GET_CLOCK_STATE, V3D_CLOCK, 0, &state)) {
        return -1;
    }
    return (state & 3) == enabled ? 0 : fail("clock-state");
}

static int bridgeState(unsigned reg, bool stop)
{
    const uintptr_t address = V3D_ASB + reg;
    uint32_t value = readRegister(address) & 0x00ffffff;
    value = stop ? value | ASB_REQ_STOP : value & ~ASB_REQ_STOP;
    writeRegister(address, PM_PASSWORD | value);
    return waitBits(address, ASB_ACK, stop ? ASB_ACK : 0,
                    reg == ASB_V3D_S_CTRL ? "asb-slave" : "asb-master");
}

static int resetBlock(void)
{
    experiment.mmu_ready = false;
    experiment.scene_ready = false;
    experiment.identified = false;
    experiment.reset_failed = true;
    // Isolate only V3D; PM_GRAFX is read/modify/write, no HVS/HDMI or global domain power-off.
    if (bridgeState(ASB_V3D_S_CTRL, true) || bridgeState(ASB_V3D_M_CTRL, true) || clockState(0)) {
        return -1;
    }
    uint32_t graphics = readRegister(V3D_PM + PM_GRAFX) & 0x00ffffff;
    writeRegister(V3D_PM + PM_GRAFX, PM_PASSWORD | (graphics & ~PM_V3DRSTN));
    if (clockState(1)) {
        return -1;
    }
    // More than 32 cycles at any accepted clock >= 1 MHz; finite time-based delay.
    const uint64_t settle = deadline(100);
    while (ticks() < settle) {
        __asm__ volatile("yield");
    }
    if (clockState(0)) {
        return -1;
    }
    writeRegister(V3D_PM + PM_GRAFX, PM_PASSWORD | (graphics | PM_V3DRSTN));
    if (clockState(1) || bridgeState(ASB_V3D_M_CTRL, false) || bridgeState(ASB_V3D_S_CTRL, false)) {
        return -1;
    }
    if (!(readRegister(V3D_PM + PM_GRAFX) & PM_V3DRSTN)) {
        return fail("reset-not-released");
    }
#ifdef CM4_MESA
    /* Reapply after either owner resets the GPU. Respect the board limit.
     * Always read back as the firmware can constrain the requested rate. */
    unsigned maximum, actual;
    if (!property(0x30004, V3D_CLOCK, 0, &maximum) && maximum >= 1000000)
        (void)property(0x38002, V3D_CLOCK, maximum, &actual);
    if (property(GET_CLOCK_RATE, V3D_CLOCK, 0, &actual) || actual < 1000000)
        return fail("clock-readback");
    trace42->clock=actual;
#endif
    experiment.reset_failed = false;
    kprintf("[V3D] RESET released PM_GRAFX=%08x ASB_M=%08x ASB_S=%08x\n",
            readRegister(V3D_PM + PM_GRAFX), readRegister(V3D_ASB + ASB_V3D_M_CTRL),
            readRegister(V3D_ASB + ASB_V3D_S_CTRL));
    return 0;
}

static int identify(void)
{
    kprintf("[V3D] STEP 1 ident\n");
    experiment.identified = false;
    experiment.mmu_ready = false;
    experiment.scene_ready = false;
    if (prepare()) {
        return -1;
    }
    uint32_t state, rate;
    /*
        On the BCM2711 the device tree powers V3D from the power manager block (the graphics domain), not from a
        firmware domain, and this firmware rejects the domain request (seen on hardware: the reply does not carry
        the id). The request is tried and its failure is only logged; PM_GRAFX is shown before anything is touched.
    */
    if (property(GET_DOMAIN_STATE, V3D_DOMAIN, 0, &state) == 0 && state != 1) {
        (void)property(SET_DOMAIN_STATE, V3D_DOMAIN, 1, &state);
    }
    kprintf("[V3D] PM_GRAFX=%08x before reset\n", readRegister(V3D_PM + PM_GRAFX));
    if (clockState(1) || property(GET_CLOCK_RATE, V3D_CLOCK, 0, &rate) || rate < 1000000) {
        return fail("clock-rate");
    }
    kprintf("[V3D] POWER clock=5 rate=%u Hz; domain=11 optional, PM/ASB reset path\n", rate);
    if (resetBlock()) {
        return -1;
    }
    // Clock/reset/bridge checks precede hub/core access; firmware domain 11 is optional on this board.
    uint32_t hub0 = readRegister(V3D_MAP_BASE + HUB_IDENT0);
    uint32_t hub1 = readRegister(V3D_MAP_BASE + HUB_IDENT1);
    uint32_t hub2 = readRegister(V3D_MAP_BASE + HUB_IDENT2);
    uint32_t hub3 = readRegister(V3D_MAP_BASE + HUB_IDENT3);
    uint32_t core0 = readRegister(V3D_CORE + CTL_IDENT0);
    uint32_t core1 = readRegister(V3D_CORE + CTL_IDENT1);
    uint32_t core2 = readRegister(V3D_CORE + CTL_IDENT2);
    kprintf("[V3D] HUB IDENT0=%08x IDENT1=%08x IDENT2=%08x IDENT3=%08x\n", hub0, hub1, hub2, hub3);
    kprintf("[V3D] CORE IDENT0=%08x IDENT1=%08x IDENT2=%08x\n", core0, core1, core2);
    kprintf("[V3D] version=%u.%u revision=%u cores=%u MMU=%u slices=%u QPU/slice=%u\n",
            core0 >> 24, core1 & 15, (hub3 >> 8) & 255, (hub1 >> 8) & 15,
            (hub2 >> 8) & 1, (core1 >> 4) & 15, (core1 >> 8) & 15);
    // do not invent undocumented V3D 4.2 tile-buffer feature bit meanings from the VC4 PDF.
    kprintf("[V3D] tile-features CTL_IDENT2=%08x (raw); test=64x64 32bpp noMSAA\n", core2);
    if ((core0 >> 24) != 4 || (core1 & 15) != 2 || (hub1 & 15) != 4 ||
        ((hub1 >> 8) & 15) != 1 || !(hub2 & (1u << 8)) || (core0 & 0xffffff) != 0x443356) {
        return fail("not-v3d-4.2-single-core-mmu");
    }
    writeRegister(V3D_MAP_BASE + INT_MSK_SET, UINT32_MAX);
    writeRegister(V3D_CORE + INT_MSK_SET, UINT32_MAX);
    writeRegister(V3D_MAP_BASE + INT_CLR, UINT32_MAX);
    writeRegister(V3D_CORE + INT_CLR, UINT32_MAX);
    trace42->version = (core0 >> 24)*10 + (core1 & 15);
    if (!trace42->clock) trace42->clock = rate;
    experiment.identified = true;
    kprintf("[V3D] PASS ident\n");
    return 0;
}

static void status(void)
{
    kprintf("[V3D] STATUS hub_irq=%08x core_irq=%08x ERR_STAT=%08x RFC=%08x\n",
            readRegister(V3D_MAP_BASE + INT_STS), readRegister(V3D_CORE + INT_STS),
            readRegister(V3D_CORE + ERR_STAT), readRegister(V3D_CORE + CLE_RFC));
    kprintf("[V3D] CT0 CS=%08x CA=%08x EA=%08x BFC=%08x\n",
            readRegister(V3D_CORE + CLE_CT0CS), readRegister(V3D_CORE + CLE_CT0CA),
            readRegister(V3D_CORE + CLE_CT0EA), readRegister(V3D_CORE + CLE_BFC));
    kprintf("[V3D] POOL BPCA=%08x BPCS=%08x BPOA=%08x BPOS=%08x QMA=%08x QMS=%08x QTS=%08x\n",
            readRegister(V3D_CORE + PTB_BPCA), readRegister(V3D_CORE + PTB_BPCS),
            readRegister(V3D_CORE + PTB_BPOA), readRegister(V3D_CORE + PTB_BPOS),
            readRegister(V3D_CORE + CLE_CT0QMA), readRegister(V3D_CORE + CLE_CT0QMS),
            readRegister(V3D_CORE + CLE_CT0QTS));
    kprintf("[V3D] CT1 CS=%08x CA=%08x EA=%08x RA=%08x LC=%08x PC=%08x\n",
            readRegister(V3D_CORE + CLE_CT1CS), readRegister(V3D_CORE + CLE_CT1CA),
            readRegister(V3D_CORE + CLE_CT1EA), readRegister(V3D_CORE + CLE_CT1RA),
            readRegister(V3D_CORE + CLE_CT1LC), readRegister(V3D_CORE + CLE_CT1PC));
    kprintf("[V3D] MMU CTL=%08x PT=%08x MMUC=%08x VIO_ADDR=%08x VIO_ID=%08x DEBUG=%08x\n",
            readRegister(V3D_MAP_BASE + MMU_CTL), readRegister(V3D_MAP_BASE + MMU_PT_PA_BASE),
            readRegister(V3D_MAP_BASE + MMUC_CONTROL), readRegister(V3D_MAP_BASE + MMU_VIO_ADDR),
            readRegister(V3D_MAP_BASE + MMU_VIO_ID), readRegister(V3D_MAP_BASE + MMU_DEBUG_INFO));
}

static int errors(void)
{
    return (readRegister(V3D_MAP_BASE + INT_STS) & 0x38) ||
           (readRegister(V3D_MAP_BASE + MMU_CTL) & MMU_ERRORS) ||
           (readRegister(V3D_CORE + INT_STS) & 0x3c) ||
           // preserve hardware observation: bit 12 is set on idle/reset and on a passing clear job.
           (readRegister(V3D_CORE + ERR_STAT) & ~(1u << 12));
}


static int allocate(uint8_t** pointer, unsigned bytes)
{
#ifdef CM4_MESA
    static unsigned cursor=0x54000000;
    const unsigned limit=0x56c00000;
#else
    static unsigned cursor=0x00401000;
    const unsigned limit=0x04000000;
#endif
    if (*pointer) return 0;
    if (!bytes || bytes>limit-cursor) return fail("private-arena");
    *pointer=(void*)(DIRECT_HI+cursor);
    cursor+=(bytes+4095u)&~4095u;
    return 0;
}
static int physicalRange(uint8_t* pointer, unsigned bytes, uint64_t* base)
{
    *base = mmu_virt2phys((uintptr_t)pointer);
    if ((*base & 4095) || *base >= (UINT64_C(1) << 36) - bytes) {
        return fail("physical-range");
    }
    for (unsigned offset = 0; offset < bytes; offset += V3D_PAGE_BYTES) {
        if (mmu_virt2phys((uintptr_t)pointer + offset) != *base + offset) {
            return fail("physical-not-contiguous");
        }
    }
    return 0;
}

static int mapGpu(uint8_t* pointer, unsigned bytes, uint32_t gpu_va, int writable)
{
    for (unsigned offset = 0; offset < bytes; offset += V3D_PAGE_BYTES) {
        uint64_t physical = mmu_virt2phys((uintptr_t)pointer + offset);
        if (v3dEncodePte(experiment.page_table + ((gpu_va + offset) >> 12) * 4, physical, writable)) {
            return fail("pte-address");
        }
    }
    kprintf("[V3D] BUFFER VA=%08x PA=%08x%08x bytes=%u %s\n", gpu_va,
            (uint32_t)(mmu_virt2phys((uintptr_t)pointer) >> 32),
            (uint32_t)mmu_virt2phys((uintptr_t)pointer), bytes, writable ? "RW" : "RO");
    return 0;
}

static int programMmu(void)
{
    writeRegister(V3D_MAP_BASE + INT_CLR, UINT32_MAX);
    writeRegister(V3D_CORE + INT_CLR, UINT32_MAX);
    audioFlush((uintptr_t)experiment.page_table, V3D_PT_BYTES);
    audioFlush((uintptr_t)experiment.scratch, V3D_PAGE_BYTES);
    writeRegister(V3D_MAP_BASE + MMU_PT_PA_BASE, (uint32_t)(experiment.pt_phys >> 12));
    writeRegister(V3D_MAP_BASE + MMU_ILLEGAL_ADDR, (uint32_t)(experiment.scratch_phys >> 12) | (1u << 31));
    writeRegister(V3D_MAP_BASE + MMU_CTL, MMU_SETTINGS);
    writeRegister(V3D_MAP_BASE + MMUC_CONTROL, 1);
    if (waitBits(V3D_MAP_BASE + MMU_CTL, 1u << 7, 0, "mmu-preflush")) {
        return -1;
    }
    writeRegister(V3D_MAP_BASE + MMU_CTL, MMU_SETTINGS | (1u << 2));
    writeRegister(V3D_MAP_BASE + MMUC_CONTROL, 3);
    if (waitBits(V3D_MAP_BASE + MMU_CTL, 1u << 7, 0, "mmu-tlb") ||
        waitBits(V3D_MAP_BASE + MMUC_CONTROL, 1u << 2, 0, "mmuc-flush")) {
        return -1;
    }
    if (readRegister(V3D_MAP_BASE + MMU_PT_PA_BASE) != (uint32_t)(experiment.pt_phys >> 12) ||
        !(readRegister(V3D_MAP_BASE + MMU_CTL) & 1) ||
        !(readRegister(V3D_MAP_BASE + MMUC_CONTROL) & 1) || errors()) {
        return fail("mmu-readback");
    }
    experiment.mmu_ready = true;
    return 0;
}

static void recover(void)
{
    status();
    kprintf("[V3D] RECOVER resetting V3D; allocations retained\n");
    if (resetBlock()) {
        fail("recovery-failed-reboot");
        return;
    }
    // Step 1 will validate identification again; no automatic replay of any job.
    kprintf("[V3D] RECOVER reset complete; repeat 1,2,then failed step (or 0)\n");
}

static int setupMmu(void)
{
    kprintf("[V3D] STEP 2 mmu\n");
    if (!experiment.identified || experiment.reset_failed) {
        return fail("run-ident-first");
    }
    experiment.mmu_ready = false;
    experiment.scene_ready = false;
    if (allocate(&experiment.page_table, V3D_PT_BYTES) || allocate(&experiment.scratch, V3D_PAGE_BYTES)) {
        return -1;
    }
    if (physicalRange(experiment.page_table, V3D_PT_BYTES, &experiment.pt_phys) ||
        physicalRange(experiment.scratch, V3D_PAGE_BYTES, &experiment.scratch_phys)) {
        return -1;
    }
    // No commands are outstanding. Invalidate previous translations before rebuilding the table.
    writeRegister(V3D_MAP_BASE + MMU_CTL, 0);
    memset(experiment.page_table, 0, V3D_PT_BYTES);
    memset(experiment.scratch, 0, V3D_PAGE_BYTES);
    kprintf("[V3D] PT PA=%08x%08x bytes=%u scratch=%08x%08x\n",
            (uint32_t)(experiment.pt_phys >> 32), (uint32_t)experiment.pt_phys, V3D_PT_BYTES,
            (uint32_t)(experiment.scratch_phys >> 32), (uint32_t)experiment.scratch_phys);
    if (programMmu()) {
        recover();
        return -1;
    }
    status();
    kprintf("[V3D] PASS mmu\n");
    return 0;
}

static int prepareTriangleJob(void)
{
    writeRegister(V3D_CORE + CTL_L2TFLSTA, 0);
    writeRegister(V3D_CORE + CTL_L2TFLEND, UINT32_MAX);
    if (waitBits(V3D_CORE + CTL_L2TCACTL, 1, 0, "triangle-l2t-before")) {
        return -1;
    }
    writeRegister(V3D_CORE + CTL_L2TCACTL, 1);
    writeRegister(V3D_CORE + CTL_SLCACTL, 0x0f0f0f0f);
    if (waitBits(V3D_CORE + CTL_L2TCACTL, 1, 0, "triangle-l2t-flush")) {
        return -1;
    }
    writeRegister(V3D_MAP_BASE + INT_CLR, UINT32_MAX);
    writeRegister(V3D_CORE + INT_CLR, UINT32_MAX);
    return ((readRegister(V3D_CORE + INT_STS) & 3) || errors()) ? fail("triangle-stale-status") : 0;
}

static int waitTriangleJob(int binning, uint32_t previous_count)
{
    const uint32_t done = binning ? 2 : 1;
    const uint64_t end = deadline(RENDER_TIMEOUT_US);
    for (;;) {
        uint32_t irq = readRegister(V3D_CORE + INT_STS);
        if (irq & 4) {
            return fail("bin-out-of-memory"); // no dynamic overflow refill; stage2 has 64 KiB, stage3 has 2 MiB.
        }
        if (errors()) {
            return fail(binning ? "bin-error" : "triangle-render-error");
        }
        if (irq & done) {
            uint32_t count = readRegister(V3D_CORE + (binning ? CLE_BFC : CLE_RFC)) & 255;
            if (count != ((previous_count + 1) & 255))
                return fail(binning ? "bin-completion" : "triangle-render-completion");
            if (binning) trace42->bins++;
            else trace42->renders++;
            return 0;
        }
        if (ticks() >= end) {
            return fail(binning ? "bin-timeout" : "triangle-render-timeout");
        }
    }
}


struct V3dGuestIo v3d_guest_io;

#include "v3d_direct.h"
static uint64_t directPhysical(uintptr_t pointer) { return mmu_virt2phys(pointer); }
static int directTlb(void)
{
    audioFlush((uintptr_t)experiment.page_table + (V3D_DIRECT_VA/4096)*4,
                    v3d_guest_io.direct_count*4);
    if (waitBits(V3D_MAP_BASE + MMU_CTL, 1u << 7, 0, "direct-preflush")) { return -1; }
    writeRegister(V3D_MAP_BASE + MMU_CTL, MMU_SETTINGS | (1u << 2));
    writeRegister(V3D_MAP_BASE + MMUC_CONTROL, 3);
    return waitBits(V3D_MAP_BASE + MMU_CTL, 1u << 7, 0, "direct-tlb") ||
           waitBits(V3D_MAP_BASE + MMUC_CONTROL, 1u << 2, 0, "direct-mmuc");
}

static void guestColorCache(int invalidate)
{
    uintptr_t address = (uintptr_t)v3d_guest_io.arena + G_COLOR +
                        v3d_guest_io.color_y * v3d_guest_io.color_pitch +
                        v3d_guest_io.color_x * v3d_guest_io.color_bpp;
    unsigned rows = v3d_guest_io.color_h;
    unsigned bytes = v3d_guest_io.color_w * v3d_guest_io.color_bpp;
    // Full native rows are contiguous; avoid one DSB pair per scanline for fullscreen jobs.
    if (!v3d_guest_io.color_x && bytes == v3d_guest_io.color_pitch) {
        bytes *= rows;
        rows = 1;
    }
    for (unsigned row = 0; row < rows; row++) {
        if (invalidate) { audioInvalidate(address, bytes); }
        else { audioFlush(address, bytes); }
        address += v3d_guest_io.color_pitch;
    }
}

static void guestDepthCache(uintptr_t address, unsigned bytes, int clean)
{
    if (clean) { audioFlush(address, bytes); }
    else { audioInvalidate(address, bytes); }
}

#ifdef CM4_MESA
/* For the user host (aarch64/user_host.c): the GPU as after power-on, its registers mapped. The backend below
   resets it again at its first call after a program of the host and makes its own set-up anew. */
int raspi_v3d_reset(void)
{
    __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(experiment.frequency));
    if (*(volatile unsigned *)(DIRECT_HI+0x6823003c)!=0x01000000) return -1;
    __asm__ volatile("dmb ish":::"memory");
    if (prepare() || resetBlock())
        return -1;
    /* The host polls: no interrupt of the GPU may reach the Pi (seen: the PPC got no turn after the first job) */
    writeRegister(V3D_MAP_BASE + INT_MSK_SET, UINT32_MAX);
    writeRegister(V3D_CORE + INT_MSK_SET, UINT32_MAX);
    return 0;
}

#endif
void v3dGuestService(void)
{
    unsigned expected = 1;
    if (!__atomic_compare_exchange_n(&v3d_guest_io.request, &expected, 2, 0,
                                      __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) { return; }
    unsigned result = RTG3D_GPU_ERROR, direct_mapped = 0;
    v3d_guest_io.bin_ticks = v3d_guest_io.render_ticks = 0;
#ifdef CM4_MESA
    {   /* One user of the GPU at a time (see user_host.c). While a program of the host has it, a batch is dropped:
           nothing goes to the GPU. The set-up (op 1) is refused, the caller has no backend then. */
        extern volatile int user_gpu_taken, user_gpu_other, user_gpu_lost;

        __atomic_store_n(&user_gpu_other, 1, __ATOMIC_SEQ_CST);
        if (__atomic_load_n(&user_gpu_taken, __ATOMIC_SEQ_CST)) {
            if (v3d_guest_io.op != 1) result = RTG3D_OK;
            goto done;
        }
        if (__atomic_exchange_n(&user_gpu_lost, 0, __ATOMIC_SEQ_CST)) {
            experiment.mmu_ready = false;       /* the calls below program the GPU's memory tables again */
            if (resetBlock()) goto done;
            kprintf("[V3D] reset after a program of the user host\n");
        }
    }
#endif
    if (__atomic_load_n(&v3d_guest_io.abandoned, __ATOMIC_ACQUIRE)) { goto done; }
    __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(experiment.frequency));
    v3d_guest_io.frequency = experiment.frequency;
    if (v3d_guest_io.op == 1) {
        if (!experiment.frequency || identify() || setupMmu()) { goto done; }
        if (allocate(&v3d_guest_io.arena, V3D_GUEST_BYTES) ||
            allocate(&v3d_guest_io.cpu, (v3d_guest_io.cpu_bytes + 4095) & ~4095u)) {
            result = RTG3D_NO_MEMORY;
            goto done;
        }
        memset(v3d_guest_io.arena, 0, V3D_GUEST_BYTES);
        audioFlush((uintptr_t)v3d_guest_io.arena, V3D_GUEST_BYTES);
        if (mapGpu(v3d_guest_io.arena, V3D_GUEST_BYTES, V3D_GUEST_VA, 1) || programMmu()) { goto fault; }
        kprintf("[V3D] BACKEND ready owner=CPU1 private_arena=%u depth=D32F\n", V3D_GUEST_BYTES);
    } else if (v3d_guest_io.op == 4) {
        v3dStencilIo(&v3d_guest_io, guestDepthCache);
    } else if (v3d_guest_io.op == 3) {
        v3dClearDepth(&v3d_guest_io, guestDepthCache);
    } else {
        if (!experiment.mmu_ready) {
            if (identify() || programMmu()) { goto fault; }
        }
        uint8_t* a = v3d_guest_io.arena;
        if (v3d_guest_io.direct_count) {
            if (__atomic_load_n(&v3d_guest_io.abandoned, __ATOMIC_ACQUIRE)) { goto done; }
            if (v3dDirectPtes(experiment.page_table, &v3d_guest_io, directPhysical, 1)) { goto fault; }
            direct_mapped = 1;
            if (directTlb()) { goto fault; }
            v3dDirectCache(&v3d_guest_io, guestDepthCache, 1);
        } else { guestColorCache(0); }
        // CPU clear fences already cleaned their depth writes. Never clean stale ARM lines over GPU Z.
        audioFlush((uintptr_t)a + G_BCL, v3d_guest_io.bcl_bytes);
        audioFlush((uintptr_t)a + G_RCL, v3d_guest_io.rcl_bytes);
        audioFlush((uintptr_t)a + G_TILE, 128);
        if (v3d_guest_io.code_dirty) {
            audioFlush((uintptr_t)a + G_CODE, G_CODE_BYTES);
            audioFlush((uintptr_t)a + G_FOG_CODE, G_FOG_CODE_BYTES);
            audioFlush((uintptr_t)a + G_MT_VS, 4096);
        }
        else { audioFlush((uintptr_t)a + G_UNIFORM, 128); }
        if (v3d_guest_io.fog_used) { audioFlush((uintptr_t)a + G_FOG_UNIFORM, v3d_guest_io.draws * 128); }
        if (v3d_guest_io.factor_used) {
            audioFlush((uintptr_t)a + G_FACTOR_VERTEX, v3d_guest_io.vertices * 56);
        }
        if (v3d_guest_io.mt_used) {
            audioFlush((uintptr_t)a + G_MT_CODE, v3d_guest_io.mt_code_bytes);
            audioFlush((uintptr_t)a + G_MT_UNIFORM, v3d_guest_io.draws * 128);
            audioFlush((uintptr_t)a + G_MT_VERTEX, v3d_guest_io.vertices * 52);
        }
        audioFlush((uintptr_t)a + G_RECORD, v3d_guest_io.draws * 256);
        audioFlush((uintptr_t)a + G_VERTEX, v3d_guest_io.vertices * 40);
        if (v3d_guest_io.texture_dirty) {
            audioFlush((uintptr_t)a + G_TEXTURE + v3d_guest_io.texture_start, v3d_guest_io.texture_bytes);
        }
        if (__atomic_load_n(&v3d_guest_io.abandoned, __ATOMIC_ACQUIRE)) { goto fault; }
        if (prepareTriangleJob()) { goto fault; }
        if (v3d_guest_io.bcl_bytes) {
            unsigned bfc = readRegister(V3D_CORE + CLE_BFC) & 255;
            writeRegister(V3D_CORE + PTB_BPOA, 0);
            writeRegister(V3D_CORE + PTB_BPOS, 0);
            writeRegister(V3D_CORE + CLE_CT0QMA, V3D_GUEST_VA + G_POOL);
            writeRegister(V3D_CORE + CLE_CT0QMS, 2 * 1024 * 1024);
            writeRegister(V3D_CORE + CLE_CT0QTS, (V3D_GUEST_VA + G_TSDA) | 2);
            uint64_t start = ticks();
            writeRegister(V3D_CORE + CLE_CT0QBA, V3D_GUEST_VA + G_BCL);
            writeRegister(V3D_CORE + CLE_CT0QEA, V3D_GUEST_VA + G_BCL + v3d_guest_io.bcl_bytes);
            if (waitTriangleJob(1, bfc)) { goto fault; }
            v3d_guest_io.bin_ticks = ticks() - start;
            if (prepareTriangleJob()) { goto fault; }
        }
        if (__atomic_load_n(&v3d_guest_io.abandoned, __ATOMIC_ACQUIRE)) { goto fault; }
        unsigned rfc = readRegister(V3D_CORE + CLE_RFC) & 255;
        uint64_t start = ticks();
        writeRegister(V3D_CORE + CLE_CT1QBA, V3D_GUEST_VA + G_RCL);
        writeRegister(V3D_CORE + CLE_CT1QEA, V3D_GUEST_VA + G_RCL + v3d_guest_io.rcl_bytes);
        if (waitTriangleJob(0, rfc)) { goto fault; }
        v3d_guest_io.render_ticks = ticks() - start;
        if (direct_mapped) {
            v3dDirectCache(&v3d_guest_io, guestDepthCache, 0);
            v3dDirectPtes(experiment.page_table, &v3d_guest_io, directPhysical, 0);
            direct_mapped = 0;
            if (directTlb()) { goto fault; }
        } else { guestColorCache(1); }
    }
    result = RTG3D_OK;
    goto done;
fault:
    recover();
    if (direct_mapped) {
        // Reset stops CT0/CT1 before removing the lease. Never replay a failed direct draw.
        v3dDirectCache(&v3d_guest_io, guestDepthCache, 0);
        v3dDirectPtes(experiment.page_table, &v3d_guest_io, directPhysical, 0);
        audioFlush((uintptr_t)experiment.page_table + (V3D_DIRECT_VA/4096)*4,
                        v3d_guest_io.direct_count*4);
    }
    experiment.mmu_ready = false;
done:
#ifdef CM4_MESA
    {
        extern volatile int user_gpu_other;
        __atomic_store_n(&user_gpu_other, 0, __ATOMIC_SEQ_CST);
    }
#endif
    if (result != RTG3D_OK) trace42->failed++;
    v3d_guest_io.result = result;
    __atomic_store_n(&v3d_guest_io.request, 3, __ATOMIC_RELEASE);
}
