/* SPDX-License-Identifier: MPL-2.0 */
#include "bus.h"
#include "platform.h"
static void move_to(uintptr_t dest,const uint8_t *src,unsigned n){
    uint8_t *dst=(void*)dest;
    while(n--)*dst++=*src++;
}
static uint32_t checksum(const uint8_t *s,unsigned n){
    unsigned crc=~0u;
    while(n--)crc=crc_byte(crc,*s++);
    return ~crc;
}
/* MMU off. Copy disk first: it overlaps the guest's eventual workspace. */
int relocate(void){
    const uint32_t *h=(void*)(CORE_BASE+0x400000);
    unsigned nr=h[1],ng=h[2],ns=h[3],pages=h[4];
    if(h[0]!=0x44313241||!nr||nr>0x100000||ng!=11337728||
       ns<520||ns>4+516*32768||(ns-4)%516||pages>0x16c00)return 31;
    const uint8_t *rt=(void*)(h+8),*guest=rt+nr,*seed=guest+ng;
    if(checksum(rt,nr)!=h[5]||checksum(seed,ns)!=h[6])return 32;
    move_to(0x69000000,seed+ns,0x400000+pages*4096);
    for(uint64_t *p=(void*)0x44000000;p<(uint64_t*)0x69000000;p++)*p=0;
    move_to(0x50000000,rt,nr);
    move_to(0x44800000,guest,ng);
    move_to(0x66000000,seed,ns);
    *(uint32_t*)0x68200000=__builtin_bswap32(pages);
    asm volatile("dsb sy; ic iallu; dsb sy; isb":::"memory");
    return 0;
}
