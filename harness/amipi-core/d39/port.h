/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
enum { BUS39_PA=0x68620000, BUS39_ID=0x41423901, BASE39=0x180000,
       LIMIT39=0x1e0000, MAX39=4096, ATA39=0xda0000 };
enum { SEND39=1, RECEIVE39, IDENT39, SECTOR39, COLLECT39, RETIRE39 };
enum { OK39, ABSENT39, RANGE39, TIME39, IO39, UNSUPPORTED39, BUSY39 };
enum { CHECK41=9, ID41=0x41424101 };
enum { BIND40=7, RELEASE40, ID40=0x41424001 };
struct bus39 {
    uint8_t state,op,rc,pad;
    uint32_t offset,size;
    uint8_t data[MAX39];
#ifdef D40
    uint32_t guest;
#endif
};
static inline bool range39(unsigned off,unsigned n){
    return !(off&1)&&!(n&1)&&n&&n<=MAX39&&off<=LIMIT39-BASE39-n;
}
static inline bool ram39(unsigned a){
    return !(a&1)&&a>=BASE39&&a<LIMIT39;
}
static inline bool ata39write(unsigned a,unsigned v){
    if(v>255)return false;
    switch(a){
    case ATA39+8:return v==1;
    case ATA39+12:case ATA39+16:case ATA39+20:return true;
    case ATA39+24:return v==0xa0||(v&0xf0)==0xe0;
    case ATA39+28:return v==0xec||v==0x20;
    default:return false;
    }
}
static inline unsigned getstate39(struct bus39 *s){
    return __atomic_load_n(&s->state,__ATOMIC_ACQUIRE);
}
static inline void state39(struct bus39 *s,uint8_t v){
    __atomic_store_n(&s->state,v,__ATOMIC_RELEASE);
}
