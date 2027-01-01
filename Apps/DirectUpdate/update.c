/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#include <stddef.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/intuition.h>
#include <intuition/screens.h>
static const char ver[] __attribute__((used))="$VER: DirectUpdate 1.6 (01.01.2027)";
static struct DOSIFace *d;
static struct ExecIFace *e;
static struct item {
    const char *live,*next,*old,*bad;
    unsigned char hash[32];
} items[]={
#include "catalog.h"
    {0}
};
extern int sha256_vector(size_t,const unsigned char **,const size_t *,unsigned char *);
static int exists(const char *path){
    BPTR h=d->Lock(d,path,SHARED_LOCK);
    if(h) d->UnLock(d,h);
    return h!=0;
}
static int move(const char *a,const char *b){
    return d->Rename(d,a,b)!=0;
}
static int mark_ready(void){
    if(exists("SYS:DirectUpdate/Preparing"))return 0;
    BPTR h=d->Open(d,"SYS:DirectUpdate/Preparing",MODE_NEWFILE);
    if(!h) return 0;
    int ok=d->Write(d,h,ver,sizeof(ver))==sizeof(ver);
    return d->Close(d,h)&&ok&&move("SYS:DirectUpdate/Preparing","SYS:DirectUpdate/Ready");
}
static void *alloc(size_t);
static int valid(const struct item *p,const char *file){
    BPTR h=d->Open(d,file,MODE_OLDFILE);
    if(!h)return 0;
    int64_t n=d->GetFileSize(d,h);
    unsigned char *buf=n>0 && n<=33554432?alloc(n):NULL;
    unsigned char extra,hash[32];
    int ok=buf && d->Read(d,h,buf,n)==n && d->Read(d,h,&extra,1)==0;
    d->Close(d,h);
    const unsigned char *ptr=buf;
    size_t size=n;
    if(ok)ok=!sha256_vector(1,&ptr,&size,hash);
    if(buf)e->FreeVec(e,buf);
    if(!ok)return 0;
    for(unsigned j=0;j<32;j++)if(p->hash[j]!=hash[j])return 0;
    return 1;
}
static unsigned active=~0u;
static int enabled(const struct item *p){
    unsigned i=p-items,serial=sizeof(items)/sizeof(items[0])-3;
    if(i!=serial && !(active&(1u<<(i>serial?0:i))))return 0;
    return p<items+5 || p==items+sizeof(items)/sizeof(items[0])-3 || exists(p->live)||exists(p->old)||exists(p->next)||exists(p->bad);
}
#define INCLUDED(p) enabled(p)
static int desktop_ready(void){
    struct Library *lib=e->OpenLibrary(e,"intuition.library",50);
    if(!lib) return 0;
    struct IntuitionIFace *i=(void *)e->GetInterface(e,lib,"main",1,0);
    int ok=0;
    if(i){
        for(int j=0;j<50&&!ok;j++){
            struct Screen *s=i->LockPubScreen(i,"Workbench");
            if(s){
                ULONG lock=i->LockIBase(i,0);
                for(struct Window *w=s->FirstWindow;w;w=w->NextWindow)
                    if(w->Flags & WFLG_WBENCHWINDOW){ok=1;break;}
                i->UnlockIBase(i,lock);
                i->UnlockPubScreen(i,0,s);
            }
            if(!ok) d->Delay(d,5);
        }
        e->DropInterface(e,(struct Interface*)i);
    }
    e->CloseLibrary(e,lib);
    return ok;
}
#include "state.h"
static int match(const char *arg,const char *word){
    if(!arg) return 0;
    while(*arg==' ')arg++;
    while(*word) if(*arg++!=*word++) return 0;
    while(*arg==' ')arg++;
    return !*arg||*arg=='\n'||*arg=='\r';
}
#include "download.h"
#include "firmware.h"
static int run(const char *arg){
    IExec=e;IDOS=d;
    if(arg[0]=='F'&&arg[1]=='W')return firmware(arg);
    if(match(arg,"ARCHIVE"))return archive();
    if(match(arg,"LIST")){
        for(const struct component *g=groups;g->name;g++)say(g->name,NULL);
        return 1;
    }
    if(arg){
        const char *rest=arg;
        int fetch_cmd=token(&rest,"FETCH"),online_cmd=!fetch_cmd&&token(&rest,"ONLINE");
        if(fetch_cmd||online_cmd){
            if(match(rest,""))return online(fetch_cmd,NULL);
            for(const struct component *g=groups;g->name;g++)
                if(match(rest,g->name))return online(fetch_cmd,g);
            say("Unknown component. Run DirectUpdate LIST.",NULL);return 0;
        }
        if(token(&rest,"IMPORT")){
            for(const struct component *g=groups;g->name;g++)
                if(token(&rest,g->name))return offline(rest,g);
            return offline(rest,NULL);
        }
    }
    if((match(arg,"CHECK")||match(arg,"STAGE"))&&!reload())return 0;
    if(exists(TRIAL)&&match(arg,"CONFIRM")&&!reload())return 0;
    if(match(arg,"STATUS")||match(arg,"")){
        d->PutStr(d,exists(BACK)?"Restoring\n":exists(TRIAL)?"Trial\n":exists(READY)?"Ready\n":
                   exists(GOOD)?"Accepted\n":exists(DONE)?"Recovered\n":"Idle\n");
        return 1;
    }
    if(match(arg,"BOOT")){
        if(exists(READY)&&!exists(TRIAL)&&!exists(BACK)){
            if(!reload())
                return move(READY,DONE);
        }
        return boot();
    }
    if(match(arg,"CONFIRM")) return confirm();
    if(match(arg,"ROLLBACK")) return reload()&&request_rollback();
    if(match(arg,"STAGE")) return stage();
    if(match(arg,"CHECK")){
        EACH if(!valid(p,p->live)){say("File mismatch: ",p->live);return 0;}
        return 1;
    }
    d->PutStr(d,"DirectUpdate STATUS | CHECK | LIST | ONLINE [name] | FETCH [name] | IMPORT [name] sha256 | STAGE | ROLLBACK | ARCHIVE\nFWINFO FWBACKUP FWSTAGE FWCHECK FWTRY FWCOMMIT FWVERIFY FWPREVIOUS\n");
    return 0;
}
#include "gui.h"
int _start(char *args,int length,struct ExecBase *sys){
    e=(void*)sys->MainInterface;
    struct Library *lib=e->OpenLibrary(e,"dos.library",50);
    if(!lib)return 20;
    d=(void*)e->GetInterface(e,lib,"main",1,0);
    int ok=0;
    if(d && (!length||match(args,"GUI")||match(args,""))){
        ok=gui();
        e->DropInterface(e,(struct Interface*)d);
    }else if(d){
        if(!exists("SYS:DirectUpdate/Lock")){
            d->PutStr(d,"Missing DirectUpdate installation. No changes made.\n");
        }
        BPTR token=d->Lock(d,"SYS:DirectUpdate/Lock",EXCLUSIVE_LOCK);
        if(token){
            ok=run(length?args:"STATUS");
            net_close();
            d->UnLock(d,token);
        }
        d->PutStr(d,ok?"DirectUpdate OK\n":"DirectUpdate failed. Check SYS:DirectUpdate and the release hashes.\n");
        e->DropInterface(e,(struct Interface*)d);
    }
    e->CloseLibrary(e,lib);
    return ok?0:20;
}
