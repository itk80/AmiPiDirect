/* SPDX-License-Identifier: MPL-2.0
 * PPC 603e - compare actual bus returns before reporting success. */
.text
.global _start
_start:
    lis 3,0xbf
    ori 3,3,0xe001
    li 4,3
    stb 4,512(3)
    li 4,0
    stb 4,0(3)
    lbz 5,0(3)
    cmpwi 5,252
    bne fail
    lis 3,0xdf
    ori 3,3,0xf000
    lis 4,0x1234
    ori 4,4,0xabcd
    stw 4,0x180(3)
    lwz 5,0x180(3)
    cmpw 4,5
    bne fail
    lis 6,0xf6
    .macro check level
    lbz 5,48(6)
    cmpwi 5,\level
    bne fail
    .endm
    li 4,0
    ori 4,4,0xc048
    sth 4,0x9a(3)
    li 4,0
    ori 4,4,0x8008
    sth 4,0x9c(3)
    check 47
    ori 4,4,64
    sth 4,0x9c(3)
    check 39
    li 4,64
    sth 4,0x9c(3)
    check 47
    li 4,8
    sth 4,0x9c(3)
    check 63
    # CPU fills two words. Blitter reads A and writes D via the RP1 ring.
    lis 7,0x1e
    lis 8,0x1357
    ori 8,8,0x2468
    stw 8,0(7)
    li 4,0x09f0
    sth 4,0x40(3)
    li 4,-1
    stw 4,0x44(3)
    stw 7,0x50(3)
    addi 9,7,128
    stw 9,0x54(3)
    li 4,66
    sth 4,0x58(3)
    lwz 5,128(7)
    cmpw 5,8
    bne fail
    lhz 5,0x1e(3)
    andi. 5,5,64
    beq fail
    # This scratch register write loses its fence. The harness must stop
    # the link and only recover at this deliberate test boundary.
    li 4,0x6a5a
    sth 4,0x182(3)
    lbz 5,48(6)
    cmpwi 5,63
    bne fail
    li 5,0x603
    b done
fail:
    li 5,-1
done:
    lis 3,0xf7
    stw 5,0xe8(3)
    b .
