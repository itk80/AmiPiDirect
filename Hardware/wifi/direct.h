/* SPDX-License-Identifier: MPL-2.0
 * APWF: byte fields only, shared between a BE guest worker and LE SDIO.
 * One producer and one consumer. The guest never waits on the radio.
 */
#pragma once
#include "status.h"
#include <stdint.h>
enum RadioRequest { RADIO_STATUS=4, RADIO_SCAN, RADIO_REFRESH, RADIO_JOIN,
                    RADIO_LEAVE, RADIO_REMEMBER };
struct RadioBox {
    uint8_t ready,command,guard;
    uint8_t request[WIFI_JOIN_SIZE],snapshot[WIFI_STATUS_SIZE];
};
static inline void radio_clear(void *dst,unsigned len){
    volatile uint8_t *p=dst;
    while(len--)*p++=0;
}
static inline int radio_valid(const uint8_t *p,unsigned n){
    if(!p || n!=WIFI_JOIN_SIZE || !p[0] || p[0]>32 ||
       (p[1] && (p[1]<8 || p[1]>63)))return 0;
    for(unsigned i=0;i<p[0];i++)if(!p[2+i])return 0;
    for(unsigned i=0;i<p[1];i++)if(!p[34+i])return 0;
    return 1;
}
static inline unsigned radio_caps(struct RadioBox *b){
    return __atomic_load_n(&b->ready,__ATOMIC_ACQUIRE)?10u:0u;
}
static inline int radio_request(struct RadioBox *b,unsigned cmd,uint8_t *data,unsigned len){
    if(!radio_caps(b) || cmd<RADIO_STATUS || cmd>RADIO_REMEMBER)return 2;
    if(cmd==RADIO_STATUS){
        if(!data || len!=WIFI_STATUS_SIZE || __atomic_test_and_set(&b->guard,__ATOMIC_ACQUIRE))return 2;
        for(unsigned i=0;i<len;i++)data[i]=b->snapshot[i];
        __atomic_clear(&b->guard,__ATOMIC_RELEASE);
        if(__atomic_load_n(&b->command,__ATOMIC_ACQUIRE))data[7]|=WIFI_WORK_BUSY;
        return 0;
    }
    if(__atomic_load_n(&b->command,__ATOMIC_ACQUIRE))return 2;
    if(cmd==RADIO_JOIN || cmd==RADIO_REMEMBER){
        if(!radio_valid(data,len))return 1;
        for(unsigned i=0;i<len;i++)b->request[i]=data[i];
    }
    __atomic_store_n(&b->command,cmd,__ATOMIC_RELEASE);
    return 0;
}
