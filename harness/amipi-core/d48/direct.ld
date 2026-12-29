/* SPDX-License-Identifier: MPL-2.0
 * D42 CPU1 link layout. CPU3 enters the same binary at enter.
 * Separate ELF load segments without changing the raw worker ABI. */
ENTRY(enter)
PHDRS {
    code PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    tables PT_LOAD FLAGS(6);
}
SECTIONS {
    . = 0xffffff9050000000;
    .text : { KEEP(*(.text.entry)) *(.text*) } :code
    .rodata : { *(.rodata*) } :code
    .data : { *(.data*) } :data
    .init_array : { ctors = .; KEEP(*(.init_array*)) endctors = .; } :data
    .bss (NOLOAD) : { *(EXCLUDE_FILE (*blocks.c.o) .bss*) *(COMMON) } :data
    ASSERT(enter == 0xffffff9050000000, "Invalid worker entry")
    ASSERT(. <= 0xffffff9050600000, "D48 PPC RAM overlap")
    /* adapter.c caps TLSF at 40 MiB. Keep the remaining tables below COW. */
    .jitmeta 0xffffff905a800000 (NOLOAD) : {
        *blocks.c.o(.bss.blocks .bss.links .bss.pages .bss.hash)
    } :tables
    .blockrest (NOLOAD) : { *blocks.c.o(.bss*) } :tables
    ASSERT(SIZEOF(.jitmeta) > 0, "Missing PPC tables")
    ASSERT(. <= 0xffffff905b400000, "D48 COW collision")
}
