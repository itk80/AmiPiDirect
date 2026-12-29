/* SPDX-License-Identifier: MPL-2.0 */
#include "emmc.h"
#include <assert.h>
int main(void){
    uint8_t b[512]={'R','D','S','K',[7]=64,[18]=2};
    assert(!valid_rdb(b));
    uint32_t c=0u-0x5244534b-64-512;
    for(int i=0;i<4;i++)b[8+i]=c>>(24-8*i);
    assert(valid_rdb(b));
    b[7]=129;assert(!valid_rdb(b));
    assert(!in_drive(4096,4096,1) && in_drive(4096,4088,8));
    assert(!in_drive(1,0,8) && !in_drive(4096,0xffffffff,2));
}
