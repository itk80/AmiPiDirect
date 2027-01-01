/* SPDX-License-Identifier: MPL-2.0 */
/* Optional AmigaOS 4 resident extension for the integrated 53.5/53.6 driver.
 * The public Exec method stays installed until reboot. Never unload its code. */
#include <dos/dos.h>
#include <exec/execbase.h>
#include <interfaces/exec.h>
#include <interfaces/graphics.h>
#include <graphics/composite.h>
#include <stdint.h>
#include "card-base.h"
#define RTG ((volatile uint32_t *)0x00f701a0)
#define ID "AmigaPPCRTG.Composite"
static struct ExecIFace *exec;
static struct SignalSemaphore marker;
static uintptr_t video;
static unsigned size, profile, can_retry;
static inline unsigned compClock(void)
{
    unsigned v;
    __asm__ volatile ("mftb %0" : "=r"(v) :: "memory");
    return v;
}
static __typeof__(((struct GraphicsIFace *)0)->CompositeTagList) previous;
struct Surface {
    const struct BitMap *bitmap;
    unsigned x, y, base, pitch, format;
    APTR lock;
};
static int acquire(struct GraphicsIFace *g, struct Surface *s, unsigned w, unsigned h, unsigned fmt)
{
    if ((uintptr_t)s->bitmap <= 1) return 0;
    unsigned width = g->GetBitMapAttr(g,s->bitmap,BMA_WIDTH);
    unsigned height = g->GetBitMapAttr(g,s->bitmap,BMA_HEIGHT);
    if (w > width || h > height || s->x > width-w || s->y > height-h) return 0;
    struct TagItem tags[] = {
        {LBM_BaseAddress,(ULONG)&s->base}, {LBM_BytesPerRow,(ULONG)&s->pitch},
        {LBM_PixelFormat,(ULONG)&s->format}, {TAG_DONE,0}
    };
    s->lock = g->LockBitMapTagList(g,(struct BitMap *)s->bitmap,tags);
    unsigned bpp = fmt == PIXF_ALPHA8 ? 1 : 2;
    if (!s->lock || !s->base || s->format != fmt || s->pitch > 65535 ||
        (uint64_t)(s->x+w)*bpp > s->pitch ||
        (uint64_t)s->base+(uint64_t)(s->y+h)*s->pitch > 0x100000000ULL) return 0;
    s->base += s->x*bpp+s->y*s->pitch;
    return 1;
}
/* Experimental only. Locking both bitmaps for each public call regressed
 * the FHD16 BlitRect and OverlappedBlitRect tests on pi5ppc55. */
