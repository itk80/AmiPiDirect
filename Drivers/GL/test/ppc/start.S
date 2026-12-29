/*
    Copyright © 2026 itk80

    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

/* Start of the PPC side of the ring test: a ROM image at 0xfff00000, entered at the reset vector, real mode. */
	.section .vectors, "ax"
	.org 0x100
	b	start
	.globl	start
	.org 0x2000			/* past the exception vectors; an exception lands in zeros and the test never says PASS */
start:
	mfmsr	0
	ori	0, 0, 0x2000		/* floating point on: OpenGL's arguments are floats */
	mtmsr	0
	isync
	lis	1, 0x01f0		/* stack below 0x01f00000 */
	lis	3, __bss_start@ha
	addi	3, 3, __bss_start@l
	lis	4, __bss_end@ha
	addi	4, 4, __bss_end@l
	li	0, 0
1:	cmplw	3, 4
	bge	2f
	stw	0, 0(3)
	addi	3, 3, 4
	b	1b
2:	stwu	1, -64(1)
	bl	main
3:	b	3b
