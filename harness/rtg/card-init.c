/* SPDX-License-Identifier: MPL-2.0 */
/* Run the production PPC driver's initialization under qemu-ppc. The test
 * supplies only the Exec allocator, a blank BoardInfo and mock MMIO. */
#include <dos/dos.h>
#include <exec/execbase.h>
#include <interfaces/exec.h>
#include "card-base.h"

static volatile uint32 registers[64] __attribute__((section(".mock_port"),aligned(4))) = {0x41505247};
static unsigned char vram[16*1024*1024] __attribute__((aligned(4096)));
static unsigned allocations;
static APTR allocate(struct ExecIFace *self, uint32 size, const struct TagItem *tags)
{
    (void)self;
    ++allocations;
    return tags && size == sizeof vram ? vram : 0;
}
static unsigned disabled;
static void disable(struct ExecIFace *self) { (void)self; ++disabled; }
static void enable(struct ExecIFace *self) { (void)self; --disabled; }
static unsigned copies;
static void copy_ram(struct ExecIFace *self, CONST_APTR from, APTR to, ULONG n)
{
    ++copies;
    for (unsigned i=0;i<n;i++) ((UBYTE*)to)[i]=((const UBYTE*)from)[i];
}
static struct ExecIFace exec = {.CopyMem=copy_ram, .AllocVecTagList=allocate, .Disable=disable, .Enable=enable};
static struct Interface iface;
static struct card_base card;
static struct BoardInfo board, other;

extern struct card_base *init(struct card_base *, BPTR, struct ExecIFace *);
extern BOOL find_card(struct Interface *, struct BoardInfo *);
extern BOOL init_card(struct Interface *, struct BoardInfo *, char **);

