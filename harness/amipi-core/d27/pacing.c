/* SPDX-License-Identifier: MPL-2.0
 * RAM-only OS4 diagnostic. Report DOS clock and PPC TB deltas separately. */
#include <exec/execbase.h>
#include <dos/dos.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/graphics.h>
#include <stdint.h>
#include "scan.h"
#include "card-base.h"
#define RTG ((volatile uint32_t *)0xf70160)
static unsigned now(void){
    unsigned t;
    __asm__ volatile("mftb %0":"=r"(t)::"memory");
    return t;
}
static unsigned stamp(struct DOSIFace *d){
    struct DateStamp t;
    d->DateStamp(d,&t);
    return (t.ds_Days*1440u+t.ds_Minute)*60u*TICKS_PER_SECOND+t.ds_Tick;
}
int _start(char *args,int length,struct ExecBase *sys){
    if(RTG[0]!=SCAN_ID)return 10;
    struct ExecIFace *e=(struct ExecIFace *)sys->MainInterface;
    struct Library *dos=e->OpenLibrary(e,"dos.library",50);
    struct Library *gfx=e->OpenLibrary(e,"graphics.library",50);
    struct DOSIFace *d=dos?(void*)e->GetInterface(e,dos,"main",1,0):0;
    struct GraphicsIFace *g=gfx?(void*)e->GetInterface(e,gfx,"main",1,0):0;
    struct Library *card=e->OpenLibrary(e,"AmigaPPCRTG.card",53);
    struct card_base *base=(void*)card;
    int rc=20;
    if(d && g && card && card->lib_Version==53 && (card->lib_Revision==5 || card->lib_Revision==6) &&
       card->lib_PosSize>=sizeof(*base) && base->exec==e && base->owner &&
       base->owner->CardBase==(void*)card && base->owner->WaitVerticalSync){
        struct BoardInfo *board=base->owner;
        board->WaitVerticalSync(board,0);
        unsigned begin=now(),first=RTG[1];
        for(unsigned i=0;i<60;i++)board->WaitVerticalSync(board,0);
        unsigned result[]={now()-begin,RTG[1]-first};
        d->VPrintf(d,"Card60 TB %lu scans %lu\n",result);
        rc=0;
        g->WaitTOF(g);
        unsigned a=stamp(d),t=now(),seq=RTG[1];
        for(unsigned i=0;i<120;i++)g->WaitTOF(g);
        unsigned u=now(),frames=RTG[1]-seq,b=stamp(d);
        d->Delay(d,100);
        unsigned v=now(),c=stamp(d);
        unsigned r[]={sys->VBlankFrequency,TICKS_PER_SECOND,b-a,u-t,c-b,v-u,frames};
        d->VPrintf(d,"vblank %lu ticks/sec %lu WaitTOF120 DOS %lu TB %lu Delay100 DOS %lu TB %lu scans %lu\n",r);
    }
    if(card)e->CloseLibrary(e,card);
    if(g)e->DropInterface(e,(struct Interface *)g);
    if(d)e->DropInterface(e,(struct Interface *)d);
    if(gfx)e->CloseLibrary(e,gfx);
    if(dos)e->CloseLibrary(e,dos);
    return rc;
}
