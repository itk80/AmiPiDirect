/* SPDX-License-Identifier: MPL-2.0 */
/* Production guest objects, with mock Direct ports and just enough Exec for init. */
#include <dos/dos.h>
#include <exec/execbase.h>
#include <interfaces/exec.h>

static volatile uint32 ports[256] __attribute__((section(".mock_sd"),aligned(4)));
static uint32 storage[8192];
static struct Library lib;
static struct Interface api;
static void semaphore(struct ExecIFace *s, struct SignalSemaphore *m) {}
static void list(struct ExecIFace *s, struct List *l) {}
static struct Library *openlib(struct ExecIFace *s, CONST_STRPTR name, ULONG version) { return &lib; }
static struct Interface *get(struct ExecIFace *s, struct Library *l, CONST_STRPTR name,
                             ULONG version, const struct TagItem *tags) { return &api; }
static struct ExecIFace exec = {.InitSemaphore=semaphore,.NewList=list,
                               .OpenLibrary=openlib,.GetInterface=get};
extern void *init(void *, BPTR, struct ExecIFace *);
extern int probe_nv(const char *,unsigned);

int check_ports(void) {
    volatile uint32 *net = ports+0x200/4;
    if ((ULONG)ports != 0xf70000 || probe_nv("",0)!=5) return 1;
    ports[28]=999952896; ports[29]=6; ports[32]=0x010802;
    if (probe_nv("",0)!=5) return 2;
    ports[29]=7;
    if (probe_nv("",0)!=0) return 3;
    if (probe_nv("RW",2)!=5) return 8;
    ports[29]=8;
    if (probe_nv(" RW\n",4) || probe_nv("",0) || probe_nv("X",1)!=5) return 9;
    if (init(storage,0,&exec)) return 4;
    net[0]=0x41505746;
    if (init(storage,0,&exec)) return 5;
    net[7]=1;
    if (init(storage,0,&exec)!=storage) return 6;
    net[7]=5;
    if (init(storage,0,&exec)!=storage) return 7;
    return 0;
}
__asm__(".text\n.globl test_start\ntest_start:\n bl check_ports\n li 0,1\n sc\n");
