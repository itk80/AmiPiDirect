/*
    This Source Code Form is subject to the terms of the
    Mozilla Public License, v. 2.0. If a copy of the MPL was not distributed
    with this file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#include "radio.h"
#include "wifipi.h"
#include "firmware_container.h"
static struct RadioPlatform ops;
void _NewList(APTR list) { NewMinList(list); }
void *wifi_alloc(ULONG size, int clear) {
    uint8_t *p=ops.alloc(size);
    if(p && clear)for(ULONG i=0;i<size;i++)p[i]=0;
    return p;
}
void wifi_free(void *p){ if(p)ops.release(p); }
uint32_t radio_us(void){return ops.micros();}
BOOL LoadFirmware(struct Chip *chip)
{
    const struct WiFiFirmwareFiles *files = WiFiFirmwareGet();
    if (!files) {
        return FALSE;
    }
    const uint8_t *fw_bin = files->file[0].data, *fw_clm = files->file[1].data, *fw_txt = files->file[2].data;
    const ULONG bin_size = files->file[0].size, clm_size = files->file[1].size, size = files->file[2].size;

    uint8_t *nv = wifi_alloc(size + 16, 1);
    ULONG src = 0, dst = 0, words;

    if (chip->c_ChipID != 0x4345 || !nv) {
        wifi_free(nv);
        return FALSE;
    }
    chip->c_FirmwareBase = (APTR)fw_bin;
    chip->c_FirmwareSize = bin_size;
    chip->c_CLMBase = (APTR)fw_clm;
    chip->c_CLMSize = clm_size;

    /* Lines "name=value" separated by zeros, no comments and blank lines; then the number of words and its complement */
    while (src < size)
    {
        while (src < size && (fw_txt[src] == ' ' || fw_txt[src] == '\t' || fw_txt[src] == '\n' || fw_txt[src] == '\r')) src++;
        if (src >= size) break;
        if (fw_txt[src] == '#') { while (src < size && fw_txt[src] != '\n') src++; continue; }
        while (src < size && fw_txt[src] != '\n' && fw_txt[src] != '\r') nv[dst++] = fw_txt[src++];
        while (dst && nv[dst - 1] == ' ') dst--;
        nv[dst++] = 0;
    }
    nv[dst++] = 0;
    while (dst & 3) nv[dst++] = 0;
    words = dst / 4;
    words = (words & 0xffff) | (~words << 16);
    nv[dst++] = words; nv[dst++] = words >> 8; nv[dst++] = words >> 16; nv[dst++] = words >> 24;
    chip->c_ConfigBase = nv;
    chip->c_ConfigSize = dst;
    return TRUE;
}

extern uint8_t wifi_station[6];
int WiFiControlInit(struct SDIO *);

static const char *result="WIFI E3 PAYLOAD";
const char *radio_result(void){return result;}
struct SDIO *radio_boot(const struct RadioPlatform *platform,const void *blob,size_t bytes,const uint8_t *mac){
    static struct WiFiBase base;
    static int attempted;
    uintptr_t host=radio_controller(platform);
    if(!host || attempted || !platform->alloc || !platform->release ||
       !mac || (mac[0]&1) || !(mac[0]|mac[1]|mac[2]|mac[3]|mac[4]|mac[5]) || ((uintptr_t)blob&3) ||
       !WiFiFirmwareSetInitramfs(blob,bytes))return NULL;
    attempted=1;
    ops=*platform;
    result="WIFI E4 POWER";
    if(!radio_prepare(&ops,&base.w_SDIOClock)){result=radio_power_error();return NULL;}
    for(unsigned i=0;i<6;i++)wifi_station[i]=mac[i];
    base.w_SDIOBase=(void*)host;
    result="WIFI E5 SDIO";
    struct SDIO *s=sdio_init(&base);
    if(!s)return NULL;
    result="WIFI E6 CHIP";
    if(!chip_init(s))return NULL;
    result="WIFI E7 CONTROL";
    if(WiFiControlInit(s))return NULL;
    result="WIFI RADIO OK";
    base.w_SDIO=s;
    return s;
}
