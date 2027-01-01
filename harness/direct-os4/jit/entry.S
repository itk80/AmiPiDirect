/* SPDX-License-Identifier: MPL-2.0 */
.section .text.entry,"ax"
.global enter
enter:
    msr daifset,#15
    mrs x0,sctlr_el1
    bic x0,x0,#1
    orr x0,x0,#0x2000000
    msr sctlr_el1,x0
    isb
    mov x0,#0x300000
    msr cpacr_el1,x0
#ifdef D22
    mrs x0,mpidr_el1
#ifdef CORE_2711
    and x0,x0,#0xff
#else
    ubfx x0,x0,#8,#8
#endif
    cmp x0,#3
    b.ne 1f
    mov x1,#0x52e00000
    mov sp,x1
    bl setup_gl
    ldr x1,=0xffffff9052e00000
    mov sp,x1
    ldr x0,=vectors_be
    msr vbar_el1,x0
    isb
    ldr x0,=gl_loop
    br x0
1:
#endif
    mov x1,#0x53000000
    mov sp,x1
    bl setup
    ldr x1,=0xffffff9053000000
    mov sp,x1
    ldr x0,=vectors_be
    msr vbar_el1,x0
    isb
    ldr x0,=start_be
    br x0
.ltorg
.balign 2048
vectors_be:
.rept 5
    b trap
    .balign 128
.endr
    b timer
    .balign 128
#ifdef DIRECT_W4
.rept 3
    b trap
    .balign 128
.endr
    b w4_irq
    .balign 128
.rept 6
#else
.rept 10
#endif
    b trap
    .balign 128
.endr
#ifdef DIRECT_W4
w4_irq:
    sub sp,sp,#800
    str x0,[sp]
    mov x0,#1
    b w4_save
#endif
trap:
    sub sp,sp,#800
#ifdef DIRECT_W4
    str x0,[sp]
    mov x0,#0
w4_save:
    str x0,[sp,#792]
    mrs x0,fpcr
    str x0,[sp,#776]
    mrs x0,fpsr
    str x0,[sp,#784]
    .irp i,2,4,6,8,10,12,14,16,18,20,22,24,26,28,30
#else
    .irp i,0,2,4,6,8,10,12,14,16,18,20,22,24,26,28,30
#endif
    str x\i,[sp,#(\i*8)]
    .endr
    .irp i,1,3,5,7,9,11,13,15,17,19,21,23,25,27,29
    str x\i,[sp,#(\i*8)]
    .endr
    .irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    str q\i,[sp,#(256+\i*16)]
    .endr
    mrs x1,elr_el1
    mrs x2,esr_el1
    mrs x3,far_el1
    mrs x4,spsr_el1
    str x4,[sp,#768]
    mov x0,sp
#ifdef D22
    and x5,x4,#15
    cbnz x5,2f
#ifdef DIRECT_W4
    ldr x5,[sp,#792]
    cbz x5,5f
    bl user_host_interrupt
    b 6f
5:
#endif
    bl user_host_exception
#ifdef DIRECT_W4
6:
#endif
    cbz x0,3f
    mrs x4,spsr_el1
    str x4,[sp,#768]
    b 4f
3:  b 3b
2:
#endif
    bl fault
4:
#ifdef DIRECT_W4
    ldr x4,[sp,#776]
    msr fpcr,x4
    ldr x4,[sp,#784]
    msr fpsr,x4
#endif
    ldr x4,[sp,#768]
    msr spsr_el1,x4
    .irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    ldr q\i,[sp,#(256+\i*16)]
    .endr
    .irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30
    ldr x\i,[sp,#(\i*8)]
    .endr
    add sp,sp,#800
    eret

timer:
    sub sp,sp,#256
    .irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,30
    str x\i,[sp,#(\i*8)]
    .endr
    mov x0,x18
    bl tick
    .irp i,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,30
    ldr x\i,[sp,#(\i*8)]
    .endr
    add sp,sp,#256
    eret
