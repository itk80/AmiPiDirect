/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include "direct.h"
#include "radio.h"
struct RadioService {
    struct SDIO *sdio;
    struct RadioBox *box;
    char name[33],pass[64];
    uint32_t retry;
    unsigned joining,failed,via_radio,retry_set,testing;
};
int radio_attach(struct RadioService *, struct RadioBox *,struct SDIO *);
void radio_step(struct RadioService *,int cable,uint32_t now_ms);
int radio_send(struct RadioService *,const uint8_t *,unsigned);
unsigned radio_receive(struct RadioService *,uint8_t *);
