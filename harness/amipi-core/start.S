/* SPDX-License-Identifier: MPL-2.0 */
#include "platform.h"
#ifndef D15
.section .text.start,"ax"
.global _start
_start:
#ifdef D12
    msr daifset,#15
#if defined(CORE_2712) || defined(CORE_2711)
    mov x20,x0
    mrs x1,mpidr_el1
#ifdef CORE_2711
    and x1,x1,#0xff
#else
    and x1,x1,#0xffffff
#endif
    cbz x1,6f
7:  wfe
    b 7b
6:
#endif
    mrs x0,CurrentEL
    cmp x0,#8
    b.ne 4f
    mov x0,#0x80000000
    msr hcr_el2,x0
    mov x0,#3
    msr cnthctl_el2,x0
    msr cntvoff_el2,xzr
    mov x0,#0x3c5
    msr spsr_el2,x0
    adr x0,4f
    msr elr_el2,x0
    eret
4:  msr spsel,#1
#endif
    ldr x0, =stack_top
    mov sp, x0
    ldr x0, =bss_start
    ldr x1, =bss_end
1:  cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b
2:
#if defined(CORE_2712) || defined(CORE_2711)
    mov x0,x20
#endif
    bl core_main
    mov x2, x0
    mov x3, #0x26
    movk x3, #2, lsl #16
    stp x3, x2, [sp, #-16]!
    mov x1, sp
    mov x0, #0x20
#ifdef D12
    ldr x0,=UART_PA
    mov w1,#'!'
    str w1,[x0]
5:  wfe
    b 5b
#else
    hlt #0xf000
#endif
3:  wfe
    b 3b
.section .rodata
.global fpga
fpga:
.incbin "ps32.bin"
#endif
.section .text,"ax"
.balign 2048
.global vectors
vectors:
.rept 4
    b unexpected
    .balign 128
.endr
    b sync_abort
    .balign 128
    b irq
    .balign 128
.rept 10
    b unexpected
    .balign 128
.endr
unexpected:
    mov x0,#0x26
    movk x0,#2,lsl #16
    mov x1,#99
    stp x0,x1,[sp,#-16]!
    mov x1,sp
    mov x0,#0x20
#ifdef D12
    ldr x0,=UART_PA
    mov w1,#'!'
    str w1,[x0]
5:  wfe
    b 5b
#else
    hlt #0xf000
#endif
    b unexpected

.macro handler label,fn
\label:
    sub sp,sp,#160
    stp x0,x1,[sp]
    stp x2,x3,[sp,#16]
    stp x4,x5,[sp,#32]
    stp x6,x7,[sp,#48]
    stp x8,x9,[sp,#64]
    stp x10,x11,[sp,#80]
    stp x12,x13,[sp,#96]
    stp x14,x15,[sp,#112]
    stp x16,x17,[sp,#128]
    stp x18,x30,[sp,#144]
    bl \fn
    cbnz x0,unexpected
    ldp x18,x30,[sp,#144]
    ldp x16,x17,[sp,#128]
    ldp x14,x15,[sp,#112]
    ldp x12,x13,[sp,#96]
    ldp x10,x11,[sp,#80]
    ldp x8,x9,[sp,#64]
    ldp x6,x7,[sp,#48]
    ldp x4,x5,[sp,#32]
    ldp x2,x3,[sp,#16]
    ldp x0,x1,[sp],#160
    eret
.endm
handler sync_abort,on_abort
handler irq,on_irq
.global probes
probes:
    mov x0,#0x20000000
.global probe_read
probe_read:
    ldr w1,[x0]
    mov x0,#0x40000000
.global probe_write
probe_write:
    str wzr,[x0]
    ret
