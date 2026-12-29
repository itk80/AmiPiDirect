/* SPDX-License-Identifier: MPL-2.0 */
#include "bus.h"
#include "platform.h"
extern const uint8_t fpga[PS32_SIZE];
static uint32_t count, crc, active, aborted, stop_at;
static uint8_t bad[PS32_SIZE];

static void uart(const char *s)
{
    volatile uint32_t *reg = (void *)UART_PA;
    while (*s) {
        unsigned timeout=100000;
        while (reg[6] & 32) if(!--timeout)return;
        *reg = *s++;
    }
}
static int begin(void)
{
    if (active) return 0;
    active = 1;
    count = 0;
    crc = UINT32_MAX;
    return 1;
}
static int put(uint32_t word)
{
    if (!active || count == stop_at) return 0;
    for (int bit = 24; bit >= 0; bit -= 8)
        crc = crc_byte(crc, word >> bit);
    ++count;
    return 1;
}
static int finish(void)
{
    if (!active || count != 164173 || ~crc != 0x4e008553u) return 0;
    active = 0;
    return 1;
}
static void abort_stream(void) { active = 0; ++aborted; }

#ifdef CORE_2712
#include "memory.h"
int core_main(uintptr_t dt)
#else
int core_main(void)
#endif
{
    const struct sink mock = {begin, put, finish, abort_stream};
#ifdef CORE_2712
    if(!dt || dt>=0x40000000 || (dt&7) ||
       !board_memory((void*)dt,0x40000000-dt,*(volatile uint32_t*)0x400010))
        return 34;
    uart("AmiPi Core / BCM2712 experimental / AArch64\n");
#else
    uart("AmiPi Core / QEMU virt / AArch64\n");
#endif
#ifdef D12
    extern int relocate(void);
    int rc=relocate();
    if(rc)return rc;
    uart("PASS D12 packaged boot\n");
#endif
#ifdef CORE_DISPLAY
    extern int display_init(void);
    uart(display_init()?"Framebuffer ready\n":"No framebuffer\n");
#endif
    extern int el1_test(void);
    int status = el1_test();
    if (status) return status;
#ifdef CORE_DISPLAY
    uart("PASS EL1 GIC timer IRQ before MMU\n");
#else
    uart("PASS EL1 MMU translation, RO fault, physical timer IRQ\n");
#endif
    extern int bus_test(void);
    status = bus_test();
    if (status) return status;
    uart("PASS Bus 3 gate, BE, PAL, CIA, IPL, timeout, reset\n");
#ifdef DIRECT_GUEST
    extern int handoff_test(void);
    status=handoff_test();
    if (status) return status;
    uart("PASS Core 3 PPC handoff, vectors, RAM CRC, BootArea\n");
#endif
    if (active || count || aborted) return 1;
    if (configure_ps32(&mock, fpga, PS32_SIZE-1) != BAD_IMAGE ||
        configure_ps32(&mock, bad, sizeof bad) != BAD_IMAGE || active || aborted) return 2;
    stop_at = 17;
    if (configure_ps32(&mock, fpga, PS32_SIZE) != BUS_ERROR ||
        count != 17 || active || aborted != 1) return 3;
    stop_at = UINT32_MAX;
    if (configure_ps32(&mock, fpga, PS32_SIZE) != READY || active) return 4;
    uart("PASS AmiPi Bus mock: invalid images, abort, retry, 164173 words CRC32 4e008553\n");
#ifdef RP_CORE
    extern int rp_test(void);
    status=rp_test();
    if(status)return status;
    uart("PASS D13 model: PIO mailbox, RX DMA, 15 status, CIA, custom, faults\n");
#endif
#ifdef DIRECT_JIT
    uart("Entering PPC translator\n");
    __asm__ volatile("mrs x1,sctlr_el1; bic x1,x1,#1; msr sctlr_el1,x1; isb; br %0"::"r"(0x50000000ul):"memory","x1");
#endif
    return 0;
}

void *memset(void *dst, int value, __SIZE_TYPE__ len)
{
    unsigned char *p=dst;
    while (len--) *p++=value;
    return dst;
}
