/* SPDX-License-Identifier: MPL-2.0 */
/* OS4 graphics.library BltBitMap. Keep the P96 route for every unsupported
 * minterm, mask, format, layout, or lock failure. No asynchronous transfers. */
static __typeof__(((struct GraphicsIFace *)0)->BltBitMap) previousBlit;
static ULONG fastBlit(struct GraphicsIFace *g, const struct BitMap *src, WORD sx, WORD sy,
                      struct BitMap *dst, WORD dx, WORD dy, WORD w, WORD h,
                      UBYTE minterm, UBYTE mask, PLANEPTR temp)
{
    if (minterm==0xc0 && mask==255 && !temp && (uintptr_t)src>1 && (uintptr_t)dst>1 &&
        sx>=0 && sy>=0 && dx>=0 && dy>=0 && w>0 && h>0 && (unsigned)w*h>=4096) {
        struct Surface s={.bitmap=src,.x=sx,.y=sy}, d={.bitmap=dst,.x=dx,.y=dy};
        struct Surface *first=&s, *last=&d;
        if ((uintptr_t)src>(uintptr_t)dst) { first=&d; last=&s; }
        unsigned done=0;
        /* One lock for a self-copy, spanning both rectangles. */
        int same=src==dst;
        if (same) {
            s.x=sx>dx?sx:dx;
            s.y=sy>dy?sy:dy;
        }
        if (acquire(g,first,w,h,PIXF_R5G6B5PC) &&
            (same || acquire(g,last,w,h,PIXF_R5G6B5PC))) {
            if (same) {
                unsigned base=s.base-s.x*2-s.y*s.pitch;
                s.base=base+sx*2+sy*s.pitch;
                d.base=base+dx*2+dy*s.pitch;
                d.pitch=s.pitch;
            }
            unsigned a=s.base-video, b=d.base-video;
            unsigned bytes=(unsigned)w*2;
            if (a<size && b<size && !((a|b|s.pitch|d.pitch)&1) &&
                (unsigned)(h-1)*s.pitch+bytes<=size-a &&
                (unsigned)(h-1)*d.pitch+bytes<=size-b) {
                exec->Disable(exec);
                DRAW16[0]=a; DRAW16[1]=b;
                DRAW16[2]=s.pitch; DRAW16[3]=d.pitch;
                DRAW16[4]=bytes; DRAW16[5]=h; DRAW16[6]=0;
                DRAW16[7]=1;
                done=DRAW16[7]==1;
                exec->Enable(exec);
            }
        }
        if (last->lock) g->UnlockBitMap(g,last->lock);
        if (first->lock) g->UnlockBitMap(g,first->lock);
        /* Measured OS4 return for the full plane mask on RGB16PC. */
        if (done) return 8;
    }
    return previousBlit(g,src,sx,sy,dst,dx,dy,w,h,minterm,mask,temp);
}