int check_card(void)
{
    if ((ULONG)registers != 0x00f70100) return 1;
    if (init(&card,0,&exec) != &card) return 2;
    iface.Data.LibBase = &card.library;
    if (!find_card(&iface,&board) || !init_card(&iface,&board,0)) return 3;
    if (board.MemoryBase != vram || board.MemorySize != sizeof vram || allocations != 1 ||
        registers[1] != 4095 || registers[2] != (ULONG)&vram[sizeof vram-4096]) return 4;
    if (card.owner != &board || (void *)board.CardBase != &card) return 5;
    if ((void *)board.ChipBase != &card || !card.library.lib_Node.ln_Name) return 6;
    if (card.library.lib_Version != 53 || card.library.lib_Revision != 6) return 7;
    if (init_card(&iface,&other,0)) return 8;
    if (!init_card(&iface,&board,0) || allocations != 1) return 9;
    if (board.CalculateBytesPerRow(&board,1920,RGBFB_B8G8R8A8) != 7680) return 10;
    /* firmware without the palette (older, Pi 5): no 8-bit screens, the palette is not sent */
    if (board.RGBFormats & RGBFF_CLUT) return 11;
    board.CLUT[5].Red = 1; board.CLUT[5].Green = 2; board.CLUT[5].Blue = 3;
    board.SetColorArray(&board,5,1);
    if (registers[0x84/4]) return 12;
    /* firmware that says CLUT at 0x88: 8-bit screens, palette index then colours */
    registers[0x88/4] = 0x434c5554;
    if (!init_card(&iface,&board,0) || !(board.RGBFormats & RGBFF_CLUT)) return 13;
    if (board.CalculateBytesPerRow(&board,1920,RGBFB_CLUT) != 1920) return 14;
    board.SetColorArray(&board,5,1);
    if (registers[0x80/4] != 5 || registers[0x84/4] != 0x010203 || disabled) return 15;
    if (!board.BlitRectNoMaskComplete) return 16;
    struct RenderInfo s={.Memory=vram,.BytesPerRow=64}, d={.Memory=vram+512,.BytesPerRow=64};
    for (unsigned op=0;op<16;op++) {
        for(unsigned i=0;i<512;i++) vram[i]=0xcc,vram[512+i]=0xaa;
        board.BlitRectNoMaskComplete(&board,&s,&d,0,0,0,0,32,8,op,RGBFB_R5G6B5PC);
        for(unsigned i=0;i<512;i++) if(vram[512+i]!=op*17) return 17;
    }
    if (copies!=0) return 18;
    /* Partial copy with unequal pitches. Check padding too. */
    d.BytesPerRow=80;
    for(unsigned i=0;i<1024;i++) vram[i]=i<512?i:0xff;
    board.BlitRectNoMaskComplete(&board,&s,&d,1,1,2,1,30,4,12,RGBFB_R5G6B5PC);
    for(unsigned i=0;i<512;i++) {
        unsigned y=i/80,x=i%80;
        if(vram[512+i]!=(y>=1&&y<=4&&x>=4&&x<64?(y*64+x-2)&255:255)) return 19;
    }
    /* Overlap must not use CopyMem, even for full rows. */
    board.BlitRectNoMaskComplete(&board,&s,&s,0,0,0,1,32,6,12,RGBFB_R5G6B5PC);
    for(unsigned i=0;i<384;i++) if(vram[i+64]!=(i&255)) return 20;
    if(copies!=4) return 21;
    /* A strided full-sized rectangle must reach DRAW_COPY. */
    d.Memory=vram+16384; d.BytesPerRow=64;
    board.BlitRectNoMaskComplete(&board,&s,&d,0,0,0,0,16,300,12,RGBFB_R5G6B5PC);
    if(registers[15]!=1 || registers[9]!=16384 || registers[12]!=32 || disabled) return 22;
    board.BlitRectNoMaskComplete(&board,&s,&d,0,0,0,0,32,32,12,RGBFB_R5G6B5PC);
    for(unsigned i=0;i<2048;i++) if(vram[i]!=vram[16384+i]) return 23;
    /* The row displacement changes sign. Compare with a frozen source. */
    for(unsigned rev=0;rev<2;rev++) {
        s.Memory=vram+(rev?96:0); d.Memory=vram+(rev?0:96);
        s.BytesPerRow=rev?64:96; d.BytesPerRow=rev?96:64;
        for(unsigned j=0;j<1024;j++) vram[j]=j*7+1;
        board.BlitRectNoMaskComplete(&board,&s,&d,0,0,0,0,32,9,12,RGBFB_R5G6B5PC);
        for(unsigned y=0;y<9;y++) for(unsigned x=0;x<64;x++)
            if(((UBYTE*)d.Memory)[y*d.BytesPerRow+x] !=
               (UBYTE)(((rev?96:0)+y*s.BytesPerRow+x)*7+1)) return 24;
    }
    d.Memory=vram+sizeof vram-16;
    board.BlitRectNoMaskComplete(&board,&s,&d,0,0,0,0,32,1,15,RGBFB_R5G6B5PC);
    if(vram[sizeof vram-16]) return 25;
    s.Memory=vram; d.Memory=vram+8194; s.BytesPerRow=128; d.BytesPerRow=3840;
    for(unsigned i=0;i<8192;i++)vram[i]=i*23+1;
    board.BlitRectNoMaskComplete(&board,&s,&d,0,0,0,0,64,64,12,RGBFB_R5G6B5PC);
    for(unsigned i=0;i<8192;i++)
        if(vram[8194+i/128*3840+i%128]!=vram[i])return 27;
    if(vram[8193]||vram[8194+128]||copies!=4) return 28;
    d.Memory=vram+32770;
    board.BlitRectNoMaskComplete(&board,&s,&d,0,0,0,0,64,128,12,RGBFB_R5G6B5PC);
    if(registers[8]!=0 || registers[9]!=32770 || registers[10]!=128 ||
       registers[11]!=3840 || registers[12]!=128 || registers[13]!=128 || disabled) return 26;
    return 0;
}
__asm__(".text\n.globl test_start\ntest_start:\n bl check_card\n li 0,1\n sc\n");
