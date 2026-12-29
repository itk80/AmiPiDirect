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
static struct ExecIFace exec = {.AllocVecTagList=allocate, .Disable=disable, .Enable=enable};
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
    if (card.library.lib_Version != 53 || card.library.lib_Revision != 5) return 7;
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
    return 0;
}
__asm__(".text\n.globl test_start\ntest_start:\n bl check_card\n li 0,1\n sc\n");
