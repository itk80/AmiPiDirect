/* SPDX-License-Identifier: MPL-2.0
 * Capture the large arrays before the normal .bss wildcard. The separate
 * NOLOAD area is cleared by launch() and excluded from TLSF by adapter.c. */
SECTIONS {
 .jitmeta 0xffffff905a800000 (NOLOAD) : {
    *blocks.c.o(.bss.blocks .bss.links .bss.pages .bss.hash)
 }
 ASSERT(SIZEOF(.jitmeta)>0 && SIZEOF(.jitmeta)<=0xc00000,"D42 metadata overflow")
}
