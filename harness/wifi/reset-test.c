/* SPDX-License-Identifier: MPL-2.0
 * Simulate SDHCI reset and an empty slot. The controller drops power on
 * reset. The Pi 5 driver must restore it before waiting for card detect. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "wifipi.h"
#include "sdio.h"
static uint32_t regs[256], now, reset, powered;
void *wifi_alloc(ULONG size,int clear){return calloc(1,size);}
void wifi_free(void *p){free(p);}
uint32_t radio_us(void){
    if(regs[EMMC_CONTROL1/4] & (1u<<24)){
        regs[EMMC_CONTROL1/4]=regs[EMMC_CONTROL0/4]=0;
        reset++;
    }
    if(regs[EMMC_CONTROL0/4]==0xf00 && !powered)powered=now+1;
    return now+=10;
}
int main(void){
    struct WiFiBase base={.w_SDIOBase=regs,.w_SDIOClock=200000000};
    assert(!sdio_init(&base));
    assert(reset==1);
#ifdef CORE_2712
    assert(powered && powered<100 && regs[EMMC_CONTROL0/4]==0xf00);
    assert(now>=510000);
    puts("PASS BCM2712 power restored after reset, settle and absent device timeout");
#else
    assert(!powered && !regs[EMMC_CONTROL0/4]);
    puts("PASS BCM2711 no BCM2712 power override");
#endif
    return 0;
}