#if PI5_EXPERIMENTAL_BLIT16
#define DRAW16 ((volatile uint32_t *)0x00f70120)
#include "blit16.h"
#endif
static unsigned address(const struct Surface *s, unsigned *flags, unsigned bit,
                        unsigned bytes, unsigned h)
{
    if (s->base-video < size) {
        *flags |= bit;
        return s->base-video;
    }
    /* Ensure system-memory pages have guest translations during the call. */
    unsigned end = s->base + (h-1)*s->pitch + bytes - 1;
    for (unsigned i=s->base>>12; i<=end>>12; i++)
        (void)*(volatile uint8_t *)(i == s->base>>12 ? s->base : i<<12);
    return s->base;
}
static int composite(struct GraphicsIFace *g, const struct BitMap *src, const struct BitMap *dst,
                     const struct TagItem *tags)
{
    struct Surface s = {.bitmap=src}, d = {.bitmap=dst}, m = {0};
    unsigned w=0,h=0,flags=0,alpha=COMP_FIX_ONE,mx=0,my=0,explicitW=0,explicitH=0;
    if ((uintptr_t)src<=1 || (uintptr_t)dst<=1 || src==dst) return 0;
    for (const struct TagItem *t=tags; t && t->ti_Tag; ++t) {
        unsigned v=t->ti_Data;
        switch(t->ti_Tag) {
            case TAG_IGNORE: break;
            case COMPTAG_SrcX: s.x=v; break;
            case COMPTAG_SrcY: s.y=v; break;
            case COMPTAG_SrcWidth: w=v; explicitW=1; break;
            case COMPTAG_SrcHeight: h=v; explicitH=1; break;
            case COMPTAG_OffsetX: d.x=v; break;
            case COMPTAG_OffsetY: d.y=v; break;
            case COMPTAG_SrcAlphaMask: m.bitmap=(void *)v; break;
            case COMPTAG_SrcAlphaX: m.x=v; mx=1; break;
            case COMPTAG_SrcAlphaY: m.y=v; my=1; break;
            case COMPTAG_SrcAlpha: alpha=v; break;
            case COMPTAG_Flags: flags=v; break;
            case COMPTAG_ScaleX: case COMPTAG_ScaleY: if (v!=COMP_FIX_ONE) return 0; break;
            default: return 0; /* clipped, scaled, triangles, TAG_MORE etc. go to OS4 */
        }
    }
    if (flags & ~(COMPFLAG_HardwareOnly|COMPFLAG_IgnoreDestAlpha|COMPFLAG_SrcAlphaOverride) ||
        alpha>COMP_FIX_ONE || (m.bitmap && (flags & COMPFLAG_SrcAlphaOverride)) ||
        m.bitmap==dst || m.bitmap==src) return 0;
    if (!explicitW) w=g->GetBitMapAttr(g,src,BMA_WIDTH);
    if (!explicitH) h=g->GetBitMapAttr(g,src,BMA_HEIGHT);
    if (!w || !h || w>1920 || h>1080) return 0;
    if (!mx) m.x=s.x;
    if (!my) m.y=s.y;
    /* Lock in a consistent order, avoiding inverted lock pairs in concurrent calls. */
    struct Surface *order[3]={&d,&s,&m};
    unsigned n=m.bitmap ? 3 : 2, done=0;
    for (unsigned i=1;i<n;i++) for(unsigned k=i;k && (uintptr_t)order[k]->bitmap<(uintptr_t)order[k-1]->bitmap;k--) {
        struct Surface *tmp=order[k]; order[k]=order[k-1]; order[k-1]=tmp;
    }
    for (unsigned i=0;i<n;i++)
        if (!acquire(g,order[i],w,h,order[i]==&m?PIXF_ALPHA8:PIXF_R5G6B5PC)) goto out;
    if (d.base-video >= size) goto out;
    /* The guest may be rescheduled between touching the first page and
     * Disable. A C56R rejection is pre-dispatch and leaves the target
     * untouched. Retouch only once, with interrupts restored. */
    for(unsigned attempt=0;attempt<2;attempt++){
        unsigned cmd=m.bitmap ? 3 : 1;
        unsigned a=address(&s,&cmd,4,w*2,h);
        unsigned mask=m.bitmap ? address(&m,&cmd,8,w,h) : 0;
        if(!attempt && can_retry && (!(cmd&4) || (m.bitmap && !(cmd&8))))cmd|=16;
        exec->Disable(exec);
        unsigned start = profile ? compClock() : 0;
        RTG[1]=a; RTG[2]=d.base-video; RTG[3]=mask;
        RTG[4]=s.pitch; RTG[5]=d.pitch; RTG[6]=m.pitch;
        RTG[7]=(w<<16)|h; RTG[8]=(alpha*255+32768)>>16;
        RTG[9]=cmd;
        unsigned status=RTG[9];
        if (profile) RTG[10] = compClock() - start;
        exec->Enable(exec);
        done=status==1;
        if(status!=2 || !(cmd&16))break;
    }
out:
    while(n) { struct Surface *b=order[--n]; if (b->lock) g->UnlockBitMap(g,b->lock); }
    return done;
}
static uint32 hook(struct GraphicsIFace *g,uint32 op,const struct BitMap *s,const struct BitMap *d,
                   const struct TagItem *tags)
{
    if (op==COMPOSITE_Src_Over_Dest && composite(g,s,d,tags)) return COMPERR_Success;
    return previous(g,op,s,d,tags);
}
int _start(char *args, int length, struct ExecBase *sys)
{
    (void)args; (void)length;
    exec=(void *)sys->MainInterface;
    if (RTG[0]!=0x43353635) return 10;
    struct Library *card=exec->OpenLibrary(exec,"AmigaPPCRTG.card",53);
    struct Library *gfx=exec->OpenLibrary(exec,"graphics.library",54);
    struct GraphicsIFace *g=gfx ? (void *)exec->GetInterface(exec,gfx,"main",1,0) : 0;
    struct card_base *b=(void *)card;
    int rc=20;
    if (!g || !card || card->lib_Version!=53 || (card->lib_Revision!=5 && card->lib_Revision!=6) ||
        card->lib_PosSize<sizeof(*b) || b->exec!=exec || !b->owner ||
        b->owner->CardBase!=(struct CardBase *)card || !b->owner->MemoryBase ||
        b->owner->MemorySize!=16*1024*1024) goto fail;
    profile = RTG[11] == 0x54494d31;
    can_retry = RTG[12] == 0x43353652;
    video=(uintptr_t)b->owner->MemoryBase;
    size=b->owner->MemorySize;
    exec->InitSemaphore(exec,&marker);
    marker.ss_Link.ln_Name=ID;
    exec->Forbid(exec);
    if (!exec->FindSemaphore(exec,ID)) {
        previous=(void *)exec->SetMethod(exec,(void *)g,offsetof(struct GraphicsIFace,CompositeTagList),hook);
        if (previous) {
#if PI5_EXPERIMENTAL_BLIT16
            previousBlit=(void *)exec->SetMethod(exec,(void *)g,offsetof(struct GraphicsIFace,BltBitMap),fastBlit);
#endif
            exec->AddSemaphore(exec,&marker);
        }
    } else rc=5;
    exec->Permit(exec);
    if (previous) for (;;) exec->Wait(exec,0);
fail:
    if (g) exec->DropInterface(exec,(void *)g);
    if (gfx) exec->CloseLibrary(exec,gfx);
    if (card) exec->CloseLibrary(exec,card);
    return rc;
}
