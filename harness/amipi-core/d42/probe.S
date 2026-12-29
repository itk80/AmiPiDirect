/* SPDX-License-Identifier: MPL-2.0
 * Synthetic guest, only loaded into QEMU. EXT + DEC already latched, EE off. */
.text
.global _start
_start:
    li 10,0
    lis 11,0xf5
    li 9,1
    mfmsr 6
    ori 6,6,0x8000
    mtmsr 6
resume:
    isync
    cmpwi 10,12
    bne fail
    lis 7,resume@ha
    addi 7,7,resume@l
    cmpw 7,8
    bne fail
    andi. 7,5,0x8000
    beq fail
    li 9,2
    lis 4,0xabcd
    ori 4,4,0xef18
    stb 4,0(11)
    lbz 3,0(11)
    cmpwi 3,0x18
    bne fail
    sth 4,2(11)
    lhz 3,2(11)
    cmplwi 3,0xef18
    bne fail
    stw 4,4(11)
    lwz 3,4(11)
    cmpw 3,4
    bne fail
    li 9,3
    lis 12,0x4600
    li 3,1
    stw 3,0(12)
    stw 3,8(11)
    lwz 3,0(12)
    cmpwi 3,42
    bne fail
    li 9,4
    bl target
    cmpwi 3,17
    bne fail
    lis 4,target@ha
    addi 4,4,target@l
    lis 5,0x3860
    ori 5,5,23
    stw 5,0(4)
    dcbst 0,4
    sync
    icbi 0,4
    isync
    bl target
    cmpwi 3,23
    bne fail
    li 9,5
    lis 7,0x4800
    li 4,37
    stw 4,0(7)
    lis 5,0x4600
    ori 5,5,2
    mtdbatl 0,5
    lis 5,0x2000
    ori 5,5,2
    mtdbatu 0,5
    lis 12,0x2000
    ori 4,6,16
    mtmsr 4
    isync
    lwz 3,0(12)
    cmpwi 3,42
    bne badmap
    ori 7,7,2
    mtdbatl 0,7
    tlbie 12
    sync
    lwz 3,0(12)
    cmpwi 3,37
    bne badmap
    li 9,0
badmap:
    mtmsr 6
    isync
fail:
    stw 9,12(11)
    b fail
target:
    li 3,17
    blr
.org 0x500
    mfsrr0 8
    mfsrr1 5
    li 10,1
    rfi
.org 0x900
    mulli 10,10,10
    addi 10,10,2
    rfi
