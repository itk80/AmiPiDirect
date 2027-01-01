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
#ifdef CM4_WINDOW
    /* CM4 has no D27 scan register. Check the Direct monitor and board. */
    const volatile uint32_t *mon=(void*)0xf70400;
    if(mon[0]!=0x41504d4e || mon[16]!=0x416d6950 || mon[17]!=0x69204469 ||
       mon[18]!=0x72656374 || mon[19]!=0x204f5334 || mon[20]!=0x20434d34)return 10;
    static struct SignalSemaphore lock;
#else
    if(RTG[0]!=SCAN_ID)return 10;
#endif
    struct Library *dos=e->OpenLibrary(e,"dos.library",50);
    struct DOSIFace *d=dos?(void*)e->GetInterface(e,dos,"main",1,0):0;
    struct Library *card=e->OpenLibrary(e,"AmigaPPCRTG.card",53);
    struct card_base *b=(void*)card;
    int rc=20;
    if(!d || !card || card->lib_Version!=53 || (card->lib_Revision!=5 && card->lib_Revision!=6) ||
        card->lib_PosSize<sizeof(*b) || b->exec!=e || !b->owner ||
        b->owner->CardBase!=(struct CardBase*)card || !b->owner->WaitVerticalSync ||
        b->owner->MemorySize!=16*1024*1024)goto done;
#ifdef CM4_WINDOW
    e->InitSemaphore(e,&lock);
    lock.ss_Link.ln_Name="AmiPi.CM4.Window";
    e->Forbid(e);
    if(e->FindSemaphore(e,lock.ss_Link.ln_Name) || e->FindSemaphore(e,"AmiPi.D27.Sync")){
        e->Permit(e);
        goto done;
    }
    e->AddSemaphore(e,&lock);
#else
    e->Forbid(e);
    if(!e->FindSemaphore(e,"AmiPi.D27.Sync")){
        e->Permit(e);
        goto done;
    }
#endif
    old=b->owner->WaitVerticalSync;
    active=1;
    b->owner->WaitVerticalSync=bypass;
    e->Permit(e);
#ifdef CM4_WINDOW
    BPTR log=d->Open(d,"RAM:AmiPi-CM4-D28-window.log",MODE_NEWFILE);
    BPTR prev=log?d->SelectOutput(d,log):0;
#endif
    d->PutStr(d,"D28 active\n");
#ifdef CM4_WINDOW
    d->FFlush(d,d->Output(d));
    d->Delay(d,2700);
#else
    d->Delay(d,2100);
#endif
    e->Forbid(e);
    active=0;
    if(b->owner->WaitVerticalSync==bypass)b->owner->WaitVerticalSync=old;
#ifdef CM4_WINDOW
    if(b->owner->WaitVerticalSync==old)e->RemSemaphore(e,&lock);
#endif
    e->Permit(e);
    unsigned r[]={calls,b->owner->WaitVerticalSync==old};
    d->VPrintf(d,"D28 skipped %lu restored %lu\n",r);
    d->FFlush(d,d->Output(d));
#ifdef CM4_WINDOW
    if(log){d->SelectOutput(d,prev);d->Close(d,log);}
#endif
    for(;;)e->Wait(e,0);
done:
    if(card)e->CloseLibrary(e,card);
    if(d)e->DropInterface(e,(void*)d);
    if(dos)e->CloseLibrary(e,dos);
    return rc;
}
