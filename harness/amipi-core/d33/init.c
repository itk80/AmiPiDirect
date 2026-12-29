/* SPDX-License-Identifier: MPL-2.0
 * Direct OS4 only. Run after SoftComposite, which remains the fallback.
 * Do not unload a process owning a graphics.library method. */
#include <exec/execbase.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <stdint.h>
#include "../d27/scan.h"
extern int open_usb(char *,int,struct ExecBase *);
extern int install_composite(char *,int,struct ExecBase *);
int _start(char *args,int len,struct ExecBase *sys){
    struct ExecIFace *e=(void*)sys->MainInterface;
    volatile uint32_t *rtg=(void*)0xf70100;
    if(rtg[SCAN_PORT/4]!=SCAN_ID)return 0;
    int composite=rtg[0xa0/4]==0x43353635;
    e->Forbid(e);
    int resident=e->FindSemaphore(e,"AmigaPPCRTG.Composite")!=0;
    int old=e->FindSemaphore(e,"AmiPi.D27.Sync")!=0;
    int soft=e->FindSemaphore(e,"AmigaPPCRTG.SoftComposite")!=0;
    e->Permit(e);
    if(len>0 && args[0]=='s'){
        struct Library *lib=e->OpenLibrary(e,"dos.library",50);
        struct DOSIFace *d=lib?(void*)e->GetInterface(e,lib,"main",1,0):0;
        unsigned a[]={rtg[SCAN_PORT/4+1],old,composite,resident,soft};
        if(d){
            d->VPrintf(d,"Direct scan %lu D27Sync %lu C565 %lu Composite %lu SoftComposite %lu\n",a);
            e->DropInterface(e,(void*)d);
        }
        if(lib)e->CloseLibrary(e,lib);
        return (resident && !old)?0:5;
    }
    int usb=open_usb(args,len,sys);
    if(composite && !resident)return install_composite(args,len,sys);
    return usb;
}
