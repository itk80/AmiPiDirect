/* SPDX-License-Identifier: MPL-2.0 */
#ifndef DIRECT_MONITOR4_H
#define DIRECT_MONITOR4_H
#include "v3d_encode.h"

/* In PiMon register order, starting at register 2. Throttle mask zero
 * reads the flags without acknowledging any sticky history. */
static const struct { uint32_t tag, id, bytes; } sensor4[] = {
    {0x30006,0,8}, {0x30046,0,4}, {0x30002,3,8},
    {0x30047,3,8}, {0x30003,1,8}, {0x10002,0,4}
};
enum { MON4_SIZE = 128 };
static void request4(uint8_t *b)
{
    unsigned p=8;
    for(unsigned i=0;i<MON4_SIZE;i+=4)v3dStoreLe32(b+i,0);
    for(unsigned i=0;i<6;i++){
        v3dStoreLe32(b+p,sensor4[i].tag);
        v3dStoreLe32(b+p+4,sensor4[i].bytes);
        v3dStoreLe32(b+p+12,sensor4[i].id);
        p+=12+sensor4[i].bytes;
    }
    v3dStoreLe32(b,p+4);
}
static int publish4(const uint8_t *b,uint32_t *mon)
{
    uint32_t v[6];
    unsigned p=8;
    if(v3dLoadLe32(b+4)!=0x80000000u)return 0;
    for(unsigned i=0;i<6;i++){
        unsigned n=sensor4[i].bytes;
        if(v3dLoadLe32(b+p)!=sensor4[i].tag || v3dLoadLe32(b+p+4)!=n ||
           v3dLoadLe32(b+p+8)!=(0x80000000u|n) ||
           (n==8 && v3dLoadLe32(b+p+12)!=sensor4[i].id))return 0;
        v[i]=v3dLoadLe32(b+p+8+n);
        p+=12+n;
    }
    if(v3dLoadLe32(b)!=p+4 || v3dLoadLe32(b+p) || !v[2] || !v[3] || !v[4] || !v[5])return 0;
    for(unsigned i=0;i<6;i++)__atomic_store_n(mon+i+2,v[i],__ATOMIC_RELAXED);
    __atomic_add_fetch(mon+1,1,__ATOMIC_RELEASE);
    return 1;
}
#endif
