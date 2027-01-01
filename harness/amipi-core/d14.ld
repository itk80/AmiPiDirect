/* SPDX-License-Identifier: MPL-2.0 */
ENTRY(_start)
SECTIONS {
 . = 0x80000;
 .text : { KEEP(*(.text.start)) *(.text*) }
 .rodata : { *(.rodata*) }
 /* Flat CM5 images beyond 1.75 MiB need only page alignment before data. */
 . = ALIGN(. > 0x1c0000 ? 0x1000 : 0x10000);
 .data : { *(.data*) }
 .bss (NOLOAD) : {
    . = ALIGN(8); bss_start = .; *(.bss*) . = ALIGN(8); bss_end = .;
    . = ALIGN(16); . += 16384; stack_top = .;
 }
 .dma 0x200000 (NOLOAD) : { *(.dma) }
 ASSERT(SIZEOF(.dma) <= 0x200000, "DMA pool too large")
 ASSERT(stack_top <= ((DEFINED(ps_data) || DEFINED(fpga4)) && DEFINED(worker) ? 0x200000 : DEFINED(ps_data) || DEFINED(worker) ? 0x180000 : 0x100000), "D14 exceeds early boot reservation")
}
