/* SPDX-License-Identifier: MPL-2.0
 * Single owner. PPC and firmware agree on the byte order of the FIFO,
 * including an incomplete final word. */
#include "abi.h"
#include "user_saves.h"
static unsigned command(unsigned v){
    putreg(W4_CMD,v);
    return (getreg(W4_PHASE)>>8)&255;
}
static int upload(const uint8_t *p,unsigned n){
    if(getreg(W4_CMD)!=W4_ID || !n || n>W4_LIMIT)return 0;
    unsigned crc=user_saves_crc(p,n);

    putreg(W4_SIZE_REG,n);
    putreg(W4_CRC,crc);
    for(unsigned i=0;i<n;){
        putreg(W4_GEN,(uint32_t)(uintptr_t)(p+i));
        unsigned pos=getreg(W4_GEN);
        if(pos>n || pos<i)return 0;
        if(pos!=i){i=pos;continue;}
        /* Unmapped HPT entry: use one word, faulting in the source on PPC. */
        unsigned x=0;
        for(unsigned j=0;j<4 && i<n;j++)x|=(unsigned)p[i++]<<(24-8*j);
        putreg(W4_DATA,x);
    }
    return 1;
}
static unsigned submit_at(unsigned calendar,const uint8_t *p,unsigned n,const uint8_t *s,unsigned size){
    if(getreg(W4_CMD)!=W4_ID || command(W4_BEGIN))return 0;
    putreg(W4_PRIOR_SIZE,calendar);
    if((size && (!s || size>(USER_SAVES_MB<<20) || !upload(s,size) || command(W4_IMPORT))) ||
       !upload(p,n) || command(W4_START)){
        command(W4_CANCEL);return 0;
    }
    return getreg(W4_SESSION);
}
static inline unsigned submit(const uint8_t *p,unsigned n,const uint8_t *s,unsigned size){
    return submit_at(0,p,n,s,size);
}
static int collect(unsigned session,uint8_t *out,unsigned capacity){
    if(!session || getreg(W4_SESSION)!=session || (getreg(W4_PHASE)&255)!=W4_DRAIN)return -1;
    unsigned size=getreg(W4_SIZE_REG),gen=getreg(W4_GEN);
    if(!gen)return 0;
    if(!out || !size || size>capacity || command(W4_REWIND))return -1;
    for(unsigned i=0;i<size;){
        unsigned x=getreg(W4_DATA);
        for(unsigned j=0;j<4 && i<size;j++)out[i++]=x>>(24-8*j);
    }
    if(user_saves_crc(out,size)!=getreg(W4_CRC) || gen!=getreg(W4_GEN) ||
       session!=getreg(W4_SESSION))return -1;
    return (int)size;
}
