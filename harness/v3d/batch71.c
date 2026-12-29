/* SPDX-License-Identifier: MPL-2.0 */
/* Check the actual guest parser, BCL ranges and private vertex stream. */
#define main guest_main
#include "guest_test.c"
#undef main
#include "../../Hardware/bcm2712/v71_bin.h"
static void drained(uint8_t *a)
{
    memset(a+G_COLOR,0xcc,640*480*4);
    v3d_guest_io.result=V71_DRAINED;
}
unsigned v71_revision = 10;
static unsigned total;
static void checkRange(uint8_t *a)
{
    CHECK(v3d_guest_io.draws==1);
    unsigned n=v3d_guest_io.vertices;
    CHECK(n && n<=G_MAX_VERTICES && !(n%3));
    total+=n;
    uint8_t *b=a+G_BCL+v3d_guest_io.bcl_bytes-11;
    CHECK(b[0]==36 && b[1]==4 && le32(b+2)==n && le32(b+6)==0);
    for(unsigned k=0;k<3;k++) CHECK(le32(a+G_RECORD+44+k*16)==n-1);
    for(unsigned i=0;i<n;i++) {
        unsigned c=((total-n+i)&255);
        CHECK(le32(a+G_VERTEX+i*40+16)==v3dFloatRatio(c,255));
    }
}
static void fill(unsigned n, unsigned wide)
{
    for(unsigned i=0;i<n;i++) {
        float x=i%3==1?(wide?575:25):10;
        float y=i%3==2?(wide?415:25):10;
        enc_vertex((uint32_t*)(guest+0x4000+i*32),x,y,.5f,1,0,0,0xff000000|((i&255)<<16));
    }
}
int main(void)
{
    guest=calloc(1,4*1024*1024);vram=calloc(1,RTG3D_VIDEO_BYTES);
    CHECK(guest&&vram);
    for(unsigned i=0;i<4096;i++) pages[i]=vram+i*4096;
    unsigned target[]={0,640,480,2560,RTG3D_BGRA8};
    CHECK(!raw(RTG3D_SET_TARGET,target,5));
    unsigned draw[]={RTG3D_TRIANGLES,1200,0x4000,0,0};
    job_hook=checkRange;
    fill(1200,0);
    CHECK(!raw(RTG3D_DRAW,draw,5)&&!raw(RTG3D_FLUSH,NULL,0));
    CHECK(jobs==1 && total==1200 && rtg3dV3dQuery(0x7140)==1);
    CHECK(rtg3dV3dQuery(0x7122)==400 && rtg3dV3dQuery(0x7130)==3);
    total=0; draw[1]=3075; fill(3075,0);
    CHECK(!raw(RTG3D_DRAW,draw,5)&&!raw(RTG3D_FLUSH,NULL,0));
    CHECK(jobs==3 && total==3075);
    total=0; draw[1]=360; fill(360,1);
    CHECK(!raw(RTG3D_DRAW,draw,5)&&!raw(RTG3D_FLUSH,NULL,0));
    CHECK(jobs==5 && total==360 && rtg3dV3dQuery(0x7139)==2);
    job_hook=NULL;
    fill(12,0);draw[1]=12;
    for(unsigned i=3;i<6;i++) word(0x4000+i*32,0xc1000000);
    CHECK(!raw(RTG3D_DRAW,draw,5));
    CHECK(!raw(RTG3D_DRAW,draw,5)&&!raw(RTG3D_FLUSH,NULL,0));
    CHECK(v3d_guest_io.draws==2 && v3d_guest_io.vertices==18);
    CHECK(le32(v3d_guest_io.arena+G_RECORD+44)==8 && le32(v3d_guest_io.arena+G_RECORD+256+44)==17);
    puts("PASS Pi 5 DRAW ranges: 400 triangles, 256 colours, vertex/pressure splits, skipped triangle, separate records");
    job_hook=drained;
    fill(12,0);
    memset(vram,0x55,640*480*4);
    CHECK(!raw(RTG3D_DRAW,draw,5));
    CHECK(raw(RTG3D_FLUSH,NULL,0)==RTG3D_GPU_ERROR);
    CHECK(!v3d_guest_io.abandoned);
    for(unsigned i=0;i<640*480*4;i++) CHECK(vram[i]==0x55);
    job_hook=NULL;
    CHECK(!raw(RTG3D_SET_TARGET,target,5));
    CHECK(!raw(RTG3D_DRAW,draw,5)&&!raw(RTG3D_FLUSH,NULL,0));
    puts("PASS drained binner: no copyback, next target submitted");
    free(guest);free(vram);free(fake_pt);
    return 0;
}
