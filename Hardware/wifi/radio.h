/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include <stddef.h>
enum RadioBoard { RADIO_NONE, RPI4B, CM4, RPI5, CM5 };
enum RadioChip { UNKNOWN_SOC, SOC2711, SOC2712_C0, SOC2712_D0 };
struct RadioPlatform {
    enum RadioBoard board;
    enum RadioChip chip;
    int wireless; /* explicit platform opt-in, CM variants may lack a radio */
    uint32_t (*read)(uintptr_t);
    void (*write)(uintptr_t,uint32_t);
    int (*property)(unsigned,unsigned,unsigned,unsigned *);
    uint32_t (*micros)(void);
    void *(*alloc)(uint32_t);
    void (*release)(void *);
};
struct SDIO;
uintptr_t radio_controller(const struct RadioPlatform *);
int radio_prepare(const struct RadioPlatform *, unsigned *);
struct SDIO *radio_boot(const struct RadioPlatform *, const void *, size_t,const uint8_t *);

const char *radio_result(void);
/* SET_GPIO_STATE returns a status word on some firmware revisions.
 * The clock query always needs both words. */
static inline int radio_reply(unsigned tag,unsigned result,unsigned response){
    if(result!=0x80000000u)return 0;
    return response==0x80000008u || (tag==0x38041 && response==0x80000004u);
}

/* Mailbox callback: negative means timeout (buffer still owned by VC),
 * zero means a completed command without a usable result. */
const char *radio_power_error(void);
static inline int radio_valid_reply(unsigned tag,unsigned id,unsigned result,
                                   unsigned response,unsigned first){
    if(!radio_reply(tag,result,response))return 0;
    return first==((tag==0x38041 || tag==0x30041)?0:id);
}
