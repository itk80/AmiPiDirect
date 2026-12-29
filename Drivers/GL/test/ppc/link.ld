/* MPL-2.0: https://mozilla.org/MPL/2.0/ */
/* The ROM image is mapped writable, so initialised data stays in it; only what starts as zero goes to RAM. */
ENTRY(start)
SECTIONS
{
    . = 0xfff00000;
    .text : { *(.vectors) *(.text*) *(.rodata*) *(.data*) *(.sdata*) *(.got*) }
    . = 0x01000000;
    .bss (NOLOAD) : { __bss_start = .; *(.sbss*) *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu.attributes) }
}
