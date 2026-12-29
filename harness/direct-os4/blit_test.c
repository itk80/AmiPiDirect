/* SPDX-License-Identifier: MPL-2.0 */
#include "blit.h"
#include <assert.h>
static uint16_t ram[32];
static uint16_t rd(uint32_t a) { assert(a<64); return ram[a>>1]; }
static void wr(uint32_t a,uint16_t v) { assert(a<64); ram[a>>1]=v; }
int main(void)
{
    uint8_t r[512]={0};
    for (unsigned i=0;i<256;i++)
        for (unsigned j=0;j<8;j++)
            assert((logic16(i,j>>2,j>>1,j)&1)==((i>>j)&1));
    bw16(r,0x40,0x09f0);
    bw16(r,0x44,0xffff);
    bw16(r,0x46,0xff00);
    bw16(r,0x56,16);
    bw16(r,0x66,2);
    ram[0]=0xabcd; ram[1]=0x1234; ram[2]=0x5555; ram[3]=0x8765;
    assert(area_blit(r,2,2,rd,wr));
    assert(ram[8]==0xabcd && ram[9]==0x1200 && ram[10]==0);
    assert(ram[11]==0x5555 && ram[12]==0x8700);
    assert(shift16(0xabcd,0x1234,4,0)==0xd123);
    assert(shift16(0xabcd,0x1234,4,1)==0x234a);
    bw16(r,0x42,2);
    bw16(r,0x52,4);
    bw16(r,0x56,6);
    bw16(r,0x46,0xffff);
    assert(area_blit(r,3,1,rd,wr));
    assert(ram[3]==0x5555 && ram[2]==0x1234 && ram[1]==0xabcd);
    assert(!area_blit(r,2048,32768,rd,wr));
    bw16(r,0x54,0);
    for (unsigned oct=0;oct<8;oct++) {
        for (int i=0;i<32;i++) ram[i]=0;
        bw16(r,0x40,0x8bca);
        bw16(r,0x42,1|(oct<<2));
        bw16(r,0x52,0); bw16(r,0x64,-8); bw16(r,0x62,8);
        bw16(r,0x60,4); bw16(r,0x4a,32); bw16(r,0x56,32);
        bw16(r,0x74,0x8000); bw16(r,0x72,0xffff);
        assert(area_blit(r,2,5,rd,wr));
        int dx=oct&4?4:2, dy=6-dx;
        if (oct&(oct&4?1:2)) dx=-dx;
        if (oct&(oct&4?2:1)) dy=-dy;
        assert(ram[16]&128);
        assert(ram[16+dy*2]&(0x8000>>(8+dx)));
    }
    /* Horizontal line crosses a word boundary. Test texture bit order
     * and suppression of repeated pixels in one scanline. */
    for (unsigned single=0;single<=2;single+=2) {
        ram[0]=ram[1]=0;
        bw16(r,0x40,0xfbca);
        bw16(r,0x42,0x51|single);
        bw16(r,0x52,0xfffa); bw16(r,0x62,0);
        bw16(r,0x4a,0); bw16(r,0x56,0);
        bw16(r,0x72,0x4001);
        assert(area_blit(r,2,4,rd,wr));
        assert(ram[0]==1 && ram[1]==(single?0:0x4000));
        assert(!area_blit(r,1,4,rd,wr));
    }
    return 0;
}
