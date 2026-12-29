/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "v3d_job.h"
#include "rtg3d_protocol.h"
unsigned v71_revision;
int main(void)
{
    uint8_t* a=calloc(1,V3D_GUEST_BYTES);
    assert(a);
    for (unsigned i=0; i<8; ++i) {
        struct V3dJob j={0};
        v71_revision=i&1 ? 10 : 7;
        j.width=640; j.height=480; j.pitch=2560; j.color_format=RTG3D_BGRA8;
        j.clear=i>>1; j.color=0xff112233; j.depth=0x3f800000;
        uint32_t s[RTG3D_STATE_WORDS]={0};
        s[RTG3D_S_FLAGS]=RTG3D_GOURAUD|RTG3D_DEPTH_WRITE;
        v3dJobStart(a,&j);
        assert(a[G_BCL+2]==120 && a[G_BCL+4]==27 && a[G_BCL+3]==4);
        assert(v3dLoadLe32(a+G_UNIFORM+8)==0x42800000);
        v3dJobDraw(a,&j,s,(struct V3dJobTexture){0},0,3);
        assert(v3dLoadLe32(a+G_RECORD)==(i&1 ? 0x0420a002u : 0x04041202u));
        assert(v3dLoadLe32(a+G_RECORD+32)==V3D_GUEST_VA+G_VERTEX);
        assert(v3dLoadLe32(a+G_RECORD+24)==(V3D_GUEST_VA+G_CODE+7));
        v3dJobFinish(a,&j);
        const uint8_t *r=a+G_RCL,*t=a+G_TILE;
        assert(r[0]==121 && r[9]==121 && r[10]==2 && r[18]==121 && r[19]==1);
        assert(v3dLoadLe32(r+14)==0xff332211 && v3dLoadLe32(r+21)==0x3f800000);
        assert(t[j.tile_bytes-3]==25 && t[j.tile_bytes-2]==27 && t[j.tile_bytes-1]==18);
        assert(j.tile_bytes<=128 && r[j.rcl_bytes-1]==13);
    }
#if PI5_TILE_IO
    struct V3dJob j={.width=1920,.height=1080,.pitch=3840,.color_format=RTG3D_TARGET_RGB565_BE};
    for (unsigned mode=0;mode<8;mode++) {
        uint32_t s[RTG3D_STATE_WORDS]={0};
        j.clear=mode==1 ? 2 : mode==2 ? 1 : 0;
        j.stencil[0]=mode==5;
        v3dJobStart(a,&j);
        assert(!j.coverage[8] && !j.depth_used);
        if (mode!=6) j.coverage[8]=1u<<14;
        s[0]=mode==3 ? RTG3D_DEPTH_WRITE : mode==4 ? RTG3D_DEPTH_TEST : 0;
        v3dJobDraw(a,&j,s,(struct V3dJobTexture){0},0,3);
        s[0]=0;
        v3dJobDraw(a,&j,s,(struct V3dJobTexture){0},3,3);
        v3dJobFinish(a,&j);
        assert(j.z_skipped==(mode==0 || mode==2 || mode>=6));
        assert(j.groups_total==135);
        assert(j.groups_sent==((j.clear || j.stencil_used || mode==6) ? 135 : 1));
        const uint8_t *p=a+G_TILE+1;
        if (!(j.clear&1)) { assert(*p==30); p+=13; }
        if (!j.z_skipped && !(j.clear&2)) { assert(*p==30 && p[1]==9); p+=13; }
        if (j.stencil_used) p+=13;
        assert(*p==26 && p[5]==29);
        p+=18;
        if (!j.z_skipped) { assert(*p==29 && p[1]==9); p+=13; }
        if (j.stencil_used) p+=13;
        assert(*p==25);
    }
    puts("PASS supertiles and Z packets across colour, mixed depth, stencil and clear jobs");
#endif
    free(a);
    puts("PASS V3D 7.1.7/10 BCL, RCL, shader state, tile lists and clear masks");
}
