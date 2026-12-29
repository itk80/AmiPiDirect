/* SPDX-License-Identifier: MPL-2.0
 * Enter BE data mode, as the D12 translator does, for the transport test. */
.section .text.start,"ax"
.global _start
_start:
    msr daifset,#15
    mov x0,#0x41000000
    mov sp,x0
    mrs x0,sctlr_el1
#ifdef BE_TEST
    orr x0,x0,#0x2000000
#endif
    msr sctlr_el1,x0
    isb
    bl rp_test
    mrs x1,sctlr_el1
    bic x1,x1,#0x2000000
    msr sctlr_el1,x1
    isb
    mov x2,#0x26
    movk x2,#2,lsl #16
    stp x2,x0,[sp,#-16]!
    mov x1,sp
    mov x0,#0x20
    hlt #0xf000
    b .
