/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include "../../Hardware/raspi/v3d_job.h"
#define PI5_TEST_BIN_LIMIT 1
#include "../../Hardware/bcm2712/v71_bin.h"
int main(void)
{
    static uint8_t arena[G_TILE+2];
    arena[G_TILE]=125; arena[G_TILE+1]=30;
    assert(v71TileHead(arena)==0x7d1e);
    arena[G_TILE]=0;
    assert(v71TileHead(arena)==0x001e);
    unsigned once=0;
    assert(testBinBytes(6,&once)==2097152 && once==0);
    assert(testBinBytes(3072,&once)==65536 && once==1);
    assert(testBinBytes(3072,&once)==2097152 && once==1);
    unsigned addr=0;
    struct BinState s={0};
    assert(binStep(&s,0,45,45,&addr)==BIN_WAIT);
    assert(binStep(&s,2,45,46,&addr)==BIN_RENDER);
    assert(binStep(&s,6,255,0,&addr)==BIN_DROP && !s.used);
    s=(struct BinState){0};
    for (unsigned i=0;i<3;i++) {
        assert(binStep(&s,4,0,0,&addr)==BIN_FEED);
        assert(addr==V3D_GUEST_VA+V71_SPILL+i*V71_BLOCK);
        assert(addr+V71_BLOCK+V71_RESERVE<=V3D_GUEST_VA+G_STENCIL);
    }
    assert(binStep(&s,8,0,0,&addr)==BIN_WAIT);
    assert(binStep(&s,10,0,1,&addr)==BIN_DROP);
    assert(binStep(&s,10,0,0,&addr)==BIN_FAULT);
    assert(binStep(&s,26,0,1,&addr)==BIN_FAULT);
    assert(binStep(&s,42,0,1,&addr)==BIN_FAULT);
    assert(binStep(&s,12,0,0,&addr)==BIN_FAULT);
    assert(binStep(&s,2,0,1,&addr)==BIN_DROP);
    assert(binStep(&s,4,0,0,&addr)==BIN_FAULT && s.used==3*V71_BLOCK);
    s=(struct BinState){0};
    assert(binStep(&s,2,1,2,&addr)==BIN_RENDER);
    assert(binStep(&s,2,1,1,&addr)==BIN_FAULT);
    assert(binStep(&s,14,1,2,&addr)==BIN_FAULT && !s.used);
    puts("PASS CT0 SPILLUSE+FLDONE, completion race, counter wrap, bounded overflow, reserve, drain, next job, fault");
}
