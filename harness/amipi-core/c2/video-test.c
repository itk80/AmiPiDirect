/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include "video.h"
int main(void){
    struct Pi5Screen s={0};
    uint32_t m[26];
    for(unsigned i=0;i<26;i++)m[i]=fb2711[i];
    m[1]=0x80000000;
    for(unsigned i=2;i<25;i+=3+m[i+1]/4)m[i+2]=0x80000000|m[i+1];
    m[19]=0xfebcc000;m[20]=1024;m[24]=3840;
    assert(!layout2711(&s,m));
    m[19]=0xfc100000;m[20]=3840*1080;
    assert(layout2711(&s,m)==0x3c100000&&s.width==1920&&s.bytes==2);
    unsigned bad[]={0,1,2,3,4,5,6,9,10,11,14,15,18,19,23,24,25};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        unsigned j=bad[i];m[j]^=1;assert(!layout2711(&s,m));m[j]^=1;
    }
    m[19]=0xfff00000;assert(!layout2711(&s,m));
    m[19]=0x30000000;assert(!layout2711(&s,m));
}
