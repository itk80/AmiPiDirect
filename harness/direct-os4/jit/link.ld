/* SPDX-License-Identifier: MPL-2.0 */
ENTRY(enter)
SECTIONS {
 . = 0xffffff9050000000;
 .text : { *(.text.entry) *(.text*) }
 .rodata : { *(.rodata*) }
 .data : { *(.data*) }
 .init_array : { ctors = .; KEEP(*(.init_array*)) endctors = .; }
 .bss (NOLOAD) : { *(.bss*) *(COMMON) }
 ASSERT(!DEFINED(setup_gl) || . <= 0xffffff9050600000, "D22 overlap with PPC RAM")
 ASSERT(. < 0xffffff9052f00000, "JIT globals exceed reservation")
}
