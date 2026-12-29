/* SPDX-License-Identifier: MPL-2.0 */
.section .rodata,"a"
.balign 16
.global ps_data
ps_data:
.incbin "ps32.bin"
.if (. - ps_data) != 655690
.error "Unexpected PS32 bitstream size"
.endif
