/* SPDX-License-Identifier: MPL-2.0
 * RAM-only test. Touch a single owned, locked page above the old 960 MiB boundary. */
#include <dos/dos.h>
#include <exec/execbase.h>
#include <exec/exectags.h>
#include <exec/memory.h>
#include <utility/tagitem.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <stdint.h>
int _start(char *args,int len,struct ExecBase *sys){
    struct ExecIFace *e=(void*)sys->MainInterface;
    struct Library *lib=e->OpenLibrary(e,"dos.library",50);
    struct DOSIFace *d=lib?(void*)e->GetInterface(e,lib,"main",1,0):0;
    struct MMUIFace *m=(void*)e->GetInterface(e,(struct Library*)sys,"mmu",1,0);
    int rc=20;
    void *blocks[16];unsigned n=0;
    if(!d||!m)goto out;
    static const struct TagItem tags[]={{AVT_Type,MEMF_PRIVATE},{AVT_Lock,1},
        {AVT_Wait,0},{AVT_Alignment,4096},{TAG_END,0}};
    while(n<16 && e->AvailMem(e,MEMF_ANY)>(384u<<20)){
        void *base=e->AllocVecTagList(e,64u<<20,tags);
        if(!base)break;
        blocks[n++]=base;
        volatile uint32_t *p=(void*)((uintptr_t)base+(64u<<20)-4096);
        APTR stack=e->SuperState(e);
        unsigned pa=(uintptr_t)m->GetPhysicalAddress(m,(void*)p);
        if(stack)e->UserState(e,stack);
        if(pa<0x80000000u || pa>=0xa6f00000u || (pa&4095))continue;
        for(unsigned j=0;j<2;j++){
            unsigned key=pa^(j?0x55aa55aa:0xaa55aa55);
            for(unsigned k=0;k<1024;k++)p[k]=key^k;
            asm volatile("sync":::"memory");
            for(unsigned k=0;k<1024;k++)if(p[k]!=(key^k))goto out;
        }
        unsigned info[]={pa,n};
        d->VPrintf(d,"PASS D42 high PA %08lx blocks %lu 2 x 4096 bytes\n",info);
        rc=0;break;
    }
out:
    while(n)e->FreeVec(e,blocks[--n]);
    if(m)e->DropInterface(e,(struct Interface*)m);
    if(d)e->DropInterface(e,(struct Interface*)d);
    if(lib)e->CloseLibrary(e,lib);
    return rc;
}
