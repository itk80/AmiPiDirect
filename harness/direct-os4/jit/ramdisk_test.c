/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../dma.h"
#include "ramdisk.h"
static uint8_t disk[0x402000],buf[4096];
int main(void){
    disk[3]=2; disk[7]=1;
    memset(disk+0x400000,1,4096);
    memset(disk+0x401000,2,4096);
    assert(!ram_read(buf,7,8,disk,2));
    for(unsigned i=0;i<4096;i++)assert(buf[i]==(i<512?2:1));
    assert(!ram_read(buf,8388600,8,disk,2));
    for(unsigned i=0;i<4096;i++)assert(!buf[i]);
    assert(ram_read(buf,8388601,8,disk,2));
    assert(ram_read(buf,0,9,disk,2));
    assert(ram_read(buf,0,0,disk,2));
    assert(ram_read(buf,0,1,disk,1));
    puts("PASS D12 sparse sectors, cross-page reads, bounds");
}
