/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include <string.h>
#include "../../../Hardware/raspi/monitor4.h"
int main(void){
    uint8_t b[MON4_SIZE];
    uint32_t m[8]={0},old[8];
    const uint32_t expected[]={0,1,47821,0,1500000000,1499980000,890000,0xb03140};
    request4(b);
    if(v3dLoadLe32(b)!=124 || b[120] || publish4(b,m))return 1;
    v3dStoreLe32(b+4,0x80000000u);
    unsigned p=8;
    for(unsigned i=2;i<8;i++){
        unsigned n=(i==3 || i==7)?4:8;
        if(v3dLoadLe32(b+p+12)!=(i==4||i==5?3:i==6?1:0))return 2;
        v3dStoreLe32(b+p+8,0x80000000u+n);
        v3dStoreLe32(b+p+8+n,expected[i]);
        p+=12+n;
    }
    if(!publish4(b,m) || memcmp(m,expected,sizeof m))return 3;
    memcpy(old,m,sizeof m);
    for(unsigned i=0;i<120;i+=4){
        if(i==24 || i==40 || i==60 || i==80 || i==100 || i==116)continue;
        b[i]^=1;
        if(publish4(b,m) || memcmp(m,old,sizeof m))return 4;
        b[i]^=1;
    }
    if(!publish4(b,m) || m[1]!=2)return 5;
    puts("CM4 monitor: complete samples only, malformed responses rejected");
    return 0;
}
