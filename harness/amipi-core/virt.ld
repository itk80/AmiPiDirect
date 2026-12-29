/* SPDX-License-Identifier: MPL-2.0 */
ENTRY(_start)
SECTIONS {
 base = DEFINED(pi_start) ? 0 : 0x40000000;
 . = base + 0x80000;
 .text : { *(.text.start) *(.text*) }
 .rodata : { *(.rodata*) }
 . = base + 0x200000;
 .data : { *(.data*) }
 .bss (NOLOAD) : {
    . = ALIGN(8); bss_start = .; *(.bss*) . = ALIGN(8); bss_end = .;
    . += 16384; stack_top = .;
 }
 ASSERT(stack_top <= base + 0x400000, "loader overlaps package")
}
