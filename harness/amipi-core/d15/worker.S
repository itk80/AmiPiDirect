/* SPDX-License-Identifier: MPL-2.0 */
.section .text,"ax"
.balign 64
.global worker
worker:
    msr daifset,#15
    mrs x0,CurrentEL
    cmp x0,#8
#ifdef CORE_2711
    b.eq 8f
    cmp x0,#4
    b.ne 2f
    b 1f
8:  /* Direct releases workers here, independently of the D14 _start probe. */
    mrs x0,midr_el1
    ubfx x0,x0,#4,#12
    cmp x0,#0xd08
    b.ne 2f
    mrs x0,s3_1_c15_c2_0
    orr x0,x0,#1<<32
#ifdef CM4_MESA
    /* 0.4.1 load/store ordering workaround on the ARM GL host only. */
    mrs x1,mpidr_el1
    and x1,x1,#255
    cmp x1,#3
    b.ne 7f
    orr x0,x0,#1<<55
7:
#endif
    msr s3_1_c15_c2_0,x0
    isb
#else
    b.ne 1f
#endif
    mov x0,#0x80000000
    msr hcr_el2,x0
    mov x0,#3
    msr cnthctl_el2,x0
    msr cntvoff_el2,xzr
    msr cptr_el2,xzr
    ldr x0,=0x30d00800
    msr sctlr_el1,x0
    mov x0,#0x3c5
    msr spsr_el2,x0
    adr x0,1f
    msr elr_el2,x0
    eret
1:  msr spsel,#1
#ifdef D18
    mrs x0,mpidr_el1
#ifdef CORE_2711
    and x0,x0,#0xff
    cbz x0,2f
    cmp x0,#3
    b.hi 2f
    adrp x1,worker_ack
    add x1,x1,:lo12:worker_ack
    str w0,[x1,x0,lsl #2]
    dsb sy
    sev
#else
    ubfx x0,x0,#8,#8
#endif
#ifdef D22
    cmp x0,#3
    b.ne 5f
    mov x0,#0x68200000
    add x0,x0,#1,lsl #12
4:  ldr w1,[x0,#0x64]
    cbz w1,4b
    dsb sy
    ic iallu
    dsb sy
    isb
    mov x0,#0x50000000
    br x0
5:
#endif
    cmp x0,#2
    b.ne 3f
    mov x0,#0x68400000
    mov sp,x0
    ic iallu
    dsb sy
    isb
    b scan_start
3:
#endif
    mov x0,#0x53000000
    mov sp,x0
    ic iallu
    dsb sy
    isb
    bl worker_start
2:  wfe
    b 2b
.section .rodata,"a"
.balign 16
.global translator, translator_end
translator:
.incbin "direct.bin"
translator_end:
