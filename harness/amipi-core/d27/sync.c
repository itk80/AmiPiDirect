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
#define NAME "AmiPi.D27.Sync"
static __typeof__(((struct BoardInfo*)0)->WaitVerticalSync) old;
static struct ExecIFace *exec;
#include "direct-scan.h"
static struct DirectStats st;
static void sync27(struct BoardInfo *b,BOOL end){
    st.calls++;
    if(!wait_direct_scan(exec,&st)){
        old(b,end);
    }
    st.seq=RTG[1];
}
int _start(char *args,int length,struct ExecBase *sys){
    struct ExecIFace *e=(void*)sys->MainInterface;
    if(RTG[0]!=SCAN_ID)return 10;
    struct Library *dos=e->OpenLibrary(e,"dos.library",50);
    struct DOSIFace *d=dos?(void*)e->GetInterface(e,dos,"main",1,0):0;
    struct Library *card=e->OpenLibrary(e,"AmigaPPCRTG.card",53);
    struct card_base *b=(void*)card;
    int rc=20;
    if(!d || !card || card->lib_Version!=53 || (card->lib_Revision!=5 && card->lib_Revision!=6) ||
        card->lib_PosSize<sizeof(*b) || b->exec!=e || !b->owner ||
        b->owner->CardBase!=(struct CardBase*)card || !b->owner->WaitVerticalSync ||
        b->owner->MemorySize!=16*1024*1024)goto done;
    e->InitSemaphore(e,&st.lock);
    st.lock.ss_Link.ln_Name=NAME;
    e->Forbid(e);
    struct DirectStats *s=(void*)e->FindSemaphore(e,NAME);
    if(!s){
        exec=e;
        old=b->owner->WaitVerticalSync;
        b->owner->WaitVerticalSync=sync27;
        e->AddSemaphore(e,&st.lock);
        e->Permit(e);
        for(;;)e->Wait(e,0);
    }
    e->Permit(e);
    unsigned r[]={s->calls,s->timeout,s->seq,RTG[1],s->offline,s->resource,s->late};
    d->VPrintf(d,"D27 card %lu timeout %lu seq %lu current %lu offline %lu resource %lu late %lu\n",r);
    rc=0;
done:
    if(card)e->CloseLibrary(e,card);
    if(d)e->DropInterface(e,(void*)d);
    if(dos)e->CloseLibrary(e,dos);
    return rc;
}
