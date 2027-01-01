/* SPDX-License-Identifier: MPL-2.0
 * CPU3 banked physical timer PPI. EL1 stays masked. No disk work here. */
#include "user_host.h"
#define W4_REG(a) (*(volatile uint32_t*)(HI+(a)))
static unsigned w4_irqs;
static void w4_arm(void){
    SET(cntp_tval_el0,GET(cntfrq_el0)/1000);
    SET(cntp_ctl_el0,1);
    asm volatile("isb");
}
static void w4_ack(void){
    uint32_t token=W4_REG(GICC_PA+12);
    unsigned id=__builtin_bswap32(token)&1023;
    if(id==30){
        w4_arm();
        w4_irqs++;
#ifdef W4_MODEL
        extern void test_irq(unsigned);
        test_irq(w4_irqs);
#endif
    }
    if(id<1020){
        asm volatile("dsb sy":::"memory");
        W4_REG(GICC_PA+16)=token;
    }
}
static void w4_run(int (*tick_fn)(void)){
    unsigned status=user_host_status();
    if((status&255)!=USER_LOADING && (status&255)!=USER_STOPPING)return;
    if(((status>>8)&255)!=USER_EMULATOR){
        user_host_held(tick_fn);
        return;
    }
#ifdef D58
    /* Disk submissions now execute locally, even for an EL0 busy loop. */
    __atomic_store_n(&q58.worker,0,__ATOMIC_RELEASE);
    service58(1);
#endif
    w4_irqs=0;
    volatile uint8_t *priority=(void*)(HI+GICD_PA+0x400+30);
    uint8_t old_priority=*priority;
    uint32_t mask=W4_REG(GICC_PA+4),ctrl=W4_REG(GICC_PA);
    uint32_t enabled=W4_REG(GICD_PA+0x100)&__builtin_bswap32(1u<<30);
    *priority=0x80;
    W4_REG(GICD_PA+0x100)=__builtin_bswap32(1u<<30);
    W4_REG(GICC_PA+4)=__builtin_bswap32(0xff);
    W4_REG(GICC_PA)=__builtin_bswap32(1);
    user_host_irq=w4_ack;
    w4_arm();
    user_host_held(tick_fn);
    SET(cntp_ctl_el0,0);
    asm volatile("isb");
    W4_REG(GICD_PA+0x180)=__builtin_bswap32(1u<<30);
    W4_REG(GICD_PA+0x280)=__builtin_bswap32(1u<<30);
    *priority=old_priority;
    W4_REG(GICC_PA+4)=mask;
    W4_REG(GICC_PA)=ctrl;
    if(enabled)W4_REG(GICD_PA+0x100)=enabled;
    asm volatile("dsb sy; isb":::"memory");
    user_host_irq=NULL;
#ifdef D58
    __atomic_store_n(&q58.worker,1,__ATOMIC_RELEASE);
#endif
}
