/* SPDX-License-Identifier: MPL-2.0
 * Raw AArch64 at 0x80000 on BCM2712, relocated by 1 GiB on QEMU virt.
 * Never enter with a live translation regime or an unexpected load address. */
.section .text.start,"ax"
.global _start
_start:
#ifdef CM5_BOOT
    b boot
    .long 0
    .quad 0x80000,0x200000,2,0,0,0
    .long 0x644d5241,0
boot:
#endif
    msr daifset,#15
#ifdef CORE_2711
    mrs x19,CurrentEL
    mov x20,#0
#endif
    mrs x2,mpidr_el1
    and x2,x2,#0xffffff
#ifdef C2_SMP
    cmp x2,#3
    b.hi halt
#else
    cbnz x2,halt
#endif
    adr x1,_start
    mov x2,#0x80000
    sub x1,x1,x2
    cbz x1,1f
    mov x3,#0x40000000
    cmp x1,x3
    b.ne halt
1:  mrs x2,CurrentEL
    cmp x2,#4
    b.eq el1
    cmp x2,#8
    b.ne halt
    mrs x3,sctlr_el2
    tbnz x3,#0,halt
    mov x3,#0x80000000
    msr hcr_el2,x3
#ifdef CM5_BOOT
    ldr x3,=0x30d00800
    msr sctlr_el1,x3
    msr cptr_el2,xzr
#endif
#ifdef CORE_2711
    /* Cortex-A72 erratum 859971 (up to r0p3): no instruction prefetch.
       CPUACTLR_EL1 bit 32. The Pi 4 start stub lets EL2 write it. */
    mrs x3,midr_el1
    ubfx x3,x3,#4,#12
    cmp x3,#0xd08
    b.ne 4f
    mrs x3,s3_1_c15_c2_0
    orr x3,x3,#1<<32
    msr s3_1_c15_c2_0,x3
    isb
    mrs x20,s3_1_c15_c2_0
4:
#endif
    mov x3,#3
    msr cnthctl_el2,x3
    msr cntvoff_el2,xzr
    mov x3,#0x3c5
    msr spsr_el2,x3
    adr x3,el1
    msr elr_el2,x3
    eret
el1:
    msr spsel,#1
    mrs x3,sctlr_el1
    tbnz x3,#0,halt
    tbnz x3,#2,halt
    tbnz x3,#25,halt
    adr x3,trap_table
    msr vbar_el1,x3
    isb
#ifdef C2_SMP
    mrs x2,mpidr_el1
    and x2,x2,#0xff
    cbz x2,6f
    cmp x2,#3
    b.hi halt
    adr x3,core_ready
    mrs x4,CurrentEL
    orr x4,x2,x4,lsl #8
    str x4,[x3,x2,lsl #3]
    dsb sy
    sev
#ifdef C2_QEMU_DTB
    cmp x2,#1
    b.ne halt
7:  ldr x5,[x3]
    cbz x5,7b
    dmb sy
    ldr w6,[x5]
    add w6,w6,#1
    str w6,[x5]
    dsb sy
    mov x0,#0x53000000
    mov sp,x0
    bl worker_start
#endif
    b halt
6:
#endif
    adrp x3,stack_top
    add x3,x3,:lo12:stack_top
#ifdef D14_BUS
    cmp x0,x3
    b.lo halt
#endif
    mov sp,x3
    adrp x3,bss_start
    add x3,x3,:lo12:bss_start
    adrp x4,bss_end
    add x4,x4,:lo12:bss_end
2:  cmp x3,x4
    b.hs 3f
    str xzr,[x3],#8
    b 2b
3:
#ifdef CORE_2711
    mov x2,x19
    lsr x3,x20,#32
#endif
    bl diagnostic
halt:
    wfe
    b halt
.balign 2048
trap_table:
.rept 16
    b halt
    .balign 128
.endr
