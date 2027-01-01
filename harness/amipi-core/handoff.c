/* SPDX-License-Identifier: MPL-2.0 */
#include "bus.h"
#include "../direct-os4/dma.h"

#define CARD 0x44000000u
#define VECTORS 0x4bf00000u
#define TEXT 0x44800000u
#define AREA 0x45080530u
#define IMAGE_LEN 11337728u

/* Guest physical addresses only. The future JIT owns effective translation. */
static const uint8_t *physical(uint32_t a, uint32_t len)
{
    if (!len || len>0x8000000) return NULL;
    if (a>=0xfff00000u) {
        if (len-1>UINT32_MAX-a) return NULL;
        a=VECTORS+(a-0xfff00000u);
    } else if (a<CARD || a>=VECTORS || len>VECTORS-a) return NULL;
    return (const uint8_t *)(uintptr_t)a;
}

struct launch {
    uint32_t pc, area, ram_end, count;
    const uint8_t *(*resolve)(uint32_t,uint32_t);
};

static int inspect(const struct launch *l)
{
    const uint8_t *a=l->resolve(l->area,340);
    if (!a || dma32(a)!=l->pc || dma32(a+56)!=0x800000 ||
        dma32(a+52)!=TEXT || dma32(a+68)!=l->ram_end-0x46000000 ||
        dma32(a+336)!=l->count || dma32(a+328)!=dma32(a+332)) return 21;
    if (!l->resolve(dma32(a+328),230*(l->count+1)) ||
        !l->resolve(l->pc,4) || l->resolve(VECTORS-1,2) ||
        l->resolve(VECTORS,1) || l->resolve(0xffffffff,2) ||
        l->resolve(0xfff00500,4)!=(const uint8_t *)(uintptr_t)(VECTORS+0x500))
        return 22;
    return 0;
}

int handoff_test(void)
{
    const uint8_t *blob=physical(TEXT,IMAGE_LEN);
    uint32_t crc=UINT32_MAX;
    for (unsigned i=0;i<IMAGE_LEN;i++) crc=crc_byte(crc,blob[i]);
#ifdef D49_DISK
    /* Local FFS reference from d34/reference.py, including diskboot.config. */
    if (~crc!=0x0be94d34 && ~crc!=0xa9c06f9f) return 20; /* R9 SD geometry build */
    struct launch l={0x4480db80,AREA,VECTORS,88,physical};
#else
    if (~crc!=0x0e9e0244) return 20;
    struct launch l={0x4480db80,AREA,VECTORS,87,physical};
#endif
    int status=inspect(&l);
    if (status) return status;
    l.ram_end+=0x100000;
    return inspect(&l)==21 ? 0 : 23;
}
