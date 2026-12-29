/* SPDX-License-Identifier: MPL-2.0 */
#include <exec/execbase.h>
#include <dos/dos.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <stdint.h>
#include <exec/exectags.h>
#include <utility/tagitem.h>
#include "card-base.h"
#include "scan.h"
#define RTG ((volatile uint32_t *)0xf70160)
/* Single test window. Keep callback code resident after restoring the slot
 * in case P96 has already fetched its address. */
static volatile unsigned calls,active;
static __typeof__(((struct BoardInfo*)0)->WaitVerticalSync) old;
static void bypass(struct BoardInfo *b,BOOL end){
    if(active)calls++;
    else old(b,end);
}
int _start(char *args,int length,struct ExecBase *sys){
    struct ExecIFace *e=(void*)sys->MainInterface;
    if(RTG[0]!=SCAN_ID)return 10;
    struct Library *dos=e->OpenLibrary(e,"dos.library",50);
    struct DOSIFace *d=dos?(void*)e->GetInterface(e,dos,"main",1,0):0;
    struct Library *card=e->OpenLibrary(e,"AmigaPPCRTG.card",53);
    struct card_base *b=(void*)card;
    int rc=20;
    if(!d || !card || card->lib_Version!=53 || card->lib_Revision!=5 ||
        card->lib_PosSize<sizeof(*b) || b->exec!=e || !b->owner ||
        b->owner->CardBase!=(struct CardBase*)card || !b->owner->WaitVerticalSync ||
        b->owner->MemorySize!=16*1024*1024)goto done;
    e->Forbid(e);
    if(!e->FindSemaphore(e,"AmiPi.D27.Sync")){
        e->Permit(e);
        goto done;
    }
    old=b->owner->WaitVerticalSync;
    active=1;
    b->owner->WaitVerticalSync=bypass;
    e->Permit(e);
    d->PutStr(d,"D28 active\n");
    d->Delay(d,2100);
    e->Forbid(e);
    active=0;
    if(b->owner->WaitVerticalSync==bypass)b->owner->WaitVerticalSync=old;
    e->Permit(e);
    unsigned r[]={calls,b->owner->WaitVerticalSync==old};
    d->VPrintf(d,"D28 skipped %lu restored %lu\n",r);
    d->FFlush(d,d->Output(d));
    for(;;)e->Wait(e,0);
done:
    if(card)e->CloseLibrary(e,card);
    if(d)e->DropInterface(e,(void*)d);
    if(dos)e->CloseLibrary(e,dos);
    return rc;
}
