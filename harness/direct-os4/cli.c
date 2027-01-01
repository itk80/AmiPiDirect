/* SPDX-License-Identifier: MPL-2.0
 * Laboratory-only local terminal bridge. No network or physical devices. */
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <interfaces/exec.h>
#include <interfaces/dos.h>
#include <interfaces/intuition.h>
#include <intuition/screens.h>
#include <interfaces/graphics.h>
#include <interfaces/wb.h>

#define PORT ((volatile ULONG *)0x00f700e0)
static void send(const char *s)
{
    while (*s) PORT[1]=(UBYTE)*s++;
}
static void number(ULONG x)
{
    if (x>=10) number(x/10);
    PORT[1]='0'+x%10;
}
static void screen(struct ExecIFace *e)
{
    struct Library *lib=e->OpenLibrary(e,"intuition.library",50);
    if (!lib) return;
    struct IntuitionIFace *i=(void *)e->GetInterface(e,lib,"main",1,0);
    if (i) {
        struct Screen *s=i->LockPubScreen(i,"Workbench");
        if (s) {
            send("WB screen "); number(s->Width); send("x"); number(s->Height);
            send(" flags "); number(s->Flags); send("\n");
            send("Mouse "); number((UWORD)s->MouseX); send(" "); number((UWORD)s->MouseY); send("\n");
            ULONG lock=i->LockIBase(i,0);
            for (struct Window *w=s->FirstWindow;w;w=w->NextWindow) {
                if (!w->Title) continue;
                send("BOX "); number((UWORD)w->LeftEdge); send(" "); number((UWORD)w->TopEdge); send(" "); number(w->Width); send(" "); number(w->Height); send(" "); number(w->BorderTop); send("\n");
                send("WINDOW "); send((const char *)w->Title); send("\n");
            }
            i->UnlockIBase(i,lock);
            struct BitMap *bm=s->RastPort.BitMap;
            if (bm && bm->Depth<=8) {
                send("PLANES "); number(bm->BytesPerRow);
                for (unsigned j=0;j<bm->Depth;j++) { send(" "); number((ULONG)bm->Planes[j]); }
                send("\n");
                struct Library *gl=e->OpenLibrary(e,"graphics.library",50);
                struct GraphicsIFace *g=gl?(void *)e->GetInterface(e,gl,"main",1,0):0;
                if (g && s->ViewPort.ColorMap) {
                    send("RGB4");
                    for (unsigned j=0;j<(1u<<bm->Depth);j++) {
                        send(" "); number(g->GetRGB4(g,s->ViewPort.ColorMap,j));
                    }
                    send("\n");
                }
                if (g) e->DropInterface(e,(struct Interface *)g);
                if (gl) e->CloseLibrary(e,gl);
            }
            i->UnlockPubScreen(i,"Workbench",s);
        } else send("No WB screen\n");
        e->DropInterface(e,(struct Interface *)i);
    }
    e->CloseLibrary(e,lib);
}
static void command(struct DOSIFace *d,const char *line)
{
    if (*line=='@') {
        BPTR input=d->Open(d,"NIL:",MODE_OLDFILE);
        BPTR output=d->Open(d,"NIL:",MODE_NEWFILE);
        struct TagItem tags[]={{SYS_Asynch,TRUE},{SYS_Input,input},{SYS_Output,output},{TAG_DONE,0}};
        LONG rc=input && output ? d->SystemTagList(d,line+1,tags) : -1;
        if(rc<0){
            if(input)d->Close(d,input);
            if(output)d->Close(d,output);
        }
        send("RC=");number(rc);send("\n");
        return;
    }
    BPTR out=d->Open(d,"RAM:DirectOutput",MODE_NEWFILE);
    BPTR in=d->Open(d,"NIL:",MODE_OLDFILE);
    if (out && in) {
        struct TagItem tags[]={{SYS_Input,in},{SYS_Output,out},{SYS_Error,out},{TAG_DONE,0}};
        LONG rc=d->SystemTagList(d,line,tags);
        d->Close(d,out);
        out=d->Open(d,"RAM:DirectOutput",MODE_OLDFILE);
        if (out) {
            char b[256];
            LONG n;
            while ((n=d->Read(d,out,b,sizeof b))>0)
                for (LONG j=0;j<n;j++) PORT[1]=(UBYTE)b[j];
        }
        send("\nRC="); number(rc); send("\n");
    } else send("Open failed\n");
    if (out) d->Close(d,out);
    if (in) d->Close(d,in);
}
#include "tasks.inc"
int _start(char *args, int len,struct ExecBase *sys)
{
    struct ExecIFace *e=(void *)sys->MainInterface;
    send("DirectCLI\n");
    struct Library *lib=e->OpenLibrary(e,"dos.library",50);
    if (!lib) return 20;
    struct DOSIFace *d=(void *)e->GetInterface(e,lib,"main",1,0);
    if (d) {
        char line[512];
        for (;;) {
            send("D6> ");
            unsigned n=0;
            for (;;) {
                ULONG c=PORT[0];
                if (c==~0u) { d->Delay(d,1); continue; }
                if (c=='\n') break;
                if (n<sizeof(line)-1) line[n++]=c;
            }
            line[n]=0;
            if (n==1 && *line=='!') break;
            if (n==1 && *line=='?') screen(e);
            else if (n==1 && *line=='%') traces(sys,e,d);
            else if (n && *line=='#') {
                struct Library *wb=e->OpenLibrary(e,"workbench.library",50);
                struct WorkbenchIFace *w=wb?(void*)e->GetInterface(e,wb,"main",1,0):0;
                struct TagItem tags[]={{TAG_DONE,0}};
                send(w && w->OpenWorkbenchObjectA(w,line+1,tags)?"RC=0\n":"RC=20\n");
                if(w)e->DropInterface(e,(struct Interface*)w);
                if(wb)e->CloseLibrary(e,wb);
            } else if (n) command(d,line);
        }
        e->DropInterface(e,(struct Interface *)d);
    }
    e->CloseLibrary(e,lib);
    return 0;
}
