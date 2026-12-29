/* SPDX-License-Identifier: MPL-2.0
 * RAM-only OS4 diagnostic. Report DOS clock and PPC TB deltas separately. */
#include <exec/execbase.h>
#include <dos/dos.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/graphics.h>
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
    struct ExecIFace *e=(struct ExecIFace *)sys->MainInterface;
    struct Library *dos=e->OpenLibrary(e,"dos.library",50);
    struct Library *gfx=e->OpenLibrary(e,"graphics.library",50);
    struct DOSIFace *d=dos?(void*)e->GetInterface(e,dos,"main",1,0):0;
    struct GraphicsIFace *g=gfx?(void*)e->GetInterface(e,gfx,"main",1,0):0;
    if(d && g){
        g->WaitTOF(g);
        unsigned a=stamp(d),t=now();
        for(unsigned i=0;i<120;i++)g->WaitTOF(g);
        unsigned u=now(),b=stamp(d);
        d->Delay(d,100);
        unsigned v=now(),c=stamp(d);
        unsigned r[]={sys->VBlankFrequency,TICKS_PER_SECOND,b-a,u-t,c-b,v-u};
        d->VPrintf(d,"vblank %lu ticks/sec %lu WaitTOF120 DOS %lu TB %lu Delay100 DOS %lu TB %lu\n",r);
    }
    if(g)e->DropInterface(e,(struct Interface *)g);
    if(d)e->DropInterface(e,(struct Interface *)d);
    if(gfx)e->CloseLibrary(e,gfx);
    if(dos)e->CloseLibrary(e,dos);
    return g&&d?0:20;
}
