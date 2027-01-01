/* SPDX-License-Identifier: MPL-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
_Alignas(8) static uint8_t ram[4097*4096],ref[16384];
#define AT(pa) (ram+(pa))
static unsigned video_translate(unsigned a){return a>0x1000000?0:0x1001000-a;}
#define DIRECT_GPU_PAGES
#include "rtg.h"
#include "scan.h"
static struct Video v;
static void reg(unsigned n,unsigned val){video_io(&v,n*4,val,1);}
int main(void){
    assert(video_io(&v,0,0,0)==0x41505247);
    reg(1,4096);reg(2,4096);assert(!v.mapped && !v.reg[2]);
    for(unsigned i=0;i<4096;i++){
        reg(1,i);reg(2,4096*(i+1));assert(v.reg[2]);
    }
    assert(v.mapped==4096);
    reg(3,1920<<16|1080);reg(4,16);reg(5,3840);reg(6,0);reg(7,1);
    assert(v.reg[7]);
    reg(6,VR_BYTES-4);reg(7,1);assert(!v.reg[7]);
    for(unsigned i=0;i<sizeof ref;i++)*pixel(&v,i)=ref[i]=(i*19+i/256)&255;
    for(unsigned op=1;op<=4;op++){
        reg(8,4000);reg(9,4088);reg(10,512);reg(11,512);
        reg(12,480);reg(13,17);reg(14,0x1234abcd);reg(15,op);
        assert(v.reg[15]);
        for(int y=16;y>=0;y--){
            uint8_t *d=ref+4088+y*512;
            if(op==1)memmove(d,d-88,480);
            else for(int i=0;i<480;i++){
                if(op==4)d[i]^=255;
                else d[i]=op==2?((uint8_t[]){0xab,0xcd})[i%2]:
                    ((uint8_t[]){0x12,0x34,0xab,0xcd})[i%4];
            }
        }
        for(unsigned i=0;i<sizeof ref;i++)assert(*pixel(&v,i)==ref[i]);
    }
    _Alignas(8) uint8_t line[3848];
    reg(3,1920<<16|1);reg(4,16);reg(5,3840);reg(6,4088);reg(7,1);
    memset(line,0xa5,sizeof line);
    assert(scan_rows(&v,line,1920,1,3848,2,0,1)==~0u);
    assert(!memcmp(line,ref+4088,3840) && line[3840]==0xa5);
    /* Exercise every 8-byte head/tail of the RGB565PC display loop and
     * the two page fragments on an unaligned framebuffer line. */
    for(unsigned head=0;head<=128;head+=8){
        for(unsigned bytes=8;bytes<=3840;bytes+=8){
            reg(3,(bytes/2)<<16|1);reg(6,4096-head);reg(7,1);
            memset(line,0xa5,sizeof line);
            assert(scan_rows(&v,line,bytes/2,1,3848,2,0,1)==~0u);
            assert(!memcmp(line,ref+4096-head,bytes)&&line[bytes]==0xa5);
        }
    }
    uint8_t surface[32];
    memset(surface,0xa5,sizeof surface);
    reg(3,3<<16|2);reg(4,16);reg(5,8);reg(6,4094);reg(7,1);
    const uint8_t rgb[]={0,248,224,7,31,0};
    for(unsigned i=0;i<6;i++)*pixel(&v,4094+i)=rgb[i];
    assert(scan_rows(&v,surface,3,2,16,4,0,1)==1);
    const uint8_t bgra[]={0,0,255,255,0,255,0,255,255,0,0,255};
    assert(!memcmp(surface,bgra,12) && surface[12]==0xa5 && surface[16]==0xa5);
    assert(scan_rows(&v,surface,3,2,16,4,1,1)==~0u);
    assert(scan_rows(&v,surface,3,2,8,2,0,2)==~0u && !memcmp(surface,rgb,6));
    assert(!scan_rows(&v,surface,3,2,5,2,0,1));
    assert(scan_rows(&v,surface,2,1,8,4,0,2)==~0u && !memcmp(surface,bgra,4));
    reg(6,1);reg(7,1);assert(!scan_rows(&v,surface,3,2,8,2,0,1));
    puts("PASS D12.3 RGB565PC / BGRA, pitch, scaling, partial scan, page crossing");
    reg(11,479);reg(15,4);assert(!v.reg[15]);
    reg(11,~0u);reg(13,~0u);reg(15,4);assert(!v.reg[15]);
    reg(1,0);reg(2,1);assert(v.mapped==4095 && !v.reg[2]);
    assert(!gpu_pages[0]);
    for(unsigned i=1;i<4096;i++)assert(gpu_pages[i]==AT(v.page[i]));
    reg(2,8192);assert(v.mapped==4096 && gpu_pages[0]==AT(video_translate(8192)));
    reg(2,4096);assert(v.mapped==4096 && gpu_pages[0]==AT(video_translate(4096)));
    reg(1,4096);reg(2,0);assert(v.mapped==4096 && gpu_pages[0]==AT(video_translate(4096)));
    puts("PASS Direct GPU pages, remap, invalidation and bounds");
    assert(v.draws==4 && v.rejected==2);
    for(unsigned i=0;i<sizeof ref;i++)*pixel(&v,i)=ref[i]=(i*19+i/256)&255;
    for(unsigned shift=0;shift<40;shift+=8)for(unsigned rev=0;rev<2;rev++){
        unsigned a=4080+(rev?shift:0),b=4080+(rev?0:shift);
        reg(8,a);reg(9,b);reg(10,9216);reg(11,9216);
        reg(12,9208);reg(13,1);reg(15,1);assert(v.reg[15]);
        memmove(ref+b,ref+a,9208);
        for(unsigned i=0;i<sizeof ref;i++)assert(*pixel(&v,i)==ref[i]);
    }
#if defined(CM4_RUN) || defined(CORE_2712)
    for(unsigned shift=0;shift<=33;shift++)for(unsigned rev=0;rev<2;rev++){
        for(unsigned vertical=0;vertical<2;vertical++){
            unsigned delta=shift+vertical*3840;
            unsigned a=2039+(rev?delta:0),b=2039+(rev?0:delta);
            reg(8,a);reg(9,b);reg(10,3840);reg(11,3840);
            reg(12,2048);reg(13,3);reg(15,1);assert(v.reg[15]);
            for(unsigned i=0;i<3;i++){
                unsigned offset=(b>a?2-i:i)*3840;
                memmove(ref+b+offset,ref+a+offset,2048);
            }
            for(unsigned i=0;i<sizeof ref;i++)assert(*pixel(&v,i)==ref[i]);
        }
    }
    puts("PASS CM4 horizontal/vertical overlap, unaligned page splits and guards");
#endif
    puts("PASS D26 bidirectional multi-page overlap on reversed pages");
    puts("PASS D11 pages, mode bounds, copy overlap, fills, invert, pitch");
}
