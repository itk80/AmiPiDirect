/* SPDX-License-Identifier: MPL-2.0
 * CPU3 only. Last 130 of its 240 table pages, two banks of L2 + 64 L3.
 * Never allocate a new table at fault time. Other host trees retain 110 pages.
 * L1 of TTBR1 is shared. Reserve one otherwise empty slot, EL1 RW/XN.
 */
#include "user_pages.h"
#define W4_VIEW 0xffffffc000000000ull
#define W4_BASE 0x400000ull
#define W4_SIZE 0x8000000ull
#define W4_L2 0x5317e000ull
#define W4_BANK (65ull * 4096)
_Static_assert(W4_L2 + 2*W4_BANK == 0x53200000, "CPU3 tables");
static uint64_t w4_root;
static uint64_t *w4_view_root(void){
    return AT(GET(ttbr1_el1)&PAGE)+TBL(W4_VIEW);
}
void *user_pages_view(uint64_t n){
    uint64_t e=*w4_view_root();
    if((e && e!=(W4_L2+W4_BANK+3)) || n!=W4_SIZE)return NULL;
    return (void *)W4_VIEW;
}
static void w4_sync(void){
    asm volatile("dsb ishst; tlbi vmalle1is; dsb ish; isb":::"memory");
}
void user_pages_hide(uint64_t tree,uint64_t addr,void *view,uint64_t size){
    if(tree!=w4_root || !tree || addr!=W4_BASE || (uintptr_t)view!=W4_VIEW ||
       size!=W4_SIZE || !user_pages_view(size))return;
    uint64_t *el0=AT(tree&PAGE),*el1=w4_view_root();
    *el0=0; *el1=0;
    w4_sync();
    bzero(AT(W4_L2),2*W4_BANK);
    for(unsigned i=0;i<64;i++){
        AT(W4_L2)[i+2]=W4_L2+4096*(i+1)+3;
        AT(W4_L2+W4_BANK)[i]=W4_L2+W4_BANK+4096*(i+1)+3;
    }
    asm volatile("dsb ishst":::"memory");
    *el0=W4_L2+3;
    *el1=W4_L2+W4_BANK+3;
    asm volatile("dsb ishst; isb":::"memory");
}
int user_pages_show(uint64_t tree,uint64_t addr,void *view,uint64_t pa){
    uint64_t off=addr-W4_BASE;
    if(!tree || tree!=w4_root || off>=W4_SIZE || ((off|pa)&(USER_UNIT-1)) ||
       (uintptr_t)view!=W4_VIEW+off || pa<W4_POOL || pa-W4_POOL>=W4_POOL_BYTES ||
       *AT(tree&PAGE)!=W4_L2+3 || *w4_view_root()!=W4_L2+W4_BANK+3)return -1;
    uint64_t *a=AT(W4_L2+4096)+(off>>12),*b=AT(W4_L2+W4_BANK+4096)+(off>>12);
    for(unsigned i=0;i<16;i++)if(a[i] || b[i])return -1;
    for(unsigned i=0;i<16;i++,pa+=4096){
        a[i]=pa|0xf47ull|(1ull<<53); /* cached, inner shareable, nG, EL0, PXN */
        b[i]=pa|0x707ull|(3ull<<53); /* cached, inner shareable, EL1, XN */
    }
    asm volatile("dsb ishst; isb":::"memory");
    return 0;
}
